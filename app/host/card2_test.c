/* 0.99, the PS2's second card slot (src/card2.h): the rules (card2.h), slot 2's name in the start block
 * (src/ps2cap_core.c ps2cap_card2_put), and src/ps2cap.c's own ps2cap_card_apply, cut out of the source by
 * card2_test.sh and RUN here: what both slots hold after it for every pair of choices, and what its log line says.
 * Exit code = failures (98 at most). */
#include <stdio.h>
#include <stdarg.h>
#include <string.h>
#include <strings.h>
#include "ps2cap_core.h"
#include "card2.h"

static int fails, checks;

static void is(int got, int want, const char *what)
{
	checks++;
	if (got != want && fails++ < 40)
		printf("FAIL  %s: got %d, want %d\n", what, got, want);
}

static void same(const char *got, const char *want, const char *what)
{
	checks++;
	if (strcmp(got, want) && fails++ < 40)
		printf("FAIL  %s: got [%s], want [%s]\n", what, got, want);
}

/* ---- ps2cap.c's apply, as it stands in the source ---- */
static char t_have[8][0x80];	/* the card files "on the hard disk" */
static int t_n_have;
static char said[1200];

static int t_any_case;	/* 0: the console's disk, a name is found in its own spelling only */

static int vmc_has(const char *name)
{
	int i;

	for (i = 0; i < t_n_have; i++)
		if (t_any_case ? !strcasecmp(t_have[i], name) : !strcmp(t_have[i], name))
			return 1;
	return 0;
}

static void say(const char *fmt, ...)
{
	va_list ap;
	size_t l = strlen(said);

	va_start(ap, fmt);
	vsnprintf(said + l, sizeof said - l, fmt, ap);
	va_end(ap);
	l = strlen(said);
	snprintf(said + l, sizeof said - l, "\n");
}

#include "card2_apply_src.h"

static u8 blk[PS2CAP_BLK_SZ], ref[PS2CAP_BLK_SZ];

static void block(const char *x1, const char *x2)
{
	memset(blk, 0xA5, sizeof blk);
	memset(blk + 0x11E, 0, 0x100);
	strcpy((char *)blk + 0x11E, x1);
	strcpy((char *)blk + 0x19E, x2);
	memcpy(ref, blk, sizeof blk);
}

static void outside(const char *what)
{
	int i, bad = 0;

	for (i = 0; i < PS2CAP_BLK_SZ; i++)
		if ((i < 0x11E || i >= 0x21E) && blk[i] != ref[i])
			bad++;
	is(bad, 0, what);
}

/* one start: the XMB's two cards, Prism's choice for slot 1 ("" none) and for slot 2; what the block holds after */
static void start(const char *x1, const char *x2, const char *c1, int mode, const char *c2, const char *w1, const char *w2,
	int wr, const char *wsaid, const char *what)
{
	char n1[0x81], n2[0x81], m[1700];
	int r;

	block(x1, x2);
	said[0] = 0;
	ps2cap_card_set(c1);
	ps2cap_card2_set(mode, c2);
	r = ps2cap_card_apply(blk, "send", say);
	ps2cap_slot_names(blk, n1, n2);
	snprintf(m, sizeof m, "%s: slot 1", what);
	same(n1, w1, m);
	snprintf(m, sizeof m, "%s: slot 2", what);
	same(n2, w2, m);
	snprintf(m, sizeof m, "%s: what the apply returns (slot 1's answer)", what);
	is(r, wr, m);
	snprintf(m, sizeof m, "%s: the log says [%s], said [%s]", what, wsaid, said);
	is(wsaid[0] ? strstr(said, wsaid) != NULL : !strstr(said, "send: slot 2") && !strstr(said, "for slot 2"), 1, m);
	snprintf(m, sizeof m, "%s: one file is never in both slots", what);
	is(n1[0] && !strcasecmp(n1, n2), 0, m);
	snprintf(m, sizeof m, "%s: nothing outside the two names changed", what);
	outside(m);
}

int main(void)
{
	char n1[0x81], n2[0x81], longname[0x90];
	int i;

	/* 1. the rules */
	is(card2_mode(NULL), C2_XMB, "no setting: the XMB's card");
	is(card2_mode(""), C2_XMB, "an empty setting: the XMB's card");
	is(card2_mode("none"), C2_EMPTY, "none: no card");
	is(card2_mode("none.VM2"), C2_FILE, "a card that is called none is a card");
	is(card2_mode("None"), C2_FILE, "only the exact word means no card");
	is(card2_mode("A8.VM2"), C2_FILE, "a file");
	is(card2_why("A8.VM2", 0, "", 0), C2_GONE, "not on the hard disk");
	is(card2_why("A8.VM2", 0, "A8.VM2", 3), C2_GONE, "gone is said first");
	is(card2_why("A8.VM2", 1, "A8.VM2", 0), C2_SAME, "slot 1's own card");
	is(card2_why("a8.vm2", 1, "A8.VM2", 0), C2_SAME, "slot 1's own card, other case");
	is(card2_why("A8.VM2", 1, "A8.VM2", 3), C2_SAME, "the same card is said before the 32 MB rule");
	is(card2_why("A8.VM2", 1, "", 0), C2_OK, "slot 1 not known: nothing to compare");
	is(card2_why("A8.VM2", 1, NULL, 0), C2_OK, "slot 1 not known (NULL)");
	is(card2_why("A8.VM2", 1, "B8.VM2", 0), C2_OK, "another card");
	is(card2_why("A8.VM2", 1, "A8.VM2x", 0), C2_OK, "a longer name is another card");
	is(card2_why("C32.VM2", 1, "B8.VM2", 5), C2_BIG, "a 32 MB card this start cannot use");
	is(card2_fallback(C2_OK), C2_FILE, "usable: the file");
	is(card2_fallback(C2_SAME), C2_EMPTY, "slot 1's card: slot 2 empty");
	is(card2_fallback(C2_GONE), C2_XMB, "gone: as the XMB set it");
	is(card2_fallback(C2_BIG), C2_XMB, "32 MB card not usable: as the XMB set it");

	/* 2. the name in the block */
	block("Internal Memory Card ps2.VM2", "OPL.VM2");
	is(ps2cap_card2_put(blk, "Big (3 of 4).VM2"), 0, "put");
	ps2cap_slot_names(blk, n1, n2);
	same(n1, "Internal Memory Card ps2.VM2", "slot 1 kept");
	same(n2, "Big (3 of 4).VM2", "slot 2 written");
	for (i = 0x19E + 16; i < 0x21E; i++)
		if (blk[i])
			is(blk[i], 0, "slot 2 zero after the name");
	for (i = 0; i < PS2CAP_BLK_SZ; i++)
		if ((i < 0x19E || i >= 0x21E) && blk[i] != ref[i])
			is(i, -1, "nothing outside slot 2 changed");
	is(ps2cap_card2_put(blk, "internal memory card PS2.vm2"), 1, "slot 1's own card: refused");
	ps2cap_slot_names(blk, n1, n2);
	same(n2, "", "and slot 2 is empty then");
	same(n1, "Internal Memory Card ps2.VM2", "slot 1 kept again");
	block("A.VM2", "OPL.VM2");
	is(ps2cap_card2_put(blk, NULL), 0, "NULL: emptied");
	ps2cap_slot_names(blk, n1, n2);
	same(n2, "", "slot 2 empty after NULL");
	block("A.VM2", "OPL.VM2");
	is(ps2cap_card2_put(blk, ""), 0, "the empty name: emptied");
	ps2cap_slot_names(blk, n1, n2);
	same(n2, "", "slot 2 empty after the empty name");
	block("A.VM2", "OPL.VM2");
	is(ps2cap_card2_put(blk, "a/b.VM2"), -1, "slash refused");
	is(ps2cap_card2_put(blk, "."), -1, "dot refused");
	is(ps2cap_card2_put(blk, ".."), -1, "dot-dot refused");
	is(ps2cap_card2_put(blk, "bad\x01.VM2"), -1, "control character refused");
	is(ps2cap_card2_put(blk, "bad\x7f.VM2"), -1, "0x7F refused");
	memset(longname, 'a', 0x80);
	longname[0x80] = 0;
	is(ps2cap_card2_put(blk, longname), -1, "0x80 characters refused");
	is(memcmp(blk, ref, sizeof blk), 0, "a refused name changes nothing");
	longname[0x7F] = 0;
	is(ps2cap_card2_put(blk, longname), 0, "0x7F characters taken");
	is(blk[0x19E + 0x7F], 0, "still a NUL inside the field");
	is(blk[0x21E], 0xA5, "and nothing behind the field");
	block("", "OPL.VM2");
	is(ps2cap_card2_put(blk, "X.VM2"), 0, "slot 1 empty: any card goes into slot 2");
	ps2cap_slot_names(blk, n1, n2);
	same(n2, "X.VM2", "written beside an empty slot 1");

	/* 3. the apply: Prism's two choices over what the XMB set */
	t_n_have = 0;
	for (i = 0; i < 5; i++)
		snprintf(t_have[t_n_have++], 0x80, "%s", i == 0 ? "A8.VM2" : i == 1 ? "B8.VM2" : i == 2 ? "C32.VM2" : i == 3 ? "X1.VM2" : "X2.VM2");
	start("X1.VM2", "X2.VM2", "", C2_XMB, NULL, "X1.VM2", "X2.VM2", 0, "", "nothing chosen: as the XMB set both");
	start("X1.VM2", "X2.VM2", "A8.VM2", C2_XMB, NULL, "A8.VM2", "X2.VM2", 0, "", "slot 1 only, as before");
	start("X1.VM2", "A8.VM2", "A8.VM2", C2_XMB, NULL, "A8.VM2", "", 1, "", "slot 1 only, the XMB's slot 2 card: emptied, as before");
	start("X1.VM2", "X2.VM2", "A8.VM2", C2_FILE, "b8.vm2", "A8.VM2", "X2.VM2", 0, "b8.vm2, is not there: slot 2 left as the XMB set it",
		"a spelling the disk does not have is not there (cardpick.c hands over the file's own)");
	t_any_case = 1;	/* a disk that finds a name in any case: the same file is still never in both slots */
	start("X1.VM2", "A8.VM2", "a8.vm2", C2_XMB, NULL, "a8.vm2", "", 1, "", "any case: slot 1 only, the XMB's slot 2 card: emptied");
	start("X1.VM2", "X2.VM2", "A8.VM2", C2_FILE, "a8.VM2", "A8.VM2", "", 0, "slot 2: a8.VM2 is slot 1's card too: slot 2 left EMPTY",
		"any case: the same card for both: slot 1 wins");
	start("X1.VM2", "X2.VM2", "", C2_FILE, "x1.vm2", "X1.VM2", "", 0, "is slot 1's card too", "any case: slot 2 = the XMB's slot 1 card: slot 1 wins");
	t_any_case = 0;
	start("X1.VM2", "X2.VM2", "", C2_EMPTY, NULL, "X1.VM2", "", 0, "send: slot 2 = no card (set by Prism)", "no card in slot 2");
	start("X1.VM2", "X2.VM2", "A8.VM2", C2_EMPTY, NULL, "A8.VM2", "", 0, "slot 2 = no card", "slot 1 chosen, no card in slot 2");
	start("X1.VM2", "X2.VM2", "", C2_FILE, "B8.VM2", "X1.VM2", "B8.VM2", 0, "send: slot 2 = B8.VM2 (the card chosen in Prism)\n",
		"slot 2 only");
	start("X1.VM2", "", "", C2_FILE, "B8.VM2", "X1.VM2", "B8.VM2", 0, "slot 2 = B8.VM2", "slot 2 only, the XMB had none there");
	start("", "", "", C2_FILE, "B8.VM2", "", "B8.VM2", 0, "slot 2 = B8.VM2", "slot 2 only, the XMB had no card at all");
	start("X1.VM2", "X2.VM2", "A8.VM2", C2_FILE, "B8.VM2", "A8.VM2", "B8.VM2", 0, "slot 2 = B8.VM2", "both chosen");
	start("X1.VM2", "X2.VM2", "A8.VM2", C2_FILE, "C32.VM2", "A8.VM2", "C32.VM2", 0, "slot 2 = C32.VM2", "8 MB in slot 1, 32 MB in slot 2");
	start("X1.VM2", "X2.VM2", "A8.VM2", C2_FILE, "A8.VM2", "A8.VM2", "", 0, "slot 2: A8.VM2 is slot 1's card too: slot 2 left EMPTY",
		"the same card for both: slot 1 wins");
	start("X1.VM2", "X2.VM2", "", C2_FILE, "X1.VM2", "X1.VM2", "", 0, "is slot 1's card too", "slot 2 = the XMB's slot 1 card: slot 1 wins");
	start("X1.VM2", "B8.VM2", "B8.VM2", C2_FILE, "X1.VM2", "B8.VM2", "X1.VM2", 1, "slot 2 = X1.VM2", "the two swapped against the XMB");
	start("X1.VM2", "X2.VM2", "A8.VM2", C2_FILE, "Gone.VM2", "A8.VM2", "X2.VM2", 0, "Gone.VM2, is not there: slot 2 left as the XMB set it",
		"slot 2's card is gone");
	start("X1.VM2", "A8.VM2", "A8.VM2", C2_FILE, "Gone.VM2", "A8.VM2", "", 1, "is not there", "slot 2's card gone, the XMB's was slot 1's choice");
	start("X1.VM2", "X2.VM2", "Gone.VM2", C2_FILE, "B8.VM2", "X1.VM2", "B8.VM2", -1, "slot 2 = B8.VM2", "slot 1's card gone, slot 2 still set");
	start("X1.VM2", "X2.VM2", "Gone.VM2", C2_FILE, "X1.VM2", "X1.VM2", "", -1, "is slot 1's card too",
		"slot 1's card gone, slot 2's is the card that stays in slot 1");
	start("X1.VM2", "X2.VM2", "Gone.VM2", C2_EMPTY, NULL, "X1.VM2", "", -1, "slot 2 = no card", "slot 1's card gone, slot 2 emptied");
	start("X1.VM2", "X2.VM2", "A8.VM2", C2_FILE, "", "A8.VM2", "X2.VM2", 0, "", "a file choice without a name is no choice");
	start("X1.VM2", "X2.VM2", "A8.VM2", C2_FILE, NULL, "A8.VM2", "X2.VM2", 0, "", "a file choice with NULL is no choice");
	/* a choice is for one start: the next start's own set decides alone */
	ps2cap_card2_set(C2_FILE, "B8.VM2");
	ps2cap_card2_set(C2_XMB, NULL);
	block("X1.VM2", "X2.VM2");
	said[0] = 0;
	ps2cap_card_set("");
	ps2cap_card_apply(blk, "send", say);
	is(memcmp(blk, ref, sizeof blk), 0, "set back to the XMB's: the block is not touched");
	same(said, "", "and nothing is logged");
	ps2cap_card2_set(C2_FILE, "B8.VM2");
	ps2cap_card2_set(C2_EMPTY, "B8.VM2");
	block("X1.VM2", "X2.VM2");
	ps2cap_card_apply(blk, "send", say);
	ps2cap_slot_names(blk, n1, n2);
	same(n2, "", "no card after a file: the old name is not used");

	printf("card2_test: %d checks, %d failed\n", checks, fails);
	return fails > 98 ? 98 : fails;
}
