/* vmcreg: put memory cards that are already in /dev_hdd0/savedata/vmc on the XMB's list (2026-12-12).
 *
 * WHY: the XMB lists cards from its media database, not from the folder. A card made by the Prism app is only a file,
 * so the XMB never shows it. When the XMB makes a card it first has the media server MAKE THE ENTRY (folder, name, title,
 * temporary name: vmc_savedata_plugin 0x53a8), then hands it the finished file's PATH, which only completes that entry
 * (0x5f4c), then asks for a refresh of "Vmc" (0x4394). This does the same three calls. Without the first one the second
 * answers 0 and adds nothing (E01, 2026-12-12).
 * It never opens the database and never opens a card file (only cellFsStat, for the size).
 *
 * The calls, as vmc_savedata_plugin makes them (READ 2026-12-12, opl/wwecard, resume/wwe_card.md):
 *   table = xCB_GetInterface(xCore_GetInterface());  each entry is the address of an 8-byte { code, toc } descriptor
 *   table[0x000](&handle)                                            open
 *   table[0x13C](handle, "/dev_hdd0", "Vmc", -1, {folder, name}, {title, temporary name}, {0, 0}, &id)   make the entry;
 *                                                                    0x80030406 = the card is listed already
 *   table[0x14C](handle, path, &{ callback, ours }, &out, &buffer)   register; the callback comes on another thread
 *   table[0x174](handle, "/dev_hdd0", "Vmc")                         refresh
 *   table[0x004](handle); xCB_ReleaseInterface()                     close
 *
 * Input: /dev_hdd0/tmp/prism_vmcreg.txt, one card file name a line (no folder). Read once the XMB is in front (not at
 * load) AND its media database answers, then deleted BEFORE any card is handled, so nothing is ever repeated by a later
 * load. No file = nothing is done. 12-13 (slim, loaded by the app): right after Prism quit, xCB_GetInterface gave 0 and
 * the old order had already deleted the request: the interface is now asked for once a second for IFACE_WAIT_S, and a
 * request is read only once it is open; if it never opens, the request stays for the next load.
 * The module stays loaded after "finished": the Prism app unloads any "vmcreg" by name (PS3MAPI) before it loads one.
 * (Unloading itself was rejected: Cobra's unload returns into the module's freed code and its slot table goes stale.)
 * Log: /dev_hdd0/tmp/prism_vshplug.txt. A line is written BEFORE each call into the media server.
 *
 * If the callback has not come, the worker waits for it and module_stop waits with it, on purpose: leaving would let
 * the media server call into memory that is gone. An XMB restart clears that.
 */
#define PLUGIN_NAME "vmcreg"
#define PLUGIN_WORKER_STACK 0x8000      /* the media server's calls run on our thread; its own depth was not measured */
#include "plugin.h"

extern u64 cellFsRead(s32 fd, void *buf, u64 nbytes, u64 *nread);
extern u64 cellFsStat(const char *path, void *st);
extern u64 cellFsUnlink(const char *path);
extern u64 GetCurrentRunningMode(void);
extern u64 xCore_GetInterface(void);
extern u64 xCB_GetInterface(u64 core);
extern u64 xCB_ReleaseInterface(void);

#define REQ_PATH   "/dev_hdd0/tmp/prism_vmcreg.txt"
#define VMC_DIR    "/dev_hdd0/savedata/vmc/"
#define VMC_FOLDER "/dev_hdd0/savedata/vmc"
#define ALREADY    0x80030406u
#define SIZE_VM2   8650752u
#define SIZE_VM1   131072u
#define MAX_CARDS  16
#define IFACE_WAIT_S 120                /* 12-13: seconds the media database may take to come back after a game or the app */
#define NAME_MAX_  64                   /* longest file name taken, with its ".VM2" */

#define XCB_OPEN     0x000
#define XCB_CLOSE    0x004
#define XCB_INSERT   0x13C
#define XCB_REGISTER 0x14C
#define XCB_REFRESH  0x174

#define SC_SEM_CREATE  90
#define SC_SEM_DESTROY 91
#define SC_SEM_WAIT    92
#define SC_SEM_POST    94
#define WAIT_USEC      10000000ULL

#define A32(p) ((u64)(u32)(u64)(p))     /* an address as VSH passes one */

/* call_desc5(descriptor, a, b, c, d, e): calldesc.h's call_desc3 with five arguments. */
extern u64 call_desc5(u32 desc, u64 a, u64 b, u64 c, u64 d, u64 e);
__asm__(
	"\t.section \".text.call_desc5\",\"ax\",@progbits\n"
	"\t.align 2\n"
	"\t.globl .call_desc5\n"
	".call_desc5:\n"
	"\tmflr 0\n"
	"\tstd 0, 16(1)\n"
	"\tstdu 1, -128(1)\n"
	"\tstd 2, 40(1)\n"
	"\tmr 12, 3\n"
	"\tmr 3, 4\n"
	"\tmr 4, 5\n"
	"\tmr 5, 6\n"
	"\tmr 6, 7\n"
	"\tmr 7, 8\n"
	"\tlwz 0, 0(12)\n"
	"\tlwz 2, 4(12)\n"
	"\tmtctr 0\n"
	"\tbctrl\n"
	"\tld 2, 40(1)\n"
	"\taddi 1, 1, 128\n"
	"\tld 0, 16(1)\n"
	"\tmtlr 0\n"
	"\tblr\n"
	"\t.previous\n"
	"\t.section \".opd\",\"aw\",@progbits\n"
	"\t.align 3\n"
	"\t.globl call_desc5\n"
	"call_desc5:\n"
	"\t.quad .call_desc5, .TOC.@tocbase, 0\n"
	"\t.previous\n"
);

/* call_desc8(descriptor, a .. h): the same with eight arguments; h comes in the caller's parameter area (+ 112). */
extern u64 call_desc8(u32 desc, u64 a, u64 b, u64 c, u64 d, u64 e, u64 f, u64 g, u64 h);
__asm__(
	"\t.section \".text.call_desc8\",\"ax\",@progbits\n"
	"\t.align 2\n"
	"\t.globl .call_desc8\n"
	".call_desc8:\n"
	"\tmflr 0\n"
	"\tstd 0, 16(1)\n"
	"\tld 11, 112(1)\n"
	"\tstdu 1, -128(1)\n"
	"\tstd 2, 40(1)\n"
	"\tmr 12, 3\n"
	"\tmr 3, 4\n"
	"\tmr 4, 5\n"
	"\tmr 5, 6\n"
	"\tmr 6, 7\n"
	"\tmr 7, 8\n"
	"\tmr 8, 9\n"
	"\tmr 9, 10\n"
	"\tmr 10, 11\n"
	"\tlwz 0, 0(12)\n"
	"\tlwz 2, 4(12)\n"
	"\tmtctr 0\n"
	"\tbctrl\n"
	"\tld 2, 40(1)\n"
	"\taddi 1, 1, 128\n"
	"\tld 0, 16(1)\n"
	"\tmtlr 0\n"
	"\tblr\n"
	"\t.previous\n"
	"\t.section \".opd\",\"aw\",@progbits\n"
	"\t.align 3\n"
	"\t.globl call_desc8\n"
	"call_desc8:\n"
	"\t.quad .call_desc8, .TOC.@tocbase, 0\n"
	"\t.previous\n"
);

/* Everything the media server may still hold a pointer to is static, never on the stack. */
static struct {                         /* what the XMB's wrapper keeps at +0x18 of its object */
	u64 id;                         /* +0x18: 0 */
	u32 p_id, one_a, one_b, out;    /* +0x20: address of id, 1, 1; +0x2C: 0 */
} g_buf __attribute__((aligned(16)));
static u32 g_listener[2];               /* { callback descriptor, ours } */
static volatile u32 g_result, g_came;
static u32 g_sem, g_handle;
static u64 g_id;                        /* the new entry, as the media server names it */
static char g_name[NAME_MAX_ + 1], g_tmp[NAME_MAX_ + 8];
static char g_path[sizeof VMC_DIR + NAME_MAX_];
static char g_req[MAX_CARDS * (NAME_MAX_ + 2) + 1];

/* Runs on a thread of the media server: store, post, return. No library call, no log. */
static void registered(u64 unused, u64 result, u64 ours)
{
	(void)unused; (void)ours;
	g_result = (u32)result;
	g_came = 1;
	lv2sc(SC_SEM_POST, g_sem, 1, 0, 0, 0, 0);
}

static void log1(const char *what, const char *key, u32 v) { log_kv(cursor, what, 1, &key, &v); }

/* "vmcreg <what> <name>" */
static void log_name(const char *what, const char *name)
{
	char line[160], *p = line;

	p = put(p, cursor); p = put(p, " "); p = put(p, what); p = put(p, " "); p = put(p, name); p = put(p, "\n");
	*p = 0;
	log_write(line);
}

static int starts(const char *s, const char *with) { while (*with) if (*s++ != *with++) return 0; return 1; }

/* 0 = a card we may register; its path is then in g_path */
static const char *refuse(const char *name)
{
	u64 st[16];                             /* CellFsStat is PACKED: the size is the u64 at + 36 (Sony's code reads it there) */
	const volatile u32 *w = (const volatile u32 *)st;
	u32 n = (u32)strlen(name), want, i;
	char *p;

	if (n < 5 || n > NAME_MAX_) return "refused (name length):";
	for (i = 0; i < n; i++)
		if (name[i] == '/' || (unsigned char)name[i] < 0x20) return "refused (character in the name):";
	if (starts(name, "_NEW_") || starts(name, "__SCE") || starts(name, "_RN_")) return "refused (the XMB's own):";
	if (starts(name + n - 4, ".VM2")) want = SIZE_VM2;
	else if (starts(name + n - 4, ".VM1")) want = SIZE_VM1;
	else return "refused (not .VM1 / .VM2):";
	p = put(g_path, VMC_DIR);
	p = put(p, name);
	*p = 0;
	if ((s32)cellFsStat(g_path, st) != 0) return "refused (no such file):";
	if (w[9] != 0 || w[10] != want) return "refused (wrong size):";
	return 0;
}

static u32 entry(u32 table, u32 at) { return *(const volatile u32 *)(u64)(table + at); }

static int register_one(u32 table, const char *name)
{
	struct { u32 protocol, shared; u64 key; s32 flags; u32 pad; char name[8]; } attr =
		{ 2, 0x200, 0, 0, 0, "_vmcreg" };       /* the XMB's values; the name is ours */
	u32 v[2];
	static const char *const k[] = { " ret=", " result=" };
	u64 r;
	char *p;

	p = put(g_name, name); *p = 0;
	p = put(g_tmp, "_NEW_"); p = put(p, name); *p = 0;
	g_id = 0;
	log_name("making the entry", name);
	r = (u32)call_desc8(entry(table, XCB_INSERT), g_handle, A32("/dev_hdd0"), A32("Vmc"), ~0ULL,
	                    (A32(VMC_FOLDER) << 32) | A32(g_name), (A32(g_name) << 32) | A32(g_tmp), 0, A32(&g_id));
	if ((u32)r == ALREADY) { log_name("already listed, left alone:", name); return -1; }
	log1("entry", " ret=", (u32)r);
	if ((s32)r < 0) return -1;

	g_buf.id = 0; g_buf.p_id = (u32)A32(&g_buf.id); g_buf.one_a = 1; g_buf.one_b = 1; g_buf.out = 0;
	g_result = 0; g_came = 0;
	g_listener[0] = PRX_ENTRY(registered);
	g_listener[1] = (u32)A32(&g_buf);
	r = lv2sc(SC_SEM_CREATE, A32(&g_sem), A32(&attr), 0, 1, 0, 0);
	if ((u32)r) { log1("semaphore failed", " ret=", (u32)r); return -1; }

	log_name("registering", name);
	v[0] = (u32)call_desc5(entry(table, XCB_REGISTER), g_handle, A32(g_path), A32(g_listener), A32(&g_buf.out), A32(&g_buf.p_id));
	if ((s32)v[0] >= 0) {
		while (!g_came) {
			lv2sc(SC_SEM_WAIT, g_sem, WAIT_USEC, 0, 0, 0, 0);
			if (!g_came) log1("still waiting for the media server", " sem=", g_sem);
		}
		/* the callback may still be inside its post: give it time to leave our code */
		plugin_sleep(50000);
	}
	v[1] = g_result;
	log_kv(cursor, (s32)v[0] >= 0 && (s32)v[1] >= 0 ? "registered" : "NOT registered", 2, k, v);
	lv2sc(SC_SEM_DESTROY, g_sem, 0, 0, 0, 0, 0);
	return (s32)v[0] >= 0 && (s32)v[1] >= 0 ? 0 : -1;
}

static int read_request(void)
{
	s32 fd = -1;
	u64 got = 0;
	u32 r;

	if ((s32)cellFsOpen(REQ_PATH, 0, &fd, 0, 0) != 0) return 0;
	r = (u32)cellFsRead(fd, g_req, sizeof g_req - 1, &got);
	cellFsClose(fd);
	if (r || got >= sizeof g_req - 1) { log1("request file not used (unreadable or too long)", " ret=", r); got = 0; }
	g_req[got] = 0;
	if ((r = (u32)cellFsUnlink(REQ_PATH)) != 0) { log1("request file could not be deleted: nothing done", " ret=", r); return 0; }
	return got != 0;
}

static void plugin_main(void)
{
	u32 core = 0, table = 0, r, done = 0, n = 0, t = 0;
	char *p, *name;
	const char *why;

	/* The request is read only once the XMB is in front: the Prism app loads this while it runs and may add
	 * cards until it quits. Unloaded while waiting (the app's next session does that): nothing read, nothing lost. */
	while (!plugin_stop && (u32)GetCurrentRunningMode() != 0)       /* only while the XMB is in front */
		plugin_sleep(500000);
	/* 12-13: then the media database; the request is not touched until it answers */
	while (!plugin_stop) {
		core = (u32)xCore_GetInterface();
		if (core) table = (u32)xCB_GetInterface(core);
		if (table || t >= IFACE_WAIT_S) break;
		plugin_sleep(1000000);
		t++;
	}
	if (plugin_stop) {
		if (table) xCB_ReleaseInterface();
		log_kv(cursor, "stopped while waiting: nothing done", 0, 0, 0); return;
	}
	if (!table) { log1("no media database interface: request left for the next load", " core=", core); return; }
	log1("media database ready", " after s=", t);
	log1("opening", " table=", table);
	r = (u32)call_desc5(entry(table, XCB_OPEN), A32(&g_handle), 0, 0, 0, 0);
	if (r || !g_handle) { log1("open failed: request left for the next load", " ret=", r); xCB_ReleaseInterface(); return; }
	if (!read_request()) {
		r = (u32)call_desc5(entry(table, XCB_CLOSE), g_handle, 0, 0, 0, 0);
		xCB_ReleaseInterface();
		log_kv(cursor, "no request: nothing done", 0, 0, 0); return;
	}

	for (p = g_req; *p && n < MAX_CARDS && !plugin_stop; ) {
		name = p;
		while (*p && *p != '\n' && *p != '\r') p++;
		while (*p == '\n' || *p == '\r') *p++ = 0;
		if (!*name) continue;
		n++;
		if ((why = refuse(name)) != 0) { log_name(why, name); continue; }
		if (register_one(table, name) == 0) done++;
	}
	{
		if (done)
			log1("refresh", " ret=", (u32)call_desc5(entry(table, XCB_REFRESH), g_handle, A32("/dev_hdd0"), A32("Vmc"), 0, 0));
		r = (u32)call_desc5(entry(table, XCB_CLOSE), g_handle, 0, 0, 0, 0);
		xCB_ReleaseInterface();
		log1("closed", " ret=", r);
	}
	log1("finished", " registered=", done);
}
