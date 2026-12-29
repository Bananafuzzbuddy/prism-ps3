/* 0.99 (Bananafuzzbuddy 12-25, the NETWORK page): "PS2 online servers". A list of the servers in Prism's table (dnspre.h), each
 * asked once whether it answers, and under them the PS2 games on this console that have a server (known for the game,
 * or chosen by the player), each opening the game's own Server popup.
 * "Answers" means: the server's DNS replied to one question, the name a PS2 asks when it signs in (DF_ASK). It does
 * not say a game's rooms are open. Pure C, no console calls: host/dnsfind_test.c. The socket and the screen: dnsfind.c */
#ifndef PRISM_DNSFIND_CORE_H
#define PRISM_DNSFIND_CORE_H

#define DF_ASK		"gate1.us.dnas.playstation.org"
#define DF_WAIT_MS	1500	/* one server's answer is waited for this long, no longer */
#define DF_PKT		512

/* "67.222.156.250" into four bytes; 1 = an address, 0 = not one (nothing but four numbers 0..255 and three dots) */
int df_ip(const char *s, unsigned char out[4]);
/* one question (an A record for name, recursion asked for) with this id; the length, -1 = does not fit or a bad name */
int df_query(unsigned char *out, int size, unsigned id, const char *name);
/* b[0..n-1] is a reply to the question with this id: its answer code 0..15; -1 = it is not (short, another id, a
 * question itself, another kind of message) */
int df_reply(const unsigned char *b, int n, unsigned id);

enum { DF_ST_NONE, DF_ST_BUSY, DF_ST_UP, DF_ST_DOWN, DF_ST_NONET, DF_ST_BADIP };
/* the row's right-hand words for a state (ms: only with DF_ST_UP) */
void df_state_text(int st, int ms, char *out, int n);

/* One question to one server and the wait for its answer, over the caller's socket and clock (dnsfind.c on the
 * console, a script of events in host/dnsfind_test.c). send: 0 = the question went out. recv: the bytes of one packet
 * and who sent it, or <= 0 = nothing there now. now_ms: a clock that only goes forward. nap: a short rest when
 * nothing was there. The wait ends by the clock after DF_WAIT_MS whatever arrives; only a reply to THIS question
 * (its id) from THIS server's address counts. Returns DF_ST_UP (*code = its answer code), DF_ST_DOWN, or DF_ST_NONET
 * (the question could not be sent; nothing is waited for). *ms = the time from the question to the end */
typedef struct
{
	int (*send)(void *ctx, const unsigned char *q, int n);
	int (*recv)(void *ctx, unsigned char *b, int size, unsigned char from[4]);
	unsigned (*now_ms)(void *ctx);
	void (*nap)(void *ctx);
} df_ops;
int df_ask_core(const df_ops *o, void *ctx, const unsigned char ip[4], unsigned id, int *ms, int *code);

/* the list: every preset that has an address, one heading, then the games. ref: the preset's number, or the game's
 * place in the caller's list of games. has_dns[k] != 0: preset k has an address of its own ("From the router" has
 * none and is left out). The heading is there in every list, and cannot be chosen */
enum { DF_L_SERVER, DF_L_HEAD, DF_L_GAME };
typedef struct { unsigned char kind; short ref; } df_line;
#define DF_GAMES	64
int df_lines(df_line *out, int max, const unsigned char *has_dns, int npresets, int ngames);
/* Up (dir -1) / Down (dir 1) from sel: the next line that can be chosen, round the ends; sel itself when there is no other */
int df_step(const df_line *l, int n, int sel, int dir);
/* the line the list opens on: the first that can be chosen, 0 when none can */
int df_first(const df_line *l, int n);

#endif
