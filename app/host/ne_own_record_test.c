/* 0.94: the own-patch record's target line (src/ne_own.c), on the PC. Built and run by host/ne_own_record.sh. */
#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include "ne_own.h"

static int checks, fails;

static void ok(const char *what, int good)
{
	checks++;
	if (!good)
		fails++;
	printf("%s %s\n", good ? "PASS" : "FAIL", what);
}

static uint8_t patch[56 + 6 + 4];

int main(int argc, char **argv)
{
	const char *S = "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa";
	const char *C = "bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb";
	const char *T = "a34bdfb700112233445566778899aabbccddeeff";
	char rec[256], st[65], cu[65], tg[41], hx[41];
	int i;

	ok("format with a target", !ne_own_record_format(rec, sizeof rec, S, C, T));
	ok("the old parse still reads it", !ne_own_record_parse(rec, strlen(rec), st, cu) && !strcmp(st, S) && !strcmp(cu, C));
	ok("the target reads back", !ne_own_record_target(rec, strlen(rec), tg) && !strcmp(tg, T));
	ok("format without a target = the 0.91 record", !ne_own_record_format(rec, sizeof rec, S, C, NULL)
	   && !strstr(rec, "target") && strlen(rec) == 6 + 64 + 1 + 8 + 64 + 1);
	ok("a 0.91 record has no target (-1)", ne_own_record_target(rec, strlen(rec), tg) == -1 && tg[0] == 0);
	snprintf(rec, sizeof rec, "stock=%s\ncurrent=%s\ntarget=%.39s\n", S, C, T);
	ok("a 39-hex target is refused", ne_own_record_target(rec, strlen(rec), tg) == -1);
	snprintf(rec, sizeof rec, "stock=%s\ncurrent=%s\ntarget=%sX\n", S, C, T);
	ok("a 41-char target is refused", ne_own_record_target(rec, strlen(rec), tg) == -1);
	snprintf(rec, sizeof rec, "stock=%s\ncurrent=%s\ntarget=%s", S, C, T);
	ok("a target at the end without a newline reads", !ne_own_record_target(rec, strlen(rec), tg) && !strcmp(tg, T));
	snprintf(rec, sizeof rec, "stock=%s\ncurrent=%s\nxtarget=%s\n", S, C, T);
	ok("only a line that starts with target= counts", ne_own_record_target(rec, strlen(rec), tg) == -1);
	ok("a 160-byte buffer is too small for the new record (rec[] is 256)", ne_own_record_format(rec, 160, S, C, T) == -1);

	/* a minimal valid .nepatch: magic, base sha1, target sha1, elf size, 1 record of 4 bytes */
	memcpy(patch, NE_OWN_PATCH_MAGIC, 8);
	for (i = 0; i < 20; i++)
		patch[28 + i] = (uint8_t)(0xa0 + i);
	patch[51] = 0x10;		/* elf size 16 */
	patch[55] = 1;			/* 1 record */
	patch[61] = 4;			/* off 0, len 4 */
	ok("patch target as hex", !ne_own_patch_target_hex(patch, sizeof patch, hx) && !strcmp(hx, "a0a1a2a3a4a5a6a7a8a9aaabacadaeafb0b1b2b3"));
	ok("a short patch is refused", ne_own_patch_target_hex(patch, sizeof patch - 1, hx) == -1 && hx[0] == 0);

	/* the real ne56rel.nepatch, if given: its target must be the ELF netemu reported (49a06da8) */
	if (argc > 1)
	{
		static uint8_t big[1 << 20];
		FILE *f = fopen(argv[1], "rb");
		size_t n = f ? fread(big, 1, sizeof big, f) : 0;

		if (f)
			fclose(f);
		ok("ne56rel.nepatch: a good patch", n > 0 && !ne_own_patch_target_hex(big, n, hx));
		printf("     target ELF sha1 %s\n", hx);
		ok("ne56rel.nepatch: target 49a06da8", !strncmp(hx, "49a06da8", 8));
	}
	printf("ne_own_record: %d checks, %d failed\n", checks, fails);
	return fails ? 1 : 0;
}
