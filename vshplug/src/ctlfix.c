/* ctlfix: the release form of ctlwipe. WRITES THE REGISTRY, once, and only after the user pressed the button in Prism.
 * Prism counts the false DS4 records read-only, writes the request "PRISMCTL1 count=N\n", loads this module and is then
 * left by the user. Here: wait until the XMB is in front and 5 s more, take the request (deleted BEFORE anything else, so it can
 * never run twice; not deletable = nothing done), then write only if VSH is the 4.93 code, EVERY hid and controller record
 * is readable, and the module finds exactly N false records itself. One result line with counts for Prism to read.
 * The rule, the calls and "never log an address, key or name": ctlcore.h. No request = nothing is done, no result. */
#define PLUGIN_NAME "ctlfix"
#define CTL_WRITE 1
#define CTL_OWN_MAIN
#include "ctlcore.h"

extern u64 cellFsRead(s32 fd, void *buf, u64 nbytes, u64 *nread);
extern u64 cellFsUnlink(const char *path);

#define REQ_PATH "/dev_hdd0/tmp/prism_ctlfix.txt"
#define RES_PATH "/dev_hdd0/tmp/prism_ctlfix_result.txt"
#define SETTLE_US 5000000

enum { END_DONE, END_CODE, END_NOPAD, END_UNREADABLE, END_COUNT, END_NOT_ALL };
static u32 g_res[7];    /* end, asked, found, wiped, left, unreadable, others changed */

/* N of the request, 1 .. MAX_HITS; 0 = no request, not ours, or it could not be deleted */
static u32 take_request(void)
{
	static const char want[] = "PRISMCTL1 count=";
	static const char *const k[] = { " read=", " size=", " delete=" };
	static char b[32];
	s32 fd = -1;
	u64 got = 0;
	u32 v[3], i;

	if ((s32)cellFsOpen(REQ_PATH, 0, &fd, 0, 0) != 0) { log_kv(cursor, "no request: nothing done", 0, 0, 0); return 0; }
	v[0] = (u32)cellFsRead(fd, b, sizeof b, &got);
	cellFsClose(fd);
	v[1] = (u32)got;
	v[2] = (u32)cellFsUnlink(REQ_PATH);
	log_kv(cursor, "request", 3, k, v);
	if (v[0] || v[2] || v[1] != sizeof want - 1 + 2) return 0;
	for (i = 0; i < sizeof want - 1; i++) if (b[i] != want[i]) return 0;
	if (b[i] < '1' || b[i] > '0' + MAX_HITS || b[i + 1] != '\n') return 0;
	return (u32)(b[i] - '0');
}

static void write_result(void)
{
	static const char *const k[] = { " end=", " asked=", " found=", " wiped=", " left=", " unreadable=", " changed=" };
	char line[160], *p = line;
	s32 fd = -1;
	u64 wrote = 0;
	u32 i;

	p = put(p, "PRISMCTL1");
	for (i = 0; i < 7; i++) { p = put(p, k[i]); p = put_hex(p, g_res[i]); }
	p = put(p, "\n");
	*p = 0;
	log_kv(cursor, g_res[0] == END_DONE ? "finished: DONE" : "finished: NOT done", 5, k, g_res);
	if ((s32)cellFsOpen(RES_PATH, O_WRONLY | O_CREAT | O_TRUNC, &fd, 0, 0) != 0) return;
	cellFsWrite(fd, line, (u32)strlen(line), &wrote);
	cellFsClose(fd);
}

static u32 clean(u32 asked)
{
	u32 i, mask, hits, changed;

	if (!code_ok()) return END_CODE;
	((volatile u32 *)g_get)[0] = VSH_GET;
	((volatile u32 *)g_get)[1] = VSH_TOC_;
	for (i = 0; i < N_HID; i++) g_res[5] += get(T_HID, i) != 0;
	for (i = 0; i < N_CTL; i++) g_res[5] += get(T_CTL, i) != 0;
	if (g_res[5]) return END_UNREADABLE;
	if (!read_hids()) return END_NOPAD;
	mask = read_ctls("before:", 1, &hits, &changed);
	g_res[2] = hits;
	if (hits != asked) return END_COUNT;
	((volatile u32 *)g_set)[0] = VSH_SET;
	((volatile u32 *)g_set)[1] = VSH_TOC_;
	for (i = 0; i < N_CTL; i++) {
		if (!(mask >> i & 1)) continue;
		if (plugin_stop || (u32)GetCurrentRunningMode() != 0) break;    /* a game started: leave the rest */
		if (!wipe(i)) break;                                            /* the first failure ends it */
		g_res[3]++;
	}
	read_ctls("after:", 0, &g_res[4], &changed);
	g_res[6] = changed & ~mask;
	return g_res[3] == hits && g_res[4] == 0 ? END_DONE : END_NOT_ALL;
}

static void plugin_main(void)
{
	u32 n;

	for (n = 0; n < SETTLE_US / 500000 && !plugin_stop; ) { /* the XMB in front for 5 s without a break */
		n = (u32)GetCurrentRunningMode() == 0 ? n + 1 : 0;
		plugin_sleep(500000);
	}
	if (plugin_stop || (u32)GetCurrentRunningMode() != 0) return;   /* the request stays; Prism takes it back */
	if (!(n = take_request())) return;
	g_res[1] = n;
	g_res[0] = clean(n);
	write_result();
}
