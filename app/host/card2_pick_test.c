/* card2_pick_test.c: src/cardpick.c's slot 2 code RUN on the PC (0.99, src/card2.h): what a PS2 start hands to the
 * start block for slot 2 (card_pick, with every way slot 1 can come out), what it tells the player when the saved
 * choice cannot be used, the game page's popup (rows, grey rows, what X saves) and the row's text.
 * cardpick.c is compiled in; everything under it is a stand-in here: the game's settings file, the card list, the
 * pad (a script of button words), the screen (what the last frame showed). ne_route is the real src/ne_gate.c and
 * the model table is src/check.c's (host/model_cut.py), as in card32_pick_test.c. No card file is opened.
 * Built both ways (PRISM_NE_CARD32 on and off). Exit code = failures (98 at most). */
#include <unistd.h>
#include <stdarg.h>
static long t_slept;
#define usleep(x) (t_slept += (long)(x), 0)
#include "cardpick.c"
#include "ne_install.h"

check_t chk;
static card_t t_cards[4];
card_t *cards = t_cards;
int n_cards;
unsigned frame;
int gfx_dead;
unsigned long long ui_now_s;

/* ---- the game's settings file ---- */
static char t_set[3][2][80];	/* card, card2, server: [0] the key, [1] the value ("" = not there) */
static int t_set_fail, t_sets;

static int t_key(const char *k)
{
	return !strcmp(k, "card") ? 0 : !strcmp(k, "card2") ? 1 : 2;
}

int gs_game_get(const game_t *g, const char *k, char *out, int n)
{
	(void)g;
	out[0] = 0;
	if (!t_set[t_key(k)][1][0])
		return 0;
	snprintf(out, (size_t)n, "%s", t_set[t_key(k)][1]);
	return 1;
}

int gs_game_set(const game_t *g, const char *k, const char *v)
{
	(void)g;
	t_sets++;
	if (t_set_fail)
		return -1;
	snprintf(t_set[t_key(k)][1], 80, "%s", v ? v : "");
	return 0;
}

int gs_old_live(void) { return 0; }

/* ---- the start block's two choices ---- */
static char t_c1[0x80], t_c2[0x80];
static int t_mode, t_c2_sets;

void ps2cap_card_set(const char *file) { snprintf(t_c1, sizeof t_c1, "%s", file ? file : ""); }
const char *ps2cap_card_get(void) { return t_c1; }
void ps2cap_card2_set(int mode, const char *file)
{
	t_c2_sets++;
	t_mode = mode;
	snprintf(t_c2, sizeof t_c2, "%s", mode == C2_FILE && file ? file : "");
}

/* ---- the cards, the console ---- */
static int t_exact = 1;
static char t_x1[0x81], t_x2[0x81];

int ne_prism_exact(void) { return t_exact; }
int vmc_load_all(void) { return n_cards; }
int vmc_listed32(int k) { return strstr(t_cards[k].name, "32") != NULL; }
int vmc_file_is32(const char *path) { return strstr(path, "32") != NULL; }
int vmc_load(card_t *c, const char *path) { (void)path; memset(c, 0, sizeof *c); return 0; }
void vmc_free(card_t *c) { (void)c; }
int vmc_bank_part(const char *name, char *base, int base_n) { snprintf(base, (size_t)base_n, "%s", name); return 0; }
int vmc_bank_save_is_game(const char *dir, const char *id) { (void)dir; (void)id; return 0; }
int vmc_bank_suggest(const vmc_bank_info *p, int n) { (void)p; (void)n; return -1; }
int ne_direct_slots(char n1[0x81], char n2[0x81]) { snprintf(n1, 0x81, "%s", t_x1); snprintf(n2, 0x81, "%s", t_x2); return 0; }
int ps2cap_xmb_slots(char n1[0x81], char n2[0x81]) { snprintf(n1, 0x81, "%s", t_x1); snprintf(n2, 0x81, "%s", t_x2); return 0; }
int ne_online_on(void) { return 0; }
int netcopy_order(const char *part, const char *last, const char *xmb1, const char *const *all, int nall, const char **out, int max)
{ (void)part; (void)last; (void)xmb1; (void)all; (void)nall; (void)out; (void)max; return 0; }
int netcopy(const char *dir, const char *part, const char *const *src, int nsrc, char *used, int used_n, char *why, int why_n)
{ (void)dir; (void)part; (void)src; (void)nsrc; (void)used; (void)used_n; (void)why; (void)why_n; return 0; }
void netcopy_line(char *out, int n, const char *src, const char *part, int r, const char *why)
{ (void)src; (void)part; (void)r; (void)why; if (n) out[0] = 0; }
int dp_load(const char *file) { (void)file; return 0; }
int dp_count(void) { return 0; }
const dp_preset *dp_get(int k) { (void)k; return NULL; }
int dp_find(const char *name) { (void)name; return -1; }
int dp_suggest(const char *serial) { (void)serial; return -1; }
int dp_apply(const char *dir, const char *part, int preset, unsigned long long now_s, char *first, int first_n, char *why, int why_n)
{ (void)dir; (void)part; (void)preset; (void)now_s; (void)first; (void)first_n; (void)why; (void)why_n; return 0; }
void dp_say(char *out, int n, int r, const char *preset, const char *card, const char *first, const char *why)
{ (void)r; (void)preset; (void)card; (void)first; (void)why; if (n) out[0] = 0; }

/* ---- the screen and the pad ---- */
static char t_prog[600], t_title[80];
static cardpop_row t_rows[16];
static int t_drawn, t_n, t_sel;
static unsigned t_pad[80];
static int t_pad_n, t_pad_i, t_over;

void progress(const void *g, const char *head, const char *title, float done, const char *what)
{
	size_t l = strlen(t_prog);

	(void)g; (void)head; (void)title; (void)done;
	snprintf(t_prog + l, sizeof t_prog - l, "%s\n", what);
}
void backdrop(void) { }
void ui_draw(void) { }
void gfx_present(void) { }
void rect(float x0, float y0, float x1, float y1, col_t c) { (void)x0; (void)y0; (void)x1; (void)y1; (void)c; }
void frame_rect(float x0, float y0, float x1, float y1, float t, col_t c) { (void)x0; (void)y0; (void)x1; (void)y1; (void)t; (void)c; }
void spectrum_bar(float x0, float x1, float y, float h, int stops, int alpha) { (void)x0; (void)x1; (void)y; (void)h; (void)stops; (void)alpha; }
int cardpop_top(int sel, int top, int n) { (void)sel; (void)top; (void)n; return 0; }
void cardpop_draw(const cardpop_row *r, int n, int sel, int top, const char *title, const char *sub, const char *hint)
{
	int i;

	(void)top; (void)sub; (void)hint;
	t_drawn++;
	t_n = n;
	t_sel = sel;
	snprintf(t_title, sizeof t_title, "%s", title);
	for (i = 0; i < n && i < 16; i++)
		t_rows[i] = r[i];
}
/* the script; past its end: Circle pressed and let go for ever, so no loop can hang, and the test says so */
unsigned pad_buttons(void)
{
	if (t_pad_i < t_pad_n)
		return t_pad[t_pad_i++];
	return (t_over++ & 1) ? PAD_CIRCLE : 0;
}

/* a script: the buttons one after another, each pressed for one frame and let go for one; two idle frames first (the
 * first is the function's own look at what is held, the second lets one frame be drawn) */
static void pad(int n, ...)
{
	va_list ap;
	int i;

	t_pad_n = t_pad_i = t_over = 0;
	t_pad[t_pad_n++] = 0;
	t_pad[t_pad_n++] = 0;
	va_start(ap, n);
	for (i = 0; i < n; i++)
	{
		t_pad[t_pad_n++] = va_arg(ap, unsigned);
		t_pad[t_pad_n++] = 0;
	}
	va_end(ap);
}

static int n, fails;

static void ok(int good, const char *what)
{
	n++;
	if (!good && fails++ < 40)
		printf("FAIL  %s  [slot 1 '%s', slot 2 mode %d '%s', said '%s', setting '%s']\n", what, t_c1, t_mode, t_c2, t_prog, t_set[1][1]);
}

static game_t g;

static void world(int kind, const char *card, const char *card2, const char *x1, const char *x2)
{
	memset(&chk, 0, sizeof chk);
	chk.model = 8;
	chk.nonbc = model_family(8) == 3;
	chk.ne = NE_INSTALLED;
	t_exact = 1;
	memset(&g, 0, sizeof g);
	g.kind = (u8)kind;	/* 0: an image on the hard disk (Prism's netemu route); 4: the disc in the drive (not) */
	g.where = 2;
	snprintf(g.id, sizeof g.id, "SLUS_123.45");
	snprintf(g.name, sizeof g.name, "Game.iso");
	snprintf(g.path, sizeof g.path, "/dev_hdd0/PS2ISO/Game.iso");
	snprintf(g.shown, sizeof g.shown, "Game");
	memset(t_cards, 0, sizeof t_cards);
	snprintf(t_cards[0].name, sizeof t_cards[0].name, "A8");
	snprintf(t_cards[1].name, sizeof t_cards[1].name, "B32");
	snprintf(t_cards[2].name, sizeof t_cards[2].name, "C32");
	snprintf(t_cards[3].name, sizeof t_cards[3].name, "D8");
	n_cards = 4;
	memset(t_set, 0, sizeof t_set);
	snprintf(t_set[0][1], 80, "%s", card);
	snprintf(t_set[1][1], 80, "%s", card2);
	snprintf(t_x1, sizeof t_x1, "%s", x1);
	snprintf(t_x2, sizeof t_x2, "%s", x2);
	t_set_fail = t_sets = 0;
	t_prog[0] = 0;
	t_slept = 0;
	t_drawn = 0;
	t_c2_sets = 0;
	pad(0);
}

/* one start; the slot 2 outcome wanted. said: a piece of the STARTING line ("" = nothing about slot 2 is said) */
static void start(const char *what, int want_r, const char *want_c1, int want_mode, const char *want_c2, const char *said)
{
	char m[300], had[80];
	int r;

	snprintf(had, sizeof had, "%s", t_set[1][1]);
	/* what an earlier start left must never be used: something else is set first */
	ps2cap_card_set("Old.VM2");
	ps2cap_card2_set(C2_FILE, "Old2.VM2");
	r = card_pick(&g);
	snprintf(m, sizeof m, "%s: card_pick returns %d", what, want_r);
	ok(r == want_r, m);
	if (want_c1)
	{
		snprintf(m, sizeof m, "%s: slot 1's choice is [%s]", what, want_c1);
		ok(!strcmp(t_c1, want_c1), m);
	}
	snprintf(m, sizeof m, "%s: slot 2's mode is %d", what, want_mode);
	ok(t_mode == want_mode, m);
	snprintf(m, sizeof m, "%s: slot 2's file is [%s]", what, want_c2);
	ok(!strcmp(t_c2, want_c2), m);
	snprintf(m, sizeof m, "%s: the STARTING screen says [%s]", what, said);
	ok(said[0] ? strstr(t_prog, said) != NULL : !strstr(t_prog, "Slot 2"), m);
	snprintf(m, sizeof m, "%s: a line about slot 2 stays long enough to read, and only then is there a wait for it", what);
	ok(said[0] ? t_slept >= 2500000 : !strstr(t_prog, "Slot 2"), m);
	snprintf(m, sizeof m, "%s: a start saves nothing, the slot 2 choice is as it was", what);
	ok(t_sets == 0 && !strcmp(t_set[1][1], had), m);
	card_pick_drop();
}

int main(void)
{
#ifdef PRISM_NE_CARD32
	const int big = 1;
#else
	const int big = 0;
#endif
	char v[64];
	int r;

	/* ---- 1. a start ---- */
	world(0, "", "", "X1.VM2", "X2.VM2");
	start("nothing chosen", 0, "", C2_XMB, "", "");
	world(0, "", "none", "X1.VM2", "X2.VM2");
	start("slot 2: no card", 0, "", C2_EMPTY, "", "");
	world(0, "", "D8.VM2", "X1.VM2", "X2.VM2");
	start("slot 2: an 8 MB card, slot 1 left to the XMB", 0, "", C2_FILE, "D8.VM2", "");
	world(0, "A8.VM2", "D8.VM2", "X1.VM2", "X2.VM2");
	start("both chosen", 0, "A8.VM2", C2_FILE, "D8.VM2", "");
	world(0, "A8.VM2", "d8.vm2", "X1.VM2", "X2.VM2");
	start("slot 2 saved in another spelling: the file's own name is handed over", 0, "A8.VM2", C2_FILE, "D8.VM2", "");
	world(0, "A8.VM2", "a8.vm2", "X1.VM2", "X2.VM2");
	start("the same card for both slots", 0, "A8.VM2", C2_EMPTY, "", "Slot 2 is empty: A8 is slot 1's card");
	/* two files that differ in case alone (hand copies), in either order in the list: each slot gets the one it saved */
	world(0, "", "a8.VM2", "X1.VM2", "X2.VM2");
	snprintf(t_cards[3].name, sizeof t_cards[3].name, "a8");
	start("two cards differ in case alone, slot 2 saved the later one", 0, "", C2_FILE, "a8.VM2", "");
	world(0, "", "A8.VM2", "X1.VM2", "X2.VM2");
	snprintf(t_cards[0].name, sizeof t_cards[0].name, "a8");
	snprintf(t_cards[3].name, sizeof t_cards[3].name, "A8");
	start("two cards differ in case alone, slot 2 saved the later one (the other order)", 0, "", C2_FILE, "A8.VM2", "");
	world(0, "a8.VM2", "D8.VM2", "X1.VM2", "X2.VM2");
	snprintf(t_cards[1].name, sizeof t_cards[1].name, "a8");
	start("two cards differ in case alone, slot 1 saved the later one", 0, "a8.VM2", C2_FILE, "D8.VM2", "");
	world(0, "-", "D8.VM2", "D8.VM2", "X2.VM2");
	start("slot 1 = the XMB's card, slot 2 = that very card", 0, "", C2_EMPTY, "", "is slot 1's card");
	world(0, "", "D8.VM2", "d8.vm2", "X2.VM2");
	start("slot 1 never chosen, slot 2 = the XMB's slot 1 card", 0, "", C2_EMPTY, "", "is slot 1's card");
	world(0, "", "D8.VM2", "", "");
	start("the XMB's cards not known: slot 2's choice is used", 0, "", C2_FILE, "D8.VM2", "");
	world(0, "A8.VM2", "Gone.VM2", "X1.VM2", "X2.VM2");
	start("slot 2's card is no longer there", 0, "A8.VM2", C2_XMB, "", "Slot 2 left to the XMB: Gone is not there");
	ok(!strcmp(t_set[1][1], "Gone.VM2"), "a card that is gone stays the saved choice (it may come back)");
	world(0, "", "-", "X1.VM2", "X2.VM2");
	start("slot 2 saved as a dash: never taken for the XMB's row", 0, "", C2_XMB, "", "is not there");
	world(0, "", "ask", "X1.VM2", "X2.VM2");
	start("slot 2 saved as ask: there is no such choice", 0, "", C2_XMB, "", "is not there");
	world(0, "A8.VM2", "C32.VM2", "X1.VM2", "X2.VM2");
	if (big)
		start("a true 32 MB card in slot 2, hard disk start", 0, "A8.VM2", C2_FILE, "C32.VM2", "");
	else
		start("a true 32 MB card in slot 2, a package without them", 0, "A8.VM2", C2_XMB, "", "Slot 2 left to the XMB: C32 cannot be used");
	world(4, "A8.VM2", "C32.VM2", "X1.VM2", "X2.VM2");
	start("a true 32 MB card in slot 2, the disc in the drive", 0, "A8.VM2", C2_XMB, "", "Slot 2 left to the XMB: C32 cannot be used");
	world(4, "A8.VM2", "D8.VM2", "X1.VM2", "X2.VM2");
	start("an 8 MB card in slot 2, the disc in the drive", 0, "A8.VM2", C2_FILE, "D8.VM2", "");
	world(0, "B32.VM2", "C32.VM2", "X1.VM2", "X2.VM2");
	if (big)
		start("a 32 MB card in each slot", 0, "B32.VM2", C2_FILE, "C32.VM2", "");
	world(0, "B32.VM2", "b32.vm2", "X1.VM2", "X2.VM2");
	if (big)
		start("one 32 MB card for both slots", 0, "B32.VM2", C2_EMPTY, "", "is slot 1's card");
	world(0, "A8.VM2", "D8.VM2", "X1.VM2", "X2.VM2");
	chk.ne = NE_STOCK;
	start("an 8 MB card in slot 2 needs no netemu of Prism's", 0, "A8.VM2", C2_FILE, "D8.VM2", "");
	world(0, "A8.VM2", "C32.VM2", "X1.VM2", "X2.VM2");
	chk.ne = NE_STOCK;
	start("a 32 MB card in slot 2 without Prism's netemu", 0, "A8.VM2", C2_XMB, "", "C32 cannot be used");
	world(0, "A8.VM2", "C32.VM2", "X1.VM2", "X2.VM2");
	t_exact = 0;
	start("a 32 MB card in slot 2 when Prism cannot tell which netemu is installed", 0, "A8.VM2", C2_XMB, "", "C32 cannot be used");
	/* slot 1's saved card is gone: the XMB's card this time, and slot 2 is held against THAT */
	world(0, "Gone.VM2", "D8.VM2", "D8.VM2", "X2.VM2");
	start("slot 1's card gone, slot 2 = the XMB's slot 1 card", 0, "", C2_EMPTY, "", "is slot 1's card");
	world(0, "Gone.VM2", "A8.VM2", "D8.VM2", "X2.VM2");
	start("slot 1's card gone, slot 2 another card", 0, "", C2_FILE, "A8.VM2", "");
	/* "Ask at start": slot 1 comes from the sheet; slot 2 follows what was picked there */
	world(0, "ask", "A8.VM2", "X1.VM2", "X2.VM2");
	pad(1, PAD_CROSS);	/* the sheet opens on the XMB's card */
	start("slot 1 asked, the XMB's card picked", 0, "", C2_FILE, "A8.VM2", "");
	world(0, "ask", "A8.VM2", "X1.VM2", "X2.VM2");
	pad(2, PAD_DOWN, PAD_CROSS);	/* the XMB's row is the sheet's last: Down goes to row 0, A8 */
	start("slot 1 asked, slot 2's own card picked there", 0, "A8.VM2", C2_EMPTY, "", "is slot 1's card");
	world(0, "ask", "A8.VM2", "X1.VM2", "X2.VM2");
	pad(1, PAD_CIRCLE);
	start("slot 1 asked, the player said not now", -1, "", C2_XMB, "", "");
	/* slot 1 saved as "the XMB's card" where a four-part card exists: the start reaches the lookup, and the dash is
	 * the XMB's row, not a card that cannot be used */
	world(0, "-", "D8.VM2", "X1.VM2", "X2.VM2");
	t_cards[1].bank = 1;
	start("slot 1 = the XMB's card, saved, with a four-part card on the disk", 0, "", C2_FILE, "D8.VM2", "");
	ok(strstr(t_prog, "The XMB's card") && !strstr(t_prog, "cannot be used"), "and the start says The XMB's card, not that a card cannot be used");
	ok(t_over == 0, "the scripts above were long enough (no start ran past its script)");

	/* ---- 2. the game page's popup ---- */
	world(0, "", "", "X1.VM2", "X2.VM2");
	n_cards = 0;
	r = card2_choose(&g);
	ok(r == 1 && t_drawn == 0, "no PS2 card on the hard disk: no popup, 1");
	world(0, "", "", "X1.VM2", "X2.VM2");
	pad(1, PAD_CIRCLE);
	r = card2_choose(&g);
	ok(r == -1 && t_sets == 0, "Circle: back, nothing saved");
	ok(t_drawn > 0 && t_n == 6, "the list: four cards, the XMB's card, No card");
	ok(!strcmp(t_title, "Memory card for slot 2"), "the popup's title names slot 2");
	ok(!strcmp(t_rows[0].name, "A8") && !strcmp(t_rows[1].name, "B32") && !strcmp(t_rows[2].name, "C32") && !strcmp(t_rows[3].name, "D8"),
		"the cards in the list's order");
	ok(!strcmp(t_rows[4].name, "The XMB's card") && !strcmp(t_rows[4].info, "X2.VM2"), "the XMB's row shows the XMB's slot 2 card");
	ok(!strcmp(t_rows[5].name, "No card") && !strcmp(t_rows[5].info, "slot 2 stays empty"), "the last row: no card");
	ok(t_sel == 4, "nothing saved: the popup opens on the XMB's card");
	ok(!strcmp(t_rows[0].info, "8 MB card") && !t_rows[0].grey && !t_rows[3].grey && !t_rows[4].grey && !t_rows[5].grey,
		"8 MB cards, the XMB's card and No card can always be chosen");
	ok(big ? !t_rows[1].grey && !t_rows[2].grey && !strcmp(t_rows[1].info, "32 MB card")
		: t_rows[1].grey && t_rows[2].grey && !strcmp(t_rows[1].info, card32_why(CARD32_NO_BUILD)),
		"a true 32 MB card: offered for a hard disk start where the package has them, grey with the reason where not");
	world(0, "", "", "", "");
	pad(1, PAD_CIRCLE);
	card2_choose(&g);
	ok(!strcmp(t_rows[4].info, "as set at the XMB"), "the XMB's slot 2 card not known: the row says so");
	world(4, "", "", "X1.VM2", "X2.VM2");
	pad(1, PAD_CIRCLE);
	card2_choose(&g);
	ok(t_rows[1].grey && t_rows[2].grey && !t_rows[0].grey && !t_rows[3].grey
		&& !strcmp(t_rows[1].info, card32_why(big ? CARD32_NO_START : CARD32_NO_BUILD)),
		"the disc in the drive: the 32 MB cards are grey and say why, the 8 MB cards are not");
	/* slot 1's card cannot be slot 2's */
	world(0, "A8.VM2", "", "X1.VM2", "X2.VM2");
	pad(5, PAD_UP, PAD_UP, PAD_UP, PAD_UP, PAD_CROSS);	/* from the XMB's row up to A8, X */
	t_pad[t_pad_n++] = PAD_CIRCLE;
	t_pad[t_pad_n++] = 0;
	r = card2_choose(&g);
	ok(t_rows[0].grey && !strcmp(t_rows[0].info, "slot 1's card") && !t_rows[3].grey, "slot 1's saved card is grey and says why");
	ok(t_sel == 0 && r == -1 && t_sets == 0 && !t_set[1][1][0], "X on a grey row does nothing");
	world(0, "-", "", "d8.vm2", "X2.VM2");
	pad(1, PAD_CIRCLE);
	card2_choose(&g);
	ok(t_rows[3].grey && !strcmp(t_rows[3].info, "slot 1's card") && !t_rows[0].grey,
		"slot 1 left to the XMB: the XMB's slot 1 card is grey");
	world(0, "", "", "D8.VM2", "X2.VM2");
	pad(1, PAD_CIRCLE);
	card2_choose(&g);
	ok(t_rows[3].grey && !strcmp(t_rows[3].info, "slot 1's card") && !t_rows[0].grey,
		"nothing saved for slot 1 and no four-part card: no start asks, the XMB's slot 1 card is slot 1's and grey");
	start("and a start in that world says the same of it", 0, "", C2_XMB, "", "");
	world(0, "", "", "D8.VM2", "X2.VM2");
	t_cards[1].bank = 1;	/* a four-part 32 MB card: the first start asks */
	pad(1, PAD_CIRCLE);
	card2_choose(&g);
	ok(!t_rows[3].grey && !t_rows[0].grey, "slot 1 not decided yet (a four-part card: asked at the first start): no card is grey for it");
	world(0, "ask", "", "D8.VM2", "X2.VM2");
	pad(1, PAD_CIRCLE);
	card2_choose(&g);
	ok(!t_rows[0].grey && !t_rows[3].grey, "slot 1 asked at every start: no card is grey for it");
	world(0, "B32.VM2", "", "X1.VM2", "X2.VM2");
	pad(1, PAD_CIRCLE);
	card2_choose(&g);
	ok(t_rows[1].grey && !strcmp(t_rows[1].info, "slot 1's card"), "a 32 MB card that is slot 1's: that reason comes first");
	/* what X saves */
	world(0, "A8.VM2", "", "X1.VM2", "X2.VM2");
	pad(2, PAD_UP, PAD_CROSS);
	r = card2_choose(&g);
	ok(r == 0 && !strcmp(t_set[1][1], "D8.VM2") && t_sets == 1, "X on a card saves its file");
	ok(!strcmp(t_set[0][1], "A8.VM2"), "slot 1's choice is not touched by it");
	pad(1, PAD_CIRCLE);
	card2_choose(&g);
	ok(t_sel == 3, "the popup opens on the saved card");
	pad(2, PAD_DOWN, PAD_CROSS);
	r = card2_choose(&g);
	ok(r == 0 && !t_set[1][1][0], "X on the XMB's card takes the setting away");
	pad(2, PAD_DOWN, PAD_CROSS);
	r = card2_choose(&g);
	ok(r == 0 && !strcmp(t_set[1][1], "none"), "X on No card saves none");
	pad(1, PAD_CIRCLE);
	card2_choose(&g);
	ok(t_sel == 5, "the popup opens on No card when that is saved");
	pad(2, PAD_DOWN, PAD_CROSS);	/* past the end: the first row, A8, which is slot 1's (grey) */
	t_pad[t_pad_n++] = PAD_CIRCLE;
	t_pad[t_pad_n++] = 0;
	r = card2_choose(&g);
	ok(t_sel == 0 && r == -1 && !strcmp(t_set[1][1], "none"), "Down on the last row goes to the first");
	world(0, "", "Gone.VM2", "X1.VM2", "X2.VM2");
	pad(1, PAD_CIRCLE);
	card2_choose(&g);
	ok(t_sel == 4, "a saved card that is gone: the popup opens on the XMB's card");
	world(0, "", "", "X1.VM2", "X2.VM2");
	t_set_fail = 1;
	pad(2, PAD_UP, PAD_CROSS);
	r = card2_choose(&g);
	ok(r == -2, "the choice could not be saved: -2");
	world(0, "", "", "X1.VM2", "X2.VM2");
	pad(1, PAD_TRIANGLE);
	r = card2_choose(&g);
	ok(r == -1 && t_sets == 0, "Triangle closes the popup too, nothing saved");
	ok(t_over == 0, "the scripts above were long enough (no popup ran past its script)");

	/* ---- 3. the row's text ---- */
	world(0, "", "", "X1.VM2", "X2.VM2");
	r = card2_row_text(&g, v, sizeof v);
	ok(r == 0 && !strcmp(v, "The XMB's card"), "the row: nothing saved");
	world(0, "", "none", "X1.VM2", "X2.VM2");
	r = card2_row_text(&g, v, sizeof v);
	ok(r == 1 && !strcmp(v, "No card"), "the row: no card");
	world(0, "", "D8.VM2", "X1.VM2", "X2.VM2");
	r = card2_row_text(&g, v, sizeof v);
	ok(r == 1 && !strcmp(v, "D8"), "the row: a card's name without .VM2");
	world(0, "A8.VM2", "D8.VM2", "X1.VM2", "X2.VM2");
	card_row_text(&g, v, sizeof v);
	ok(!strcmp(v, "A8"), "slot 1's row still reads its own setting");

	printf("card2_pick_test: %d checks, %d failed\n", n, fails);
	return fails > 98 ? 98 : fails;
}
