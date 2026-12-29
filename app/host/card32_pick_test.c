/* card32_pick_test.c: src/cardpick.c's own list building (cp_scan) RUN on the PC: which card rows of a game's
 * "Memory card" list can be chosen, for every console model, netemu state and kind of start. The file itself is
 * compiled in (its static rows are read here); the model answer is src/check.c's own table and model_family(),
 * cut out by host/model_cut.py (host/stub_v15.c's model_family never answers 3: a session's note, 0.99 test 4).
 * ne_route is the real src/ne_gate.c. The cards: an 8 MB card and two true 32 MB cards, as the list sees them
 * (vmc_listed32); no card file is opened. Exit code = failures (98 at most). */
#include "cardpick.c"
#include "ne_install.h"

check_t chk;
static card_t t_cards[3];
card_t *cards = t_cards;
int n_cards;
static int t_exact, t_asked_ne, t_asked_bc;
static char t_slot2[0x81];

int ne_prism_exact(void) { return t_exact; }
int vmc_load_all(void) { return n_cards; }
int vmc_listed32(int k) { return k > 0; }
int ne_direct_slots(char n1[0x81], char n2[0x81]) { t_asked_ne++; n1[0] = 0; snprintf(n2, 0x81, "%s", t_slot2); return 0; }
int ps2cap_xmb_slots(char n1[0x81], char n2[0x81]) { t_asked_bc++; n1[0] = 0; snprintf(n2, 0x81, "%s", t_slot2); return 0; }

static int n, fails;

static void bad(const char *what, int c, int hen, int ne, int ex, const char *start, const char *slot2, int got, int want)
{
	if (fails++ < 25)
		printf("FAIL  %s: model %d hen %d netemu %d exact %d start [%s] slot 2 [%s]: got %d, want %d\n", what, c, hen, ne, ex, start,
			slot2, got, want);
}

int main(void)
{
	/* the starts, as the games list gives them (games.h kind / where); ne = through Prism's netemu route */
	static const struct { int kind, where, ne; const char *what; } st[] = {
		{ 0, 2, 1, "hard disk" }, { 0, 3, 1, "USB 0" }, { 0, 10, 1, "USB 7" }, { 0, 14, 1, "network" },
		{ 4, 2, 0, "the disc in the drive" }, { 5, 2, 0, "a disc shortcut" }, { 6, 2, 0, "OPL" },
		{ 0, 0, 0, "a card" }, { 0, 11, 0, "the drive" }, { 0, 12, 0, "Memory Stick" },
	};
	static const char *const slots[] = { "", "c32.vm2" };	/* the XMB's slot 2: empty, or the second 32 MB card (other case) */
	int c, hen, ne, ex, w, r;
	unsigned s, z;
	game_t g;

	snprintf(t_cards[0].name, sizeof t_cards[0].name, "A8");
	snprintf(t_cards[1].name, sizeof t_cards[1].name, "B32");
	snprintf(t_cards[2].name, sizeof t_cards[2].name, "C32");
	n_cards = 3;
	for (c = -1; c <= 12; c++)
	{
		/* the model table, held against what is known of the consoles: sub-codes 1 to 3 have PS2 hardware (CECHA/B,
		 * CECHC/E), 4 and up none (CECHG and later, every slim); 0 and -1 (not read) are no known model */
		int nonbc = c >= 4;

		n++;
		if ((model_family(c) == 3) != nonbc)
			bad("check.c's model table", c, 0, 0, 0, "", "", model_family(c), nonbc ? 3 : 0);
		for (hen = 0; hen <= 1; hen++)
			for (ne = NE_MISSING; ne <= NE_OLDER; ne++)
				for (ex = 0; ex <= 1; ex++)
					for (s = 0; s < sizeof st / sizeof st[0]; s++)
						for (z = 0; z < 2; z++, n++)
						{
							memset(&chk, 0, sizeof chk);
							chk.model = c;
							chk.hen = hen;
							chk.nonbc = model_family(c) == 3;	/* as check.c sets it */
							chk.ne = ne;
							t_exact = ex;
							snprintf(t_slot2, sizeof t_slot2, "%s", slots[z]);
							memset(&g, 0, sizeof g);
							g.kind = (u8)st[s].kind;
							g.where = (u8)st[s].where;
							t_asked_ne = t_asked_bc = 0;
							r = cp_scan(&g, 0);
#ifdef PRISM_NE_CARD32
							w = !nonbc || hen ? CARD32_NO_MODEL : ne == NE_OLDER ? CARD32_OLD_NETEMU : ne != NE_INSTALLED ? CARD32_NO_NETEMU
								: !ex ? CARD32_UNSURE : !st[s].ne ? CARD32_NO_START : CARD32_OK;
#else
							w = CARD32_NO_BUILD;
#endif
							if (r != 0 || cp_n != 4)
								bad("the list: 3 cards and the XMB's, no 4-part card", c, hen, ne, ex, st[s].what, slots[z], cp_n, 4);
							if (t_asked_ne != (nonbc ? 1 : 0) || t_asked_bc != (nonbc ? 0 : 1))
								bad("the XMB's slots asked once, the console's own way", c, hen, ne, ex, st[s].what, slots[z], t_asked_ne, nonbc);
							/* the 8 MB card: never judged by the 32 MB rule */
							if (cp_big[0] || cp_no[0] || cp[0].ok != 1 || strcmp(cp[0].file, "A8.VM2"))
								bad("the 8 MB card's row", c, hen, ne, ex, st[s].what, slots[z], cp_no[0], 0);
							/* the first 32 MB card: the rule's answer for this start; a refused row cannot be chosen */
							if (!cp_big[1] || cp_no[1] != w || cp[1].ok != (w == CARD32_OK))
								bad("the 32 MB card's row", c, hen, ne, ex, st[s].what, slots[z], cp_no[1], w);
							/* the second: the same, and never while the XMB holds the same file in slot 2 */
							if (w == CARD32_OK && z)
								w = CP_NO_SLOT2;
							if (!cp_big[2] || cp_no[2] != w || cp[2].ok != (w == CARD32_OK))
								bad("the 32 MB card the XMB has in slot 2", c, hen, ne, ex, st[s].what, slots[z], cp_no[2], w);
							if (cp_big[3] || cp_no[3] || cp_big[4] || cp_no[4] || cp[3].file[0])
								bad("the XMB's card and the Ask row", c, hen, ne, ex, st[s].what, slots[z], cp_no[3], 0);
						}
	}
	if (CP_NO_SLOT2 <= CARD32_UNSURE)
		bad("CP_NO_SLOT2 is one of the rule's states", 0, 0, 0, 0, "", "", CP_NO_SLOT2, 100);
	printf("%d cases, %d failure(s)\n", n, fails);
	return fails > 98 ? 98 : fails;
}
