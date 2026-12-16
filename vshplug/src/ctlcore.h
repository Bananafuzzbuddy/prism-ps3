/* ctlcore.h: one-shot clean-up of the XMB's controller records on VSH 4.93. Included by ctldry.c (CTL_WRITE 0: looks and
 * logs, writes nothing) and ctlwipe.c (CTL_WRITE 1).
 * Our PS2-mode Bluetooth made VSH keep a DS4 a second time, as a DS3 (054c:0268) in /setting/bt/controllerN. This zeroes a
 * controllerN record ONLY when its address is also the address of a valid hidN record with a Sony pad id (05c4 09cc 0ce6
 * 0df2). No such record: nothing is written. Any VSH code range with another SHA-256 than 4.93's: nothing is called.
 * VSH's own calls do the work: get 0x46b638, set 0x46b424 (type, idx, sdp 0x274, link 0x88); set does its own begin / end.
 * Their fourth argument needs call_desc4 below. NEVER log an address, a key, a name or raw buffers. */
#define PLUGIN_WORKER_STACK 0x8000
#include "plugin.h"
#include "calldesc.h"
#include "vsh_code.h"

extern u64 GetCurrentRunningMode(void);

#define A32(p) ((u64)(u32)(u64)(p))
#define VSH_GET  0x46b638u
#define VSH_SET  0x46b424u
#define VSH_TOC_ 0x6f5558u
#define T_CTL    1
#define T_HID    4
#define N_CTL    11
#define N_HID    4
#define SDP_LEN  0x274
#define LINK_LEN 0x88
#define MAX_HITS 4                      /* at most one false record per hid slot; more = something is not understood */

extern u64 call_desc4(u32 desc, u64 a, u64 b, u64 c, u64 d);
__asm__(
	"\t.section \".text.call_desc4\",\"ax\",@progbits\n"
	"\t.align 2\n\t.globl .call_desc4\n"
	".call_desc4:\n"
	"\tmflr 0\n\tstd 0, 16(1)\n\tstdu 1, -128(1)\n\tstd 2, 40(1)\n"
	"\tmr 12, 3\n\tmr 3, 4\n\tmr 4, 5\n\tmr 5, 6\n\tmr 6, 7\n"
	"\tlwz 0, 0(12)\n\tlwz 2, 4(12)\n\tmtctr 0\n\tbctrl\n"
	"\tld 2, 40(1)\n\taddi 1, 1, 128\n\tld 0, 16(1)\n\tmtlr 0\n\tblr\n"
	"\t.previous\n"
	"\t.section \".opd\",\"aw\",@progbits\n\t.align 3\n\t.globl call_desc4\n"
	"call_desc4:\n\t.quad .call_desc4, .TOC.@tocbase, 0\n\t.previous\n"
);

static u32 g_get[2] __attribute__((aligned(8)));
static u32 g_sdp[SDP_LEN / 4] __attribute__((aligned(16)));
static u32 g_link[LINK_LEN / 4] __attribute__((aligned(16)));
static u32 g_hid[N_HID][2];             /* address words of the valid Sony pads; 0, 0 = none */
static u32 g_sum[N_CTL];

/* SHA-256 (FIPS 180-4) of n words at a fixed address: 1 = it is the wanted one. Big-endian, so words go in as they are. */
static const u32 g_k[64] = {
	0x428a2f98u, 0x71374491u, 0xb5c0fbcfu, 0xe9b5dba5u, 0x3956c25bu, 0x59f111f1u, 0x923f82a4u, 0xab1c5ed5u,
	0xd807aa98u, 0x12835b01u, 0x243185beu, 0x550c7dc3u, 0x72be5d74u, 0x80deb1feu, 0x9bdc06a7u, 0xc19bf174u,
	0xe49b69c1u, 0xefbe4786u, 0x0fc19dc6u, 0x240ca1ccu, 0x2de92c6fu, 0x4a7484aau, 0x5cb0a9dcu, 0x76f988dau,
	0x983e5152u, 0xa831c66du, 0xb00327c8u, 0xbf597fc7u, 0xc6e00bf3u, 0xd5a79147u, 0x06ca6351u, 0x14292967u,
	0x27b70a85u, 0x2e1b2138u, 0x4d2c6dfcu, 0x53380d13u, 0x650a7354u, 0x766a0abbu, 0x81c2c92eu, 0x92722c85u,
	0xa2bfe8a1u, 0xa81a664bu, 0xc24b8b70u, 0xc76c51a3u, 0xd192e819u, 0xd6990624u, 0xf40e3585u, 0x106aa070u,
	0x19a4c116u, 0x1e376c08u, 0x2748774cu, 0x34b0bcb5u, 0x391c0cb3u, 0x4ed8aa4au, 0x5b9cca4fu, 0x682e6ff3u,
	0x748f82eeu, 0x78a5636fu, 0x84c87814u, 0x8cc70208u, 0x90befffau, 0xa4506cebu, 0xbef9a3f7u, 0xc67178f2u,
};
#define ROR(x, n) ((x) >> (n) | (x) << (32 - (n)))

static int sha_is(u32 addr, u32 n, const u32 *want)
{
	u32 h[8] = { 0x6a09e667u, 0xbb67ae85u, 0x3c6ef372u, 0xa54ff53au, 0x510e527fu, 0x9b05688cu, 0x1f83d9abu, 0x5be0cd19u };
	u32 w[64], s[8], i, at, t, u, bad = 0, blocks = (n + 3 + 15) / 16;      /* + the end mark and two words of length */

	for (at = 0; at < blocks * 16; at += 16) {
		for (i = 0; i < 16; i++) {
			t = at + i;
			w[i] = t < n ? *(const volatile u32 *)(u64)(addr + 4 * t) : t == n ? 0x80000000u : t == blocks * 16 - 1 ? n * 32 : 0;
		}
		for (; i < 64; i++)
			w[i] = w[i - 16] + w[i - 7] + (ROR(w[i - 15], 7) ^ ROR(w[i - 15], 18) ^ w[i - 15] >> 3)
				+ (ROR(w[i - 2], 17) ^ ROR(w[i - 2], 19) ^ w[i - 2] >> 10);
		for (i = 0; i < 8; i++) s[i] = h[i];
		for (i = 0; i < 64; i++) {
			t = s[7] + (ROR(s[4], 6) ^ ROR(s[4], 11) ^ ROR(s[4], 25)) + ((s[4] & s[5]) ^ (~s[4] & s[6])) + g_k[i] + w[i];
			u = (ROR(s[0], 2) ^ ROR(s[0], 13) ^ ROR(s[0], 22)) + ((s[0] & s[1]) ^ (s[0] & s[2]) ^ (s[1] & s[2]));
			s[7] = s[6]; s[6] = s[5]; s[5] = s[4]; s[4] = s[3] + t;
			s[3] = s[2]; s[2] = s[1]; s[1] = s[0]; s[0] = t + u;
		}
		for (i = 0; i < 8; i++) h[i] += s[i];
	}
	for (i = 0; i < 8; i++) bad |= h[i] ^ want[i];
	return bad == 0;
}

static int code_ok(void)
{
	static const char *const k[] = { " range=" };
	u32 r;

	for (r = 0; r < CODE_N; r++)
		if (!sha_is(g_range[r][0], g_range[r][1], g_hash[r])) {
			log_kv(cursor, "VSH is not the 4.93 code", 1, k, &r);
			return 0;
		}
	return 1;
}

static u32 rd(const u32 *p) { return *(const volatile u32 *)p; }
static u32 get(u32 type, u32 idx) { return (u32)call_desc4((u32)A32(g_get), type, idx, A32(g_sdp), A32(g_link)); }

static u32 sum(void)
{
	u32 i, x = 0x811c9dc5u;

	for (i = 0; i < SDP_LEN / 4; i++) x = (x ^ rd(&g_sdp[i])) * 0x01000193u;
	for (i = 0; i < LINK_LEN / 4; i++) x = (x ^ rd(&g_link[i])) * 0x01000193u;
	return x;
}

/* the address, without its pad byte: lap u32 at +4, uap u8 at +8, pad, nap u16 at +0xa */
static u32 adr0(void) { return rd(&g_link[1]); }
static u32 adr1(void) { return rd(&g_link[2]) & 0xFF00FFFFu; }

static u32 read_hids(void)
{
	static const char *const k[] = { " idx=", " ret=", " used=", " valid=", " id=", " sony=" };
	u32 v[6], i, n = 0;

	for (i = 0; i < N_HID; i++) {
		g_hid[i][0] = g_hid[i][1] = 0;
		v[0] = i;
		v[1] = get(T_HID, i);
		v[2] = rd(&g_link[3]) >> 24;                                    /* +0xc */
		v[3] = rd(&g_sdp[1]) >> 24;                                     /* +4 */
		v[4] = rd(&g_sdp[1]) << 16 | rd(&g_sdp[2]) >> 16;               /* vid +6, pid +8 */
		v[5] = v[1] == 0 && v[2] == 1 && v[3] == 1 && rd(&g_link[0]) == 4 && rd(&g_sdp[0]) == 4 && (adr0() | adr1()) != 0
			&& (v[4] == 0x054c05c4u || v[4] == 0x054c09ccu || v[4] == 0x054c0ce6u || v[4] == 0x054c0df2u);
		if (v[5]) {
			g_hid[i][0] = adr0();
			g_hid[i][1] = adr1();
			n++;
		}
		log_kv(cursor, "hid", 6, k, v);
	}
	return n;
}

/* 1 = the controller record just read (ret) is a DS4's: kept as a DS3, and its address is one of g_hid */
static u32 is_false(u32 ret)
{
	u32 i;

	if (ret || (adr0() | adr1()) == 0 || rd(&g_link[0]) != 4 || rd(&g_link[0x70 / 4]) != 0x054c0268u) return 0;
	for (i = 0; i < N_HID; i++)
		if ((g_hid[i][0] | g_hid[i][1]) != 0 && g_hid[i][0] == adr0() && g_hid[i][1] == adr1()) return 1;
	return 0;
}

/* bit N = slot N (0 = controller1) holds a false record */
static u32 read_ctls(const char *when, u32 first, u32 *hits, u32 *changed)
{
	static const char *const k[] = { " idx=", " ret=", " used=", " match=" };
	static const char *const t[] = { " used=", " unreadable=", " matches=", " mask=" };
	u32 v[4], s[4] = { 0, 0, 0, 0 }, i;

	*changed = 0;
	for (i = 0; i < N_CTL; i++) {
		v[0] = i;
		v[1] = get(T_CTL, i);
		v[2] = v[1] == 0 && (adr0() | adr1()) != 0;
		v[3] = is_false(v[1]);
		s[0] += v[2];
		s[1] += v[1] != 0;
		s[2] += v[3];
		s[3] |= v[3] << i;
		if (first) g_sum[i] = sum();
		else if (g_sum[i] != sum()) *changed |= 1u << i;
		if (first) log_kv(cursor, "controller", 4, k, v);
	}
	log_kv(cursor, when, 4, t, s);
	*hits = s[2];
	return s[3];
}

#if CTL_WRITE
static u32 g_set[2] __attribute__((aligned(8)));
static u32 g_zsdp[SDP_LEN / 4] __attribute__((aligned(16)));            /* never written: the zero record */
static u32 g_zlink[LINK_LEN / 4] __attribute__((aligned(16)));

/* all bytes of the record just read: 0 = all of them are zero */
static u32 any_byte(void)
{
	u32 i, x = 0;

	for (i = 0; i < SDP_LEN / 4; i++) x |= rd(&g_sdp[i]);
	for (i = 0; i < LINK_LEN / 4; i++) x |= rd(&g_link[i]);
	return x;
}

#ifndef CTL_NO_WIPE
/* 1 = slot idx is zero now and was read back so */
static int wipe(u32 idx)
{
	static const char *const k[] = { " idx=", " set=", " readback=", " zero=" };
	u32 v[4];

	if (!is_false(get(T_CTL, idx))) { log_kv(cursor, "no longer the same: left alone", 1, k, &idx); return 0; }
	v[0] = idx;
	v[1] = (u32)call_desc4((u32)A32(g_set), T_CTL, idx, A32(g_zsdp), A32(g_zlink));
	v[2] = get(T_CTL, idx);
	v[3] = any_byte() == 0;
	log_kv(cursor, "wiped", 4, k, v);
	return v[1] == 0 && v[2] == 0 && v[3];
}
#endif
#endif

#ifndef CTL_OWN_MAIN                     /* ctlrest.c and ctlfix.c bring their own */
static void plugin_main(void)
{
	u32 mask, hits, changed;

	while (!plugin_stop && (u32)GetCurrentRunningMode() != 0)
		plugin_sleep(500000);
	if (plugin_stop) return;
	if (!code_ok()) { log_kv(cursor, "finished: stopped, nothing written", 0, 0, 0); return; }
	((volatile u32 *)g_get)[0] = VSH_GET;
	((volatile u32 *)g_get)[1] = VSH_TOC_;
	if (!read_hids()) { log_kv(cursor, "finished: no Sony pad in the hid list, nothing written", 0, 0, 0); return; }
	mask = read_ctls("before:", 1, &hits, &changed);
	if (!hits) { log_kv(cursor, "finished: no false record, nothing written", 0, 0, 0); return; }
	if (hits > MAX_HITS) { log_kv(cursor, "finished: too many matches, nothing written", 0, 0, 0); return; }
#if CTL_WRITE
	{
		static const char *const k[] = { " wiped=", " left=", " others_changed=" };
		u32 i, v[3] = { 0, 0, 0 };

		((volatile u32 *)g_set)[0] = VSH_SET;
		((volatile u32 *)g_set)[1] = VSH_TOC_;
		for (i = 0; i < N_CTL; i++) {
			if (!(mask >> i & 1)) continue;
			if (plugin_stop || (u32)GetCurrentRunningMode() != 0) break;    /* a game started: leave the rest */
			if (!wipe(i)) break;                                            /* the first failure ends it */
			v[0]++;
		}
		read_ctls("after:", 0, &v[1], &changed);
		v[2] = changed & ~mask;
		log_kv(cursor, v[0] == hits && v[1] == 0 ? "finished: DONE" : "finished: NOT done", 3, k, v);
	}
#else
	(void)mask;
	log_kv(cursor, "finished: dry run, nothing written", 0, 0, 0);
#endif
}
#endif
