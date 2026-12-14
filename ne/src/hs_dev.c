/* prism_hs virtual device (12-03, lr-34). See hs_dev.h. */
#include "hs_dev.h"

#define B2(x) (unsigned char)((x) & 0xff), (unsigned char)(((x) >> 8) & 0xff)
#define B3(x) (unsigned char)((x) & 0xff), (unsigned char)(((x) >> 8) & 0xff), (unsigned char)(((x) >> 16) & 0xff)
#define CS_INTERFACE 0x24
#define CS_ENDPOINT 0x25
#define CFG_TOTAL_LEN 318

#define AS_STREAM(itf, alt, term, delay, nch, ep, epsz, lockunits, lockdelay)                                    \
    9, 4, itf, alt, 1, 0x01, 0x02, 0x00, 0x00, 7, CS_INTERFACE, 0x01, term, delay, B2(0x0001), 23, CS_INTERFACE,  \
        0x02, 0x01, nch, 0x02, 16, 5, B3(8000), B3(11025), B3(22050), B3(44100), B3(48000), 9, 5, ep, 0x09,          \
        B2(epsz), 0x01, 0x00, 0x00, 7, CS_ENDPOINT, 0x01, 0x01, lockunits, B2(lockdelay)

/* the bridge Pico's bytes (usb_descriptors.c), device then configuration */
const unsigned char hs_static_desc[] = {
    /* device: USB 1.1, EP0 64, 046D:0A01, bcdDevice 0x1012, strings 1 / 2, one configuration */
    18, 1, B2(0x0110), 0x00, 0x00, 0x00, 64, B2(0x046D), B2(0x0A01), B2(0x1012), 1, 2, 0, 1,

    9, 2, B2(CFG_TOTAL_LEN), 3, 1, 0, 0x80, 50,
    /* itf 0: Audio Control */
    9, 4, 0, 0, 0, 0x01, 0x01, 0x00, 0x00,
    10, CS_INTERFACE, 0x01, B2(0x0100), B2(117), 2, 1, 2,
    12, CS_INTERFACE, 0x02, 0x0d, B2(0x0201), 0, 1, B2(0x0001), 0, 0,
    9, CS_INTERFACE, 0x06, 0x06, 0x0d, 1, 0x03, 0x00, 0,
    12, CS_INTERFACE, 0x02, 0x0c, B2(0x0101), 0, 2, B2(0x0003), 0, 0,
    13, CS_INTERFACE, 0x04, 0x09, 2, 0x0c, 0x06, 2, B2(0x0003), 0, 0x00, 0,
    10, CS_INTERFACE, 0x06, 0x01, 0x09, 1, 0x01, 0x02, 0x02, 0,
    9, CS_INTERFACE, 0x03, 0x0e, B2(0x0301), 0, 0x01, 0,
    12, CS_INTERFACE, 0x02, 0x0b, B2(0x0201), 0, 1, B2(0x0001), 0, 0,
    9, CS_INTERFACE, 0x06, 0x02, 0x0b, 1, 0x03, 0x00, 0,
    12, CS_INTERFACE, 0x04, 0x07, 1, 0x02, 1, B2(0x0001), 0, 0x00, 0,
    9, CS_INTERFACE, 0x03, 0x0a, B2(0x0101), 0, 0x07, 0,
    /* itf 1: speaker stream */
    9, 4, 1, 0, 0, 0x01, 0x02, 0x00, 0x00,
    AS_STREAM(1, 1, 0x0c, 1, 2, 0x01, 0x00c0, 0x00, 0x0000),
    AS_STREAM(1, 2, 0x0c, 1, 1, 0x01, 0x0060, 0x00, 0x0000),
    /* itf 2: mic stream */
    9, 4, 2, 0, 0, 0x01, 0x02, 0x00, 0x00,
    AS_STREAM(2, 1, 0x0a, 0, 1, 0x84, 0x0060, 0x02, 0x0001),
};
const unsigned hs_static_len = sizeof(hs_static_desc);
typedef char hs_cfg_len_check[sizeof(hs_static_desc) == 18 + CFG_TOTAL_LEN ? 1 : -1];

static const char *const hs_strings[] = {0, "Logitech", "Logitech USB Headset"};

/* the Pico's volume range and its "game's own setting = unity" law (main.c:75-91) */
#define VOL_MIN ((short)0x8001)
#define VOL_MAX ((short)0x0800)
#define VOL_RES ((short)0x0088)
#define VOL_UNITY_MIC ((short)0xC401)
#define VOL_UNITY_SPK ((short)0xE601)

#define FU_SPK 0x01
#define FU_MIC 0x02
#define FU_SIDE 0x06

void hs_dev_reset(hs_dev_t *d)
{
    unsigned char *p = (unsigned char *)d;
    unsigned i;

    for (i = 0; i < sizeof(*d); i++)
        p[i] = 0;
    d->spk_rate = d->mic_rate = 48000;
}

static hs_fu_t *fu_for(hs_dev_t *d, unsigned entity)
{
    return entity == FU_SPK ? &d->fu_spk : entity == FU_MIC ? &d->fu_mic : entity == FU_SIDE ? &d->fu_side : 0;
}

static int vol_q12(const hs_fu_t *fu, unsigned ch, short unity)
{
    int v, q;

    if (fu->mute)
        return 0;
    if (!fu->vol_set)
        return 4096;
    v = fu->vol[ch];
    if (v <= VOL_MIN)
        return 0;
    q = ((v - VOL_MIN) * 4096) / (unity - VOL_MIN);
    return q > 65535 ? 65535 : q;
}

int hs_dev_mic_gain_q12(const hs_dev_t *d)
{
    return vol_q12(&d->fu_mic, 1, VOL_UNITY_MIC);
}

int hs_dev_spk_gain_q12(const hs_dev_t *d)
{
    return vol_q12(&d->fu_spk, 1, VOL_UNITY_SPK);
}

static int put(unsigned char *data, unsigned wlen, const unsigned char *src, unsigned n)
{
    unsigned i;

    if (n > wlen)
        n = wlen;
    for (i = 0; i < n; i++)
        data[i] = src[i];
    return (int)n;
}

int hs_dev_control(hs_dev_t *d, const unsigned char s[8], unsigned char *data)
{
    unsigned rt = s[0], req = s[1], wv = s[2] | (s[3] << 8), wi = s[4] | (s[5] << 8), wl = s[6] | (s[7] << 8);
    unsigned char b[64];

    if ((rt & 0x60) == 0x00) { /* standard */
        switch (req) {
        case 0x06: /* GET_DESCRIPTOR */
            if (rt != 0x80)
                return -1;
            switch (wv >> 8) {
            case 1:
                return put(data, wl, hs_static_desc, 18);
            case 2:
                return put(data, wl, hs_static_desc + 18, CFG_TOTAL_LEN);
            case 3: {
                unsigned idx = wv & 0xff, n = 0;
                const char *str;

                if (idx == 0) {
                    b[0] = 4, b[1] = 3, b[2] = 0x09, b[3] = 0x04;
                    return put(data, wl, b, 4);
                }
                if (idx >= sizeof(hs_strings) / sizeof(hs_strings[0]))
                    return -1;
                for (str = hs_strings[idx]; str[n] && n < 31; n++) {
                    b[2 + 2 * n] = (unsigned char)str[n];
                    b[3 + 2 * n] = 0;
                }
                b[0] = (unsigned char)(2 + 2 * n);
                b[1] = 3;
                return put(data, wl, b, 2 + 2 * n);
            }
            }
            return -1;
        case 0x09: /* SET_CONFIGURATION */
            if (rt != 0x00 || (wv & 0xff) > 1)
                return -1;
            d->config = (unsigned char)wv;
            return 0;
        case 0x08: /* GET_CONFIGURATION */
            b[0] = d->config;
            return put(data, wl, b, 1);
        case 0x0B: /* SET_INTERFACE */
            if (rt != 0x01)
                return -1;
            if ((wi & 0xff) == HS_ITF_SPK && wv <= 2) {
                d->spk_alt = (unsigned char)wv;
                d->changed |= HS_CHG_SPK_ALT;
                return 0;
            }
            if ((wi & 0xff) == HS_ITF_MIC && wv <= 1) {
                d->mic_alt = (unsigned char)wv;
                d->changed |= HS_CHG_MIC_ALT;
                return 0;
            }
            if ((wi & 0xff) == 0 && wv == 0)
                return 0;
            return -1;
        case 0x0A: /* GET_INTERFACE */
            b[0] = (wi & 0xff) == HS_ITF_SPK ? d->spk_alt : (wi & 0xff) == HS_ITF_MIC ? d->mic_alt : 0;
            return put(data, wl, b, 1);
        case 0x00: /* GET_STATUS */
            b[0] = b[1] = 0;
            return put(data, wl, b, 2);
        case 0x01: /* CLEAR_FEATURE */
        case 0x03: /* SET_FEATURE */
            return 0;
        }
        return -1;
    }
    if ((rt & 0x60) != 0x20) /* not class */
        return -1;

    if ((rt & 0x1f) == 0x02) { /* endpoint: sampling frequency (UAC1 5.2.3.2.3.1) */
        unsigned ep = wi & 0xff, hz;

        if ((wv >> 8) != 0x01)
            return -1;
        if (req == 0x01 && !(rt & 0x80)) { /* SET_CUR */
            hz = data[0] | (data[1] << 8) | (data[2] << 16);
            if (hz < 8000 || hz > 48000)
                return -1;
            if (ep == HS_EP_MIC) {
                d->mic_rate = hz;
                d->changed |= HS_CHG_MIC_RATE;
            } else if (ep == HS_EP_SPK) {
                d->spk_rate = hz;
                d->changed |= HS_CHG_SPK_RATE;
            } else
                return -1;
            return 0;
        }
        if (req == 0x81 && (rt & 0x80)) { /* GET_CUR */
            hz = ep == HS_EP_MIC ? d->mic_rate : d->spk_rate;
            b[0] = (unsigned char)hz, b[1] = (unsigned char)(hz >> 8), b[2] = (unsigned char)(hz >> 16);
            return put(data, wl, b, 3);
        }
        return -1;
    }
    if ((rt & 0x1f) == 0x01) { /* interface: feature units */
        unsigned ctrl = wv >> 8, ch = wv & 0xff;
        hs_fu_t *fu = fu_for(d, wi >> 8);

        if (!fu)
            return -1;
        if (req == 0x01 && !(rt & 0x80)) { /* SET_CUR */
            if (ctrl == 0x01) {
                fu->mute = data[0] & 1;
            } else if (ctrl == 0x02) {
                short v = (short)(data[0] | (data[1] << 8));

                if (ch == 0 || ch == 0xff)
                    fu->vol[1] = fu->vol[2] = v;
                else if (ch <= 2)
                    fu->vol[ch] = v;
                else
                    return -1;
                fu->vol_set = 1;
            } else
                return -1;
            if (fu == &d->fu_mic)
                d->changed |= HS_CHG_MIC_GAIN;
            return 0;
        }
        if (!(rt & 0x80))
            return -1;
        if (ctrl == 0x01 && req == 0x81) {
            b[0] = (unsigned char)fu->mute;
            return put(data, wl, b, 1);
        }
        if (ctrl == 0x02) {
            short v;

            switch (req) {
            case 0x81: v = fu->vol[(ch >= 1 && ch <= 2) ? ch : 1]; break;
            case 0x82: v = VOL_MIN; break;
            case 0x83: v = VOL_MAX; break;
            case 0x84: v = VOL_RES; break;
            default: return -1;
            }
            b[0] = (unsigned char)v, b[1] = (unsigned char)((unsigned short)v >> 8);
            return put(data, wl, b, 2);
        }
        /* SOCOM II asks bass boost on the speaker unit (not in the descriptor): "off", as PCSX2 and the Pico */
        if (ctrl == 0x09 && fu == &d->fu_spk && req == 0x81) {
            b[0] = 0;
            return put(data, wl, b, 1);
        }
        return -1;
    }
    return -1;
}
