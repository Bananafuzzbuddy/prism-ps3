/* prism_hs (12-03, lr-34). See hs_uac.h. UAC 1.0: AS interface class 1 subclass 2, CS_INTERFACE 0x24 FORMAT_TYPE
 * (subtype 2) type I: bNrChannels [4], bSubframeSize [5], bBitResolution [6], bSamFreqType [7] (0 = a continuous
 * range lo..hi, else that many discrete 3-byte rates), CS_ENDPOINT 0x25 general: bmAttributes [3] bit 0 = sampling
 * frequency control. */
#include "hs_uac.h"

static unsigned r3(const unsigned char *p)
{
    return p[0] | (p[1] << 8) | (p[2] << 16);
}

/* does a type I format descriptor take 16-bit PCM at 48000 Hz? sets *one when 48000 is the only rate */
static int fmt_ok(const unsigned char *d, unsigned char *nch, unsigned char *one)
{
    unsigned n, i;

    if (d[0] < 8 || d[3] != 0x01 || d[5] != 2 || d[6] != 16 || d[4] < 1 || d[4] > 2)
        return 0;
    n = d[7];
    *nch = d[4];
    if (n == 0) {
        if (d[0] < 14)
            return 0;
        *one = r3(d + 8) == 48000 && r3(d + 11) == 48000;
        return r3(d + 8) <= 48000 && r3(d + 11) >= 48000;
    }
    if (d[0] < 8 + 3 * n)
        return 0;
    for (i = 0; i < n; i++)
        if (r3(d + 8 + 3 * i) == 48000) {
            *one = n == 1;
            return 1;
        }
    return 0;
}

/* the AudioControl unit or terminal with this ID (subtypes 2..8 carry their ID at [3]) */
static const unsigned char *ac_unit(const unsigned char *ac, const unsigned char *ac_end, unsigned id)
{
    const unsigned char *p;

    for (p = ac; p && p + 2 <= ac_end && p[0] >= 2 && p + p[0] <= ac_end; p += p[0]) {
        if (p[1] == 4)
            break;
        if (p[1] == 0x24 && p[0] >= 4 && p[2] >= 2 && p[2] <= 8 && p[3] == id)
            return p;
    }
    return 0;
}

/* the mic's feature unit: from the output terminal its stream is linked to, back through mixers and selectors (their
   first input) to the first feature unit; its volume / mute channel, master first */
static void find_mic_fu(const unsigned char *ac, const unsigned char *ac_end, hs_uac_t *u)
{
    const unsigned char *d = ac_unit(ac, ac_end, u->mic.link);
    unsigned hops, n, i, cs, bits;

    u->mic_vol_ch = u->mic_mute_ch = 0xff;
    if (!d || d[2] != 3 || d[0] < 9)
        return;
    for (hops = 0, d = ac_unit(ac, ac_end, d[7]); d && hops < 8; hops++) {
        if (d[2] == 6 && d[0] >= 7 && d[5] >= 1) {
            u->mic_fu = d[3];
            cs = d[5];
            n = (d[0] - 7) / cs;
            for (i = 0; i < n; i++) {
                bits = d[6 + i * cs];
                if ((bits & 2) && u->mic_vol_ch == 0xff)
                    u->mic_vol_ch = (unsigned char)i;
                if ((bits & 1) && u->mic_mute_ch == 0xff)
                    u->mic_mute_ch = (unsigned char)i;
            }
            return;
        }
        /* a mixer (4) or selector (5): its first input. (The Logitech's mic: IT 0x0b -> FU 2 -> mixer 7 -> OT 0x0a) */
        if ((d[2] == 4 || d[2] == 5) && d[0] >= 6 && d[4] >= 1)
            d = ac_unit(ac, ac_end, d[5]);
        else
            return;
    }
}

int hs_uac_parse(const unsigned char *cfg, unsigned len, hs_uac_t *u)
{
    const unsigned char *p = cfg, *end = cfg + len, *ac = 0;
    /* the AS alt being read */
    int in_as = 0, fmt = 0;
    unsigned char itf = 0, alt = 0, nch = 0, one = 0, link = 0;
    hs_stream_t cur, *best;
    unsigned i;

    for (i = 0; i < sizeof(*u); i++)
        ((unsigned char *)u)[i] = 0;
    u->ac_itf = 0xff;
    if (len < 9 || cfg[1] != 2)
        return 0;
    u->cfg_value = cfg[5];
    for (i = 0; i < sizeof(cur); i++)
        ((unsigned char *)&cur)[i] = 0;
    for (; p + 2 <= end && p[0] >= 2 && p + p[0] <= end; p += p[0]) {
        switch (p[1]) {
        case 4: /* interface */
            if (p[0] < 9)
                return 0;
            in_as = p[5] == 1 && p[6] == 2 && p[4] == 1;
            if (p[5] == 1 && p[6] == 1) {
                u->ac_itf = p[2];
                ac = p + p[0]; /* its class descriptors follow */
            }
            itf = p[2];
            alt = p[3];
            fmt = 0;
            link = 0;
            break;
        case 0x24: /* class interface: the format */
            if (in_as && p[0] >= 3 && p[2] == 0x02)
                fmt = fmt_ok(p, &nch, &one);
            if (in_as && p[0] >= 4 && p[2] == 0x01) /* AS_GENERAL */
                link = p[3];
            break;
        case 5: /* endpoint */
            if (in_as && fmt && p[0] >= 7 && (p[3] & 3) == 1) {
                cur.found = 1;
                cur.itf = itf;
                cur.alt = alt;
                cur.ep = p[2];
                cur.mps = p[4] | (p[5] << 8);
                cur.nch = nch;
                cur.one_rate = one;
                cur.freq_ctl = 0;
                cur.ep_desc = p;
                cur.link = link;
                best = (p[2] & 0x80) ? &u->mic : &u->spk;
                /* the first alt that fits; for the speaker a stereo alt is kept over a mono one (the dongle's own
                   mixer then feeds both ears) */
                if (!best->found || (best == &u->spk && best->nch == 1 && nch == 2 && best->itf == itf))
                    *best = cur;
                fmt = 0;
            }
            break;
        case 0x25: /* class endpoint, right after its endpoint */
            if (p[0] >= 4) {
                if (u->spk.ep_desc && u->spk.ep_desc + u->spk.ep_desc[0] == p)
                    u->spk.freq_ctl = p[3] & 1;
                if (u->mic.ep_desc && u->mic.ep_desc + u->mic.ep_desc[0] == p)
                    u->mic.freq_ctl = p[3] & 1;
            }
            break;
        }
    }
    if (u->mic.found && ac)
        find_mic_fu(ac, end, u);
    else
        u->mic_vol_ch = u->mic_mute_ch = 0xff;
    return u->mic.found;                    /* a microphone alone is enough: a game that asks for one never plays to it */
}
