/* 0.97 test: the 32 MB card (src/vmcbank.c), the card list (src/vmc.c vmc_list_dir / vmc_focus), a new 32 MB card and
 * deleting a card (src/vmcnew.c), and slot 1's card name in the start block (src/ps2cap_core.c ps2cap_card_put).
 *   vmcbank_test <empty work folder>      exit code = failures */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include "vmc.h"
#include "vmcbank.h"
#include "ps2cap_core.h"
#include "marquee.h"

static int fails, checks;

static void is(int got, int want, const char *what)
{
	checks++;
	if (got != want)
	{
		printf("FAIL  %s: got %d, want %d\n", what, got, want);
		fails++;
	}
}

static void same(const char *got, const char *want, const char *what)
{
	checks++;
	if (strcmp(got, want))
	{
		printf("FAIL  %s: got [%s], want [%s]\n", what, got, want);
		fails++;
	}
}

static long fsize(const char *p)
{
	struct stat st;

	return stat(p, &st) == 0 ? (long)st.st_size : -1;
}

static void touch(const char *dir, const char *f, long n)
{
	char p[400];
	FILE *o;

	snprintf(p, sizeof p, "%s/%s", dir, f);
	o = fopen(p, "wb");
	if (o)
	{
		if (n > 0)
		{
			fseek(o, n - 1, SEEK_SET);
			fputc(0, o);
		}
		fclose(o);
	}
}

int main(int argc, char **argv)
{
	char base[64], why[160], p[400], kept[400], d1[300], d2[300], bak[300];
	int i;

	if (argc < 2)
		return 99;
	snprintf(d1, sizeof d1, "%s/list", argv[1]);
	snprintf(d2, sizeof d2, "%s/vmc", argv[1]);
	snprintf(bak, sizeof bak, "%s/bak", argv[1]);
	mkdir(d1, 0777);
	mkdir(d2, 0777);

	/* names */
	is(vmc_bank_part("My Card (1 of 4)", base, sizeof base), 1, "part 1");
	same(base, "My Card", "part 1 base");
	is(vmc_bank_part("My Card (4 of 4)", base, sizeof base), 4, "part 4");
	is(vmc_bank_part("My Card (5 of 4)", NULL, 0), 0, "part 5 is no part");
	is(vmc_bank_part("My Card (0 of 4)", NULL, 0), 0, "part 0 is no part");
	is(vmc_bank_part("My Card (1 of 3)", NULL, 0), 0, "of 3 is no part");
	is(vmc_bank_part("My Card (1 of 4) x", NULL, 0), 0, "text after is no part");
	is(vmc_bank_part("My Card(1 of 4)", NULL, 0), 0, "no space before is no part");
	is(vmc_bank_part(" (1 of 4)", NULL, 0), 0, "no base");
	is(vmc_bank_part("(1 of 4)", NULL, 0), 0, "too short");
	vmc_bank_name("Big", 3, p, sizeof p);
	same(p, "Big (3 of 4)", "part name");
	is(vmc_bank_base_ok("Prism 32MB Card 1", why, sizeof why), 0, "default name ok");
	is(vmc_bank_base_ok("ABCDEFGHIJKLMNOPQRS", why, sizeof why), 0, "19 characters ok");
	is(vmc_bank_base_ok("ABCDEFGHIJKLMNOPQRST", why, sizeof why) != 0, 1, "20 characters refused");
	is(vmc_bank_base_ok("x (1 of 4)", why, sizeof why) != 0, 1, "a part's name as base refused");
	is(vmc_bank_base_ok("bad/name", why, sizeof why) != 0, 1, "slash refused");
	is(vmc_bank_base_ok("", why, sizeof why) != 0, 1, "empty refused");

	/* serials */
	is(vmc_bank_save_is_game("BASLUS-20946GTA50000", "SLUS_209.46"), 1, "GTA SA save = SLUS_209.46");
	is(vmc_bank_save_is_game("BASLUS-20946GTA50000", "SLUS-20946"), 1, "dash form");
	is(vmc_bank_save_is_game("BESLES-52541XYZ", "SLES_525.41"), 1, "PAL");
	is(vmc_bank_save_is_game("BASLUS-20946GTA50000", "SLUS_209.47"), 0, "other game");
	is(vmc_bank_save_is_game("BWNETCNF", "SLUS_209.46"), 0, "network settings");
	is(vmc_bank_save_is_game("XASLUS-20946GTA50000", "SLUS_209.46"), 0, "a folder not starting with B");
	is(vmc_bank_save_is_game("BADATA-SYSTEM", "SLUS_209.46"), 0, "system data");
	is(vmc_bank_save_is_game("OPL", "SLUS_209.46"), 0, "homebrew");
	is(vmc_bank_save_is_game("BASLUS-20946", ""), 0, "no id");
	is(vmc_bank_save_is_game("BASLUS-20946", NULL), 0, "null id");

	/* suggest: the newest save of the game */
	{
		vmc_bank_info b[5];

		memset(b, 0, sizeof b);
		is(vmc_bank_suggest(b, 5), -1, "no save: none");
		b[1].has_game = 1;
		strcpy(b[1].newest, "2026-11-01");
		b[3].has_game = 1;
		strcpy(b[3].newest, "2026-12-01");
		is(vmc_bank_suggest(b, 5), 3, "newest wins");
	}

	/* grouping: complete groups only, PS1 never, any case */
	touch(d1, "My Card (1 of 4).VM2", 1);
	touch(d1, "my card (2 of 4).VM2", 1);
	touch(d1, "My Card (3 of 4).VM2", 1);
	touch(d1, "My Card (4 of 4).VM2", 1);
	touch(d1, "Half (1 of 4).VM2", 1);
	touch(d1, "Half (2 of 4).VM2", 1);
	touch(d1, "Ps1 (1 of 4).VM1", 1);
	touch(d1, "Ps1 (2 of 4).VM2", 1);
	touch(d1, "Ps1 (3 of 4).VM2", 1);
	touch(d1, "Ps1 (4 of 4).VM2", 1);
	for (i = 0; i < 12; i++)
	{
		char f[40];

		snprintf(f, sizeof f, "Card %02d.VM2", i);
		touch(d1, f, 1);
	}
	touch(d1, "notes.txt", 1);
	is(vmc_list_dir(d1), 22, "every card listed (no limit of 8)");
	{
		int full = 0, heads = 0, ps1 = 0, j;

		for (i = 0; i < n_cards; i++)
		{
			if (cards[i].bank)
			{
				full++;
				is(vmc_bank_part(cards[cards[i].head].name, NULL, 0), 1, "head is part 1");
				is(cards[i].bank, vmc_bank_part(cards[i].name, NULL, 0), "bank = the name's part");
			}
			if (cards[i].bank == 1)
				heads++;
			if (cards[i].ps1)
				ps1++;
			is(cards[i].loaded, 0, "listed, not read");
			for (j = 0; j < i; j++)
				if (strcasecmp(cards[j].name, cards[i].name) > 0)
					is(0, 1, "sorted A-Z");
		}
		is(full, 4, "one complete 32 MB card");
		is(heads, 1, "one tab head");
		is(ps1, 1, "the .VM1 is a PS1 card");
	}

	/* a new 32 MB card: four 8 MB cards, nothing over 8 MB, nothing overwritten */
	is(vmc_new_bank(d2, "Big", 1797000000ULL, why, sizeof why), 0, "new 32 MB card");
	for (i = 1; i <= 4; i++)
	{
		snprintf(p, sizeof p, "%s/Big (%d of 4).VM2", d2, i);
		is(fsize(p) == VMC_PS2_BYTES, 1, "a part is an ordinary 8 MB card");
	}
	snprintf(p, sizeof p, "%s/Big (1 of 4).VM2", d2);
	{
		card_t c;

		is(vmc_load(&c, p), 0, "a part reads as a formatted card");
		is(c.n, 0, "empty");
		vmc_free(&c);
	}
	is(vmc_list_dir(d2), 4, "four files");
	is(cards[0].bank == 1 && cards[3].bank == 4, 1, "grouped");
	is(vmc_focus(1, -1), 0, "part 2 read whole");
	is(cards[1].loaded && cards[1].ok && cards[1].raw != NULL, 1, "part 2 in memory");
	is(vmc_focus(2, 0), 0, "parts 3 and 1 read");
	is(cards[1].loaded && cards[1].raw != NULL, 1, "0.97 test 2: part 2 stays read (kept, not given back)");
	is(cards[0].loaded && cards[2].loaded, 1, "both asked for are read");
	is(vmc_n_loaded(), 3, "three read");
	is(vmc_prefetch(1, 2), 0, "read ahead of a card in memory: nothing to do");
	is(vmc_prefetch(3, 2), 1, "read ahead of part 4");
	is(cards[3].loaded && cards[3].ok && cards[3].bank == 4 && cards[3].head == 0, 1, "part 4 read ahead keeps bank and head");
	is(vmc_prefetch(-1, 2) + vmc_prefetch(4, 2), 0, "read ahead out of the list: nothing");
	/* a part's name taken: nothing made, nothing changed */
	touch(d2, "Taken (3 of 4).VM2", 5);
	is(vmc_new_bank(d2, "Taken", 1797000000ULL, why, sizeof why) != 0, 1, "a taken part name refuses the card");
	snprintf(p, sizeof p, "%s/Taken (1 of 4).VM2", d2);
	is(fsize(p), -1, "no part 1 left behind");
	snprintf(p, sizeof p, "%s/Taken (3 of 4).VM2", d2);
	is((int)fsize(p), 5, "the taken file untouched");
	is(vmc_new_bank(d2, "big", 1797000000ULL, why, sizeof why) != 0, 1, "same name in another case refused");
	/* a part that cannot be written: the parts this call made are taken away again, nothing else */
	snprintf(p, sizeof p, "%s/Roll (3 of 4).VM2.new", d2);
	mkdir(p, 0777);
	is(vmc_new_bank(d2, "Roll", 1797000000ULL, why, sizeof why) != 0, 1, "part 3 cannot be written: refused");
	snprintf(p, sizeof p, "%s/Roll (1 of 4).VM2", d2);
	is(fsize(p), -1, "part 1 taken away again");
	snprintf(p, sizeof p, "%s/Roll (2 of 4).VM2", d2);
	is(fsize(p), -1, "part 2 taken away again");
	snprintf(p, sizeof p, "%s/Roll (3 of 4).VM2.new", d2);
	rmdir(p);
	is(vmc_new_bank(d2, "ABCDEFGHIJKLMNOPQRST", 1797000000ULL, why, sizeof why) != 0, 1, "long name refused");

	/* delete a card: moved, kept, never erased */
	snprintf(p, sizeof p, "%s/Big (2 of 4).VM2", d2);
	is(vmc_delete_card(d2, "Big (2 of 4).VM2", bak, kept, sizeof kept, why, sizeof why), 0, "delete");
	is(fsize(p), -1, "gone from the card folder");
	is(fsize(kept) == VMC_PS2_BYTES, 1, "kept whole in the backup folder");
	snprintf(p, sizeof p, "%s/Big (2 of 4).VM2.deleted", bak);
	same(kept, p, "kept as .deleted");
	vmc_new(d2, "Big (2 of 4)", 0, 1797000000ULL, why, sizeof why);
	is(vmc_delete_card(d2, "Big (2 of 4).VM2", bak, kept, sizeof kept, why, sizeof why), 0, "delete again");
	snprintf(p, sizeof p, "%s/Big (2 of 4).VM2.deleted2", bak);
	same(kept, p, "the first copy is not overwritten");
	is(vmc_delete_card(d2, "Big (2 of 4).VM2", bak, kept, sizeof kept, why, sizeof why) != 0, 1, "a card not there");
	is(vmc_delete_card(d2, "../x.VM2", bak, kept, sizeof kept, why, sizeof why) != 0, 1, "a path refused");
	is(vmc_delete_card(d2, "notes.txt", bak, kept, sizeof kept, why, sizeof why) != 0, 1, "not a card refused");
	is(vmc_list_dir(d2), 4, "three parts and Taken");
	for (i = 0; i < n_cards; i++)
		is(cards[i].bank, 0, "a 32 MB card with a part missing is shown as ordinary cards");

	/* slot 1's card in the start block */
	{
		unsigned char blk[PS2CAP_BLK_SZ], ref[PS2CAP_BLK_SZ];
		char n1[0x81], n2[0x81];
		char longname[0x90];

		memset(blk, 0xA5, sizeof blk);
		memset(blk + 0x11E, 0, 0x100);
		strcpy((char *)blk + 0x11E, "Internal Memory Card ps2.VM2");
		strcpy((char *)blk + 0x19E, "OPL.VM2");
		memcpy(ref, blk, sizeof blk);
		is(ps2cap_card_put(blk, "Big (3 of 4).VM2"), 0, "put");
		ps2cap_slot_names(blk, n1, n2);
		same(n1, "Big (3 of 4).VM2", "slot 1");
		same(n2, "OPL.VM2", "slot 2 kept");
		for (i = 0x11E + 16; i < 0x19E; i++)
			if (blk[i])
				is(blk[i], 0, "slot 1 zero after the name");
		for (i = 0; i < PS2CAP_BLK_SZ; i++)
			if ((i < 0x11E || i >= 0x19E) && blk[i] != ref[i])
				is(i, -1, "nothing outside slot 1 changed");
		is(ps2cap_card_put(blk, "opl.vm2"), 1, "slot 2's own card: slot 2 emptied");
		ps2cap_slot_names(blk, n1, n2);
		same(n2, "", "slot 2 empty");
		memcpy(blk, ref, sizeof blk);
		is(ps2cap_card_put(blk, ""), -1, "empty refused");
		is(ps2cap_card_put(blk, "a/b.VM2"), -1, "slash refused");
		is(ps2cap_card_put(blk, ".."), -1, "dot-dot refused");
		is(ps2cap_card_put(blk, "bad\x01.VM2"), -1, "control character refused");
		memset(longname, 'a', 0x80);
		longname[0x80] = 0;
		is(ps2cap_card_put(blk, longname), -1, "0x80 characters refused");
		longname[0x7F] = 0;
		is(ps2cap_card_put(blk, longname), 0, "0x7F characters taken");
		is(blk[0x11E + 0x7F], 0, "still a NUL inside the field");
		memcpy(blk, ref, sizeof blk);
		ps2cap_card_put(blk, "-");
		is(memcmp(blk + 0x19E, ref + 0x19E, 0x80), 0, "slot 2 kept for another card");
	}
	/* 0.97 test 2: the cards read are kept up to VMC_KEEP; the one used longest ago goes first; a pinned one never */
	{
		char d3[300];
		int k, n;

		snprintf(d3, sizeof d3, "%s/keep", argv[1]);
		mkdir(d3, 0777);
		is(vmc_new_bank(d3, "Ka", 1797000000ULL, why, sizeof why) + vmc_new_bank(d3, "Kb", 1797000000ULL, why, sizeof why), 0, "two 32 MB cards");
		n = vmc_list_dir(d3);
		is(n, 8, "eight files");
		is(n > VMC_KEEP, 1, "more cards than are kept");
		for (k = 0; k < n; k++)
		{
			is(vmc_focus(k, -1), 0, "read in turn");
			is(vmc_n_loaded(), k + 1 < VMC_KEEP ? k + 1 : VMC_KEEP, "never more than VMC_KEEP read");
			is(cards[k].loaded, 1, "the one asked for is read");
		}
		for (k = 0; k < n; k++)
			is(cards[k].loaded, k >= n - VMC_KEEP, "the newest VMC_KEEP stay, the oldest went");
		for (k = 0; k < n; k++)
			if (!cards[k].loaded)
			{
				is(cards[k].raw == NULL && cards[k].bank == k % 4 + 1 && cards[k].head == k / 4 * 4, 1, "given back: bank and head kept");
				is(strncmp(cards[k].name, k < 4 ? "Ka (" : "Kb (", 4), 0, "given back: name kept");
			}
		is(vmc_focus(n - VMC_KEEP, -1), 0, "the oldest kept used again");
		is(vmc_focus(0, -1), 0, "a given back one read again");
		is(cards[0].loaded && cards[n - VMC_KEEP].loaded, 1, "used again stays; read again is in");
		is(cards[n - VMC_KEEP + 1].loaded, 0, "now the oldest went");
		is(vmc_n_loaded(), VMC_KEEP, "still VMC_KEEP");
		for (k = 1; k < n; k++)
		{
			vmc_prefetch(k, 0);
			is(cards[0].loaded, 1, "the card on screen is never given back for a read ahead");
			is(vmc_n_loaded() <= VMC_KEEP, 1, "read ahead keeps the limit");
		}
		/* the pin when it is the oldest: 0 .. KEEP-1 read in turn (0 the oldest), then KEEP read ahead with 0 on screen */
		vmc_list_dir(d3);
		for (k = 0; k < VMC_KEEP; k++)
			vmc_focus(k, -1);
		is(vmc_prefetch(VMC_KEEP, 0), 1, "read ahead with a full cache");
		is(cards[0].loaded, 1, "the oldest, on screen, stays");
		is(cards[1].loaded, 0, "the next oldest went instead");
		vmc_list_dir(d3);
		for (k = 0; k < VMC_KEEP; k++)
			vmc_focus(k, -1);
		is(vmc_focus(VMC_KEEP, 0), 0, "a copy target with a full cache");
		is(vmc_n_loaded(), VMC_KEEP, "copy: still VMC_KEEP");
		is(cards[1].loaded, 0, "copy: the card that went is the oldest not asked for");
		for (k = 0; k < n; k++)
			vmc_focus(k, n - 1);
		is(cards[n - 1].loaded && cards[n - 2].loaded, 1, "copy source and target both in");
	}
	/* 0.97 test 2: the marquee's timing (src/marquee.h) */
	is(marquee_off(0, 500), 0, "fits: no scroll");
	is(marquee_off(-5, 500), 0, "narrower: no scroll");
	is(marquee_off(40, 0), 0, "still at first");
	is(marquee_off(40, MARQUEE_HOLD - 1), 0, "still to the end of the hold");
	is(marquee_off(40, MARQUEE_HOLD + 20), 10, "half a pixel a frame");
	is(marquee_off(40, MARQUEE_HOLD + 80), 40, "at its end");
	is(marquee_off(40, MARQUEE_HOLD + 80 + MARQUEE_HOLD - 1), 40, "still at its end");
	is(marquee_off(40, MARQUEE_HOLD + 80 + MARQUEE_HOLD), 0, "back to the start");
	{
		int t, last = 0, back = 0;

		for (t = 0; t < 3 * (2 * MARQUEE_HOLD + 2 * 300); t++)
		{
			int o = marquee_off(300, (unsigned)t);

			if (o < 0 || o > 300)
				back = 99;
			if (o < last)
				back++;
			last = o;
		}
		is(back, 2, "only jumps back once a turn, never past its end");
	}
	is((int)marquee_t(0, 5, 1000), 0, "a new key starts at 0");
	is((int)marquee_t(0, 5, 1030), 30, "the same key counts on");
	is((int)marquee_t(0, 6, 1040), 0, "another key starts again");
	is((int)marquee_t(1, 6, 1100), 0, "slots are their own");
	is((int)marquee_t(0, 6, 1050), 10, "slot 0 untouched by slot 1");
	is((int)marquee_t(0, 0, 1060), 0, "key 0 is a key like any other");
	is((int)marquee_t(MARQUEE_SLOTS, 1, 5), 0, "a slot past the end: 0");
	printf("vmcbank test: %d checks, %d failed\n", checks, fails);
	return fails;
}
