/* prism_hs (12-03, lr-34): find a USB Audio Class 1 headset's two streams in its configuration descriptor (the
 * real dongle prism_hs drives). Any vendor: 16-bit PCM, 1 or 2 channels, 48 kHz offered, one isochronous endpoint per
 * stream; OUT = the speaker (the game's chat goes there), IN = the mic. No OS calls (host-testable). */
#ifndef HS_UAC_H
#define HS_UAC_H

typedef struct {
    int found;
    unsigned char itf, alt;      /* the AudioStreaming interface and the alt setting that streams */
    unsigned char ep;            /* endpoint address (bit 7 = IN) */
    unsigned short mps;          /* wMaxPacketSize */
    unsigned char nch;           /* channels */
    unsigned char freq_ctl;      /* the class endpoint descriptor offers the sampling-frequency control */
    unsigned char one_rate;      /* 48000 is the only rate offered (then no SET_CUR is needed) */
    const unsigned char *ep_desc; /* the standard endpoint descriptor, for OpenPipe */
    unsigned char link;          /* AS_GENERAL bTerminalLink: the terminal this stream is wired to */
} hs_stream_t;

typedef struct {
    unsigned char cfg_value;
    unsigned char ac_itf;        /* the AudioControl interface, 0xff if none */
    hs_stream_t spk, mic;
    /* 12-03 night: the feature unit on the mic's way to the host (the mic stream's output terminal, back through
       selectors, to the first feature unit), 0 if none; the channel (0 = master) carrying its volume / mute control,
       0xff if it has none */
    unsigned char mic_fu, mic_vol_ch, mic_mute_ch;
} hs_uac_t;

/* cfg = the configuration descriptor, len = its wTotalLength. Returns 1 when both streams were found. */
int hs_uac_parse(const unsigned char *cfg, unsigned len, hs_uac_t *u);

#endif
