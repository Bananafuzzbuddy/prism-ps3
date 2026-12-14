/* prism_hs virtual device (12-03, lr-34): the Logitech USB Headset (046D:0A01) the game's driver sees.
 * Descriptor bytes and control answers ported from the bridge Pico (~\ps2bridge_build\src\src\usb_descriptors.c,
 * main.c), which SOCOM II accepted on a real PS2 (11-01) and on the E01 (12-03 M1 run 2). No OS calls (host-testable). */
#ifndef HS_DEV_H
#define HS_DEV_H

#define HS_ITF_SPK 1
#define HS_ITF_MIC 2
#define HS_EP_SPK 0x01
#define HS_EP_MIC 0x84

/* the device descriptor followed by the configuration, as usbd keeps a device's static descriptors */
extern const unsigned char hs_static_desc[];
extern const unsigned hs_static_len;

typedef struct {
    int mute;
    short vol[3]; /* [0] master, [1] L / mono, [2] R */
    int vol_set;
} hs_fu_t;

typedef struct {
    unsigned char config;      /* SET_CONFIGURATION value */
    unsigned char spk_alt;     /* interface 1: 0 off, 1 stereo, 2 mono */
    unsigned char mic_alt;     /* interface 2: 0 off, 1 mono */
    unsigned spk_rate, mic_rate;
    hs_fu_t fu_spk, fu_mic, fu_side;
    unsigned changed;          /* HS_CHG_* bits since the caller last cleared them */
} hs_dev_t;

#define HS_CHG_SPK_ALT 1
#define HS_CHG_MIC_ALT 2
#define HS_CHG_SPK_RATE 4
#define HS_CHG_MIC_RATE 8
#define HS_CHG_MIC_GAIN 16

void hs_dev_reset(hs_dev_t *d);

/* One control transfer. setup = the 8-byte request; data = the data stage (OUT: its bytes, IN: room for wLength).
 * Returns the IN length written (0 for OUT / no data), or -1 = STALL. */
int hs_dev_control(hs_dev_t *d, const unsigned char setup[8], unsigned char *data);

/* the mic's gain from FU 2 (4096 = unity; 0 when muted) and the speaker's from FU 1 */
int hs_dev_mic_gain_q12(const hs_dev_t *d);
int hs_dev_spk_gain_q12(const hs_dev_t *d);

#endif
