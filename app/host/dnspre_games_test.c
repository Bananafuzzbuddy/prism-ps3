/* 0.98 L3: the per-game lines of the DNS table (src/dnspre.c dp_parse_game / dp_load / dp_suggest). bash host/dnspre_games_test.sh */
#include <stdio.h>
#include <string.h>
#include "dnspre.h"

static int fails, checks;
#define CHECK(c, what) do { checks++; if (!(c)) { fails++; printf("FAIL %s (line %d)\n", what, __LINE__); } } while (0)

static const char *name_of(int k)
{
	const dp_preset *p = dp_get(k);
	return p ? p->name : "(none)";
}

static void put(const char *path, const char *text)
{
	FILE *f = fopen(path, "w");
	fputs(text, f);
	fclose(f);
}

int main(int argc, char **argv)
{
	char path[512], big[1200];
	dp_game g;
	int i, n;

	snprintf(path, sizeof path, "%s/dns_servers.txt", argc > 1 ? argv[1] : ".");
	/* built in */
	CHECK(dp_game_count() > 30, "built-in game lines");
	CHECK(!strcmp(name_of(dp_suggest("SCUS_972.75")), "PSRewired"), "SOCOM II -> PSRewired");
	CHECK(!strcmp(name_of(dp_suggest("SLUS-21426")), "NetworkMemories"), "CoD3 -> NetworkMemories");
	CHECK(!strcmp(name_of(dp_suggest("SLUS_212.43")), "SaveMGO"), "MGS3 d2 -> SaveMGO");
	CHECK(!strcmp(name_of(dp_suggest("SLUS_208.11")), "PS2Online"), "NFSU -> PS2Online");
	CHECK(dp_suggest("SLUS-20595") < 0, "Area 51 is NOT in the table (Bananafuzzbuddy 12-20)");
	CHECK(dp_suggest("SLES-52570") < 0, "Area 51 PAL not in the table");
	CHECK(dp_suggest("SLUS-99999") < 0, "unknown game: no suggestion");
	CHECK(dp_suggest("") < 0 && dp_suggest(NULL) < 0, "empty serial");
	for (i = 0, n = 0; i < dp_game_count(); i++)
		if (dp_find(dp_game_get(i)->preset) < 0)
			n++;
	CHECK(n == 0, "every built-in game line names a built-in preset");
	for (i = 0, n = 0; i < dp_game_count(); i++)
	{
		int j;
		for (j = 0; j < i; j++)
			if (!strcmp(dp_game_get(i)->serial, dp_game_get(j)->serial))
				n++;
	}
	CHECK(n == 0, "no built-in game twice");
	/* parse */
	CHECK(dp_parse_game("@SCUS-97275 | PSRewired | - | psrewired.com", &g) == 1 && !strcmp(g.serial, "SCUS97275") && !strcmp(g.preset, "PSRewired"), "parse a game line");
	CHECK(dp_parse_game("@SLUS_212.43|SaveMGO|SLUS_212.43", &g) == 1 && !strcmp(g.patch, "SLUS_212.43"), "patch field");
	CHECK(dp_parse_game("@SLUS-21426 | NetworkMemories", &g) == 1 && !strcmp(g.patch, "-"), "two fields");
	CHECK(dp_parse_game("@SL | X", &g) == -1, "serial too short");
	CHECK(dp_parse_game("@SLUS-21426 | ", &g) == -1, "no preset");
	CHECK(dp_parse_game("@SLUS-21426", &g) == -1, "one field");
	CHECK(dp_parse_game("PSRewired | 1.2.3.4 | | X", &g) == 0, "a preset line is not a game line");
	CHECK(dp_parse_line("@SLUS-21426 | NetworkMemories", (dp_preset *)big) == 0, "the preset parser skips game lines");
	/* a file with game lines (each one short: the 0.97 limit problem is gone) */
	put(path, "# test\nFrom the router |  |  | \nPSRewired | 67.222.156.250 |  | \nMine | 10.0.0.53 |  | \n"
		"@SCUS-97275 | Mine | - | test\n@SLUS-21426 | PSRewired\n");
	CHECK(dp_load(path) == 3, "file with game lines loads");
	CHECK(!strcmp(name_of(dp_suggest("SCUS-97275")), "Mine"), "file game line wins");
	CHECK(!strcmp(name_of(dp_suggest("SLUS-21426")), "PSRewired"), "file maps CoD3");
	CHECK(dp_suggest("SLUS_212.43") < 0, "file's game lines replace the built-in ones");
	CHECK(dp_game_count() == 2, "two game lines");
	/* bad files leave the table as it was */
	put(path, "PSRewired | 67.222.156.250 |  | \n@SCUS-97275 | Nobody\n");
	CHECK(dp_load(path) == 0 && !strcmp(name_of(dp_suggest("SCUS-97275")), "Mine"), "game line naming an unknown preset: file left out");
	put(path, "PSRewired | 67.222.156.250 |  | \n@SCUS-97275 | PSRewired\n@SCUS_972.75 | PSRewired\n");
	CHECK(dp_load(path) == 0, "the same game twice: file left out");
	/* a long preset line (0.97 refused 300+ B) now within DP_LINE, serials still capped */
	snprintf(big, sizeof big, "Long | 1.2.3.4 |  | %0*d\n", 190, 0);
	put(path, big);
	CHECK(dp_load(path) == 1, "a 210-char preset line loads");
	{
		char l2[700];
		memset(l2, 'A', 600); l2[600] = 0;
		snprintf(big, sizeof big, "@SCUS-97275 | %s\n", l2);
		put(path, big);
		CHECK(dp_load(path) == 0, "a game line over DP_LINE: file left out");
	}
	/* a file with only presets keeps the built-in game lines */
	put(path, "PSRewired | 67.222.156.250 |  | \nSaveMGO | 107.161.80.126 |  | \n");
	CHECK(dp_load(path) == 2 && dp_game_count() == 2, "(the game lines from the last good file stay)");
	printf("dnspre_games: %d checks, %d failed\n", checks, fails);
	return fails;
}
