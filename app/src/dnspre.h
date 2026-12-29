/* 0.97 test 9: the per-game "Server" row (one-press DNS), lr/game_settings/SPEC_dns_preset_row.md.
 * One press ADDS a network setting named after the server to the game's card (copied from the card's FIRST
 * setting, so the player's LAN / Wi-Fi and address stay), and never changes, renames, moves or deletes any other
 * setting. Uses only netcnf.c (the save's files) and vmcw.c (read whole, write back in one change, keep() first).
 * Pure C, no console calls: host/dnspre_test.c. */
#ifndef PRISM_DNSPRE_H
#define PRISM_DNSPRE_H

#define DP_MAX		12
#define DP_NAME		24
#define DP_IP		16
#define DP_SERIALS	200

typedef struct
{
	char name[DP_NAME];	/* also the label of the setting Prism adds */
	char dns1[DP_IP], dns2[DP_IP];	/* "" "" = from the router */
	char serials[DP_SERIALS];	/* "SCUS-97275 SCUX-97275 ...": suggested for these games (never applied by itself) */
} dp_preset;

/* the built-in table (spec, 12-18), or a text file "name | dns1 | dns2 | serials" per line (# comments) that
 * replaces it when it reads whole. Returns how many; 0 = file not usable (the built-in table stays). */
int  dp_load(const char *file);
int  dp_count(void);
const dp_preset *dp_get(int k);
int  dp_find(const char *name);		/* its index, or -1 */
int  dp_suggest(const char *serial);	/* the preset suggested for this serial, or -1 */
int  dp_parse_line(const char *line, dp_preset *p);	/* 1 = a preset, 0 = blank / comment, -1 = bad */

/* 0.98 L3 (resume/PLAN_1.00_dns_auto_2026-12-20.md section 3; Bananafuzzbuddy 12-20: L3, then L1, then L2): one line per game, so
 * no preset's serial list grows past DP_SERIALS (the 0.97 format refused a 328-char line, and with it the file):
 *     @SERIAL | preset | patch | source       (patch "-" or a prism_ne.cht block name; source = where the fact is from)
 * A game line wins over the presets' own serial lists. Built in: lr/ps2_patches/W1_DNS_TABLE_RESEARCH_2026-12-21.md
 * (Area 51 left out until it has played online, Bananafuzzbuddy 12-20). */
#define DP_GAMES	128
#define DP_LINE		512	/* the longest line read (0.97: 300) */
typedef struct
{
	char serial[16];	/* letters and digits only: "SCUS97275" */
	char preset[DP_NAME];
	char patch[24];
} dp_game;
int  dp_game_count(void);
const dp_game *dp_game_get(int k);
int  dp_parse_game(const char *line, dp_game *g);	/* 1 = a game line, 0 = not one (no '@'), -1 = bad */

enum { DP_ADDED, DP_FIXED, DP_READY, DP_ROUTER_FIRST, DP_NONE, DP_FULL, DP_FAILED, DP_RESTORED };

/* dir/part gets the preset (steps 1-7 of the spec): DP_ADDED (a new setting), DP_FIXED (Prism's setting of that
 * name had an old IP: only its DNS changed), DP_READY (already there: nothing written), DP_ROUTER_FIRST ("From the
 * router" and the first setting already uses the router: nothing written), DP_NONE (no network settings on the card),
 * DP_FULL (6 settings), DP_FAILED (not written; why[]), DP_RESTORED (written, the read-back failed, the card was
 * put back from .last). first[] gets the first setting's label (for the messages). */
int  dp_apply(const char *dir, const char *part, int preset, unsigned long long now_s, char *first, int first_n,
	      char *why, int why_n);
/* the one line for the STARTING screen or the page, and the log */
void dp_say(char *out, int n, int r, const char *preset, const char *card, const char *first, const char *why);
#endif
