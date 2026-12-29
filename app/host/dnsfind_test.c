/* PC test of src/dnsfind_core.c (the NETWORK page's "PS2 online servers" list): bash host/dnsfind_test.sh */
#include <stdio.h>
#include <string.h>
#include "dnsfind_core.h"

static int checks, failed;
#define CHECK(what, ok) do { checks++; if (!(ok)) { failed++; printf("FAIL %s (line %d)\n", what, __LINE__); } } while (0)

static int ip_is(const char *s, int a, int b, int c, int d)
{
	unsigned char o[4] = { 9, 9, 9, 9 };

	return df_ip(s, o) == 1 && o[0] == a && o[1] == b && o[2] == c && o[3] == d;
}

static int ip_bad(const char *s)
{
	unsigned char o[4];

	return df_ip(s, o) == 0;
}

/* ---- df_ask_core over a script: packets that arrive at set times, a clock that the test moves ---- */
typedef struct { unsigned at; unsigned char from[4]; int kind; } ev_t;	/* kind: 0 good reply, 1 another id, 2 the question back, 3 code 3, 4 short */
typedef struct
{
	const ev_t *ev;
	int nev, next;
	unsigned now, nap_ms, recv_ms;
	int sends, recvs, naps, send_bad, flood;
	unsigned char q[DF_PKT];
	int qn;
} sim_t;

static int sim_send(void *ctx, const unsigned char *q, int n)
{
	sim_t *s = (sim_t *)ctx;

	s->sends++;
	if (s->send_bad)
		return -1;
	memcpy(s->q, q, (size_t)n);
	s->qn = n;
	return 0;
}

static int sim_recv(void *ctx, unsigned char *b, int size, unsigned char from[4])
{
	sim_t *s = (sim_t *)ctx;
	const ev_t *e;

	s->recvs++;
	s->now += s->recv_ms;
	if (s->flood)
	{
		/* a stranger's packet every time, at once: the wait must still end by the clock */
		memset(from, 9, 4);
		memcpy(b, s->q, (size_t)s->qn);
		b[2] |= 0x80;
		return s->qn;
	}
	if (s->next >= s->nev || s->ev[s->next].at > s->now)
		return 0;
	e = &s->ev[s->next++];
	memcpy(from, e->from, 4);
	memcpy(b, s->q, (size_t)s->qn);
	if (e->kind != 2)
		b[2] |= 0x80;
	if (e->kind == 1)
		b[1] ^= 0x01;
	if (e->kind == 3)
		b[3] = 0x83;
	(void)size;
	return e->kind == 4 ? 5 : s->qn;
}

static unsigned sim_now(void *ctx)
{
	return ((sim_t *)ctx)->now;
}

static void sim_nap(void *ctx)
{
	sim_t *s = (sim_t *)ctx;

	s->naps++;
	s->now += s->nap_ms;
}

static const df_ops sim_ops = { sim_send, sim_recv, sim_now, sim_nap };
static const unsigned char SRV[4] = { 67, 222, 156, 250 };
#define SRVF	{ 67, 222, 156, 250 }
#define OTHER	{ 67, 222, 156, 251 }

static int ask(sim_t *s, const ev_t *ev, int nev, int *ms, int *code)
{
	memset(s, 0, sizeof *s);
	s->ev = ev;
	s->nev = nev;
	s->now = 4000000000u;	/* near the clock's wrap: the wait is counted by difference */
	s->nap_ms = 20;
	s->recv_ms = 1;
	return df_ask_core(&sim_ops, s, SRV, 0x1234, ms, code);
}

static void ask_tests(void)
{
	static const ev_t good[] = { { 4000000048u, SRVF, 0 } }, late[] = { { 4000001600u, SRVF, 0 } },
		stranger[] = { { 4000000010u, OTHER, 0 } }, stranger_then[] = { { 4000000010u, OTHER, 0 }, { 4000000090u, SRVF, 0 } },
		wrong_id[] = { { 4000000010u, SRVF, 1 } }, wrong_then[] = { { 4000000010u, SRVF, 1 }, { 4000000070u, SRVF, 0 } },
		echo[] = { { 4000000010u, SRVF, 2 } }, refused[] = { { 4000000030u, SRVF, 3 } }, tiny[] = { { 4000000030u, SRVF, 4 } },
		edge[] = { { 4000001480u, SRVF, 0 } };
	sim_t s;
	int ms, code, r;

	r = ask(&s, good, 1, &ms, &code);
	CHECK("a reply at 48 ms: answers", r == DF_ST_UP && code == 0);
	CHECK("its time is the reply's, within one rest", ms >= 48 && ms <= 48 + 21);
	CHECK("one question went out, the one for this id and name", s.sends == 1 && s.qn == 47 && s.q[0] == 0x12 && s.q[1] == 0x34);
	r = ask(&s, NULL, 0, &ms, &code);
	CHECK("nothing comes: no answer", r == DF_ST_DOWN && code == -1);
	CHECK("the wait is the whole time and no longer than one rest more", ms >= DF_WAIT_MS && ms <= DF_WAIT_MS + 21);
	CHECK("one question only, never asked twice", s.sends == 1);
	r = ask(&s, late, 1, &ms, &code);
	CHECK("a reply after the time is up: no answer", r == DF_ST_DOWN && ms <= DF_WAIT_MS + 21);
	r = ask(&s, edge, 1, &ms, &code);
	CHECK("a reply just inside the time: answers", r == DF_ST_UP && ms < DF_WAIT_MS + 21);
	r = ask(&s, stranger, 1, &ms, &code);
	CHECK("a reply from another address: no answer", r == DF_ST_DOWN && code == -1);
	r = ask(&s, stranger_then, 2, &ms, &code);
	CHECK("another address first, then the server: answers", r == DF_ST_UP && ms >= 90);
	r = ask(&s, wrong_id, 1, &ms, &code);
	CHECK("a reply to another question: no answer", r == DF_ST_DOWN);
	r = ask(&s, wrong_then, 2, &ms, &code);
	CHECK("another question's reply first, then ours: answers", r == DF_ST_UP && ms >= 70);
	r = ask(&s, echo, 1, &ms, &code);
	CHECK("the question coming back is no answer", r == DF_ST_DOWN);
	r = ask(&s, tiny, 1, &ms, &code);
	CHECK("five bytes are no answer", r == DF_ST_DOWN);
	r = ask(&s, refused, 1, &ms, &code);
	CHECK("a reply that says the name is not known: the server answers (code 3)", r == DF_ST_UP && code == 3);
	memset(&s, 0, sizeof s);
	s.send_bad = 1;
	s.now = 500;
	s.nap_ms = 20;
	s.recv_ms = 1;
	r = df_ask_core(&sim_ops, &s, SRV, 0x1234, &ms, &code);
	CHECK("the question cannot be sent: no network", r == DF_ST_NONET && ms == 0 && code == -1);
	CHECK("and nothing is waited for", s.recvs == 0 && s.naps == 0 && s.sends == 1);
	memset(&s, 0, sizeof s);
	s.flood = 1;
	s.now = 500;
	s.nap_ms = 20;
	s.recv_ms = 1;
	r = df_ask_core(&sim_ops, &s, SRV, 0x1234, &ms, &code);
	CHECK("strangers' packets without end: no answer, and the wait ends by the clock", r == DF_ST_DOWN && ms >= DF_WAIT_MS && ms <= DF_WAIT_MS + 21
		&& s.recvs <= DF_WAIT_MS + 1);
	memset(&s, 0, sizeof s);
	s.now = 4294967295u - 40;	/* the clock wraps during the wait, nothing arrives */
	s.nap_ms = 20;
	s.recv_ms = 1;
	r = df_ask_core(&sim_ops, &s, SRV, 0x1234, &ms, &code);
	CHECK("the clock wraps during the wait: it still ends on time", r == DF_ST_DOWN && ms >= DF_WAIT_MS && ms <= DF_WAIT_MS + 21);
	memset(&s, 0, sizeof s);
	s.now = 7;
	s.nap_ms = 0;	/* a rest that does not move the clock: the reads do */
	s.recv_ms = 1;
	r = df_ask_core(&sim_ops, &s, SRV, 0x1234, &ms, &code);
	CHECK("a rest takes no time at all: the wait still ends", r == DF_ST_DOWN && ms >= DF_WAIT_MS && s.naps > 0);
}

int main(void)
{
	static const unsigned char want[47] = { 0xBE, 0xEF, 0x01, 0x00, 0x00, 0x01, 0, 0, 0, 0, 0, 0,
		5, 'g', 'a', 't', 'e', '1', 2, 'u', 's', 4, 'd', 'n', 'a', 's', 11, 'p', 'l', 'a', 'y', 's', 't', 'a', 't', 'i', 'o', 'n',
		3, 'o', 'r', 'g', 0, 0, 1, 0, 1 };
	unsigned char q[DF_PKT], r[DF_PKT];
	char t[64], big[80];
	df_line l[DF_GAMES + 24];
	static const unsigned char has5[5] = { 0, 1, 1, 1, 1 }, none3[3] = { 0, 0, 0 };
	int n, k;

	/* ---- addresses ---- */
	CHECK("a plain address", ip_is("67.222.156.250", 67, 222, 156, 250));
	CHECK("all zero", ip_is("0.0.0.0", 0, 0, 0, 0));
	CHECK("all 255", ip_is("255.255.255.255", 255, 255, 255, 255));
	CHECK("a leading zero is a number", ip_is("010.1.2.3", 10, 1, 2, 3));
	CHECK("256 is no part of an address", ip_bad("256.1.1.1"));
	CHECK("the last part too big", ip_bad("1.1.1.300"));
	CHECK("three parts", ip_bad("1.2.3"));
	CHECK("five parts", ip_bad("1.2.3.4.5"));
	CHECK("a space after", ip_bad("1.2.3.4 "));
	CHECK("a space before", ip_bad(" 1.2.3.4"));
	CHECK("letters", ip_bad("a.b.c.d"));
	CHECK("a name", ip_bad("psrewired.com"));
	CHECK("empty", ip_bad(""));
	CHECK("an empty part", ip_bad("1..2.3"));
	CHECK("a dot at the end", ip_bad("1.2.3."));
	CHECK("four digits", ip_bad("0001.2.3.4"));
	CHECK("a minus", ip_bad("1.2.3.-4"));
	CHECK("commas for dots", ip_bad("1,2,3,4"));
	CHECK("spaces for dots", ip_bad("1 2 3 4"));

	/* ---- the question ---- */
	memset(q, 0xAA, sizeof q);
	n = df_query(q, sizeof q, 0xBEEF, DF_ASK);
	CHECK("the question's length", n == 47);
	CHECK("the question's bytes", n == 47 && !memcmp(q, want, 47));
	CHECK("nothing written after it", q[47] == 0xAA);
	CHECK("it fits exactly", df_query(q, 47, 0xBEEF, DF_ASK) == 47);
	CHECK("one byte short", df_query(q, 46, 0xBEEF, DF_ASK) == -1);
	CHECK("no room for the head", df_query(q, 11, 1, "a") == -1);
	memset(q, 0xAA, sizeof q);
	CHECK("a label that does not fit: refused, and nothing written past the room", df_query(q, 14, 1, "abcdef") == -1 && q[14] == 0xAA && q[18] == 0xAA);
	CHECK("a one-letter name", df_query(q, sizeof q, 1, "a") == 12 + 2 + 1 + 4);
	CHECK("an empty name", df_query(q, sizeof q, 1, "") == -1);
	CHECK("a dot first", df_query(q, sizeof q, 1, ".org") == -1);
	CHECK("a dot last", df_query(q, sizeof q, 1, "org.") == -1);
	CHECK("two dots", df_query(q, sizeof q, 1, "a..b") == -1);
	memset(big, 'x', 64);
	big[64] = 0;
	CHECK("a label of 64", df_query(q, sizeof q, 1, big) == -1);
	big[63] = 0;
	CHECK("a label of 63", df_query(q, sizeof q, 1, big) == 12 + 1 + 63 + 1 + 4);
	n = df_query(q, sizeof q, 0x0102, "a.bc");
	CHECK("the id's two bytes, high first", n > 0 && q[0] == 1 && q[1] == 2);

	/* ---- the reply ---- */
	n = df_query(q, sizeof q, 0xBEEF, DF_ASK);
	memcpy(r, q, (size_t)n);
	CHECK("the question itself is no reply", df_reply(r, n, 0xBEEF) == -1);
	r[2] = 0x81;
	r[3] = 0x80;
	CHECK("a reply, code 0", df_reply(r, n, 0xBEEF) == 0);
	r[3] = 0x83;
	CHECK("a reply: the name is not known (3)", df_reply(r, n, 0xBEEF) == 3);
	r[3] = 0x05;
	CHECK("a reply: refused (5)", df_reply(r, n, 0xBEEF) == 5);
	r[3] = 0xFF;
	CHECK("only the low four bits are the code", df_reply(r, n, 0xBEEF) == 15);
	r[3] = 0x80;
	CHECK("another id, low byte", df_reply(r, n, 0xBEEE) == -1);
	CHECK("another id, high byte", df_reply(r, n, 0xBFEF) == -1);
	CHECK("twelve bytes are enough", df_reply(r, 12, 0xBEEF) == 0);
	CHECK("eleven are not", df_reply(r, 11, 0xBEEF) == -1);
	CHECK("nothing", df_reply(r, 0, 0xBEEF) == -1);
	r[2] = 0x81 | 0x08;
	CHECK("another kind of message (opcode 1)", df_reply(r, n, 0xBEEF) == -1);
	r[2] = 0x81 | 0x40;
	CHECK("another kind of message (opcode 8)", df_reply(r, n, 0xBEEF) == -1);
	r[2] = 0x80;
	CHECK("a reply without the recursion bit", df_reply(r, n, 0xBEEF) == 0);

	/* ---- the words ---- */
	df_state_text(DF_ST_UP, 48, t, sizeof t);
	CHECK("answers with its time", !strcmp(t, "answers, 48 ms"));
	df_state_text(DF_ST_UP, 0, t, sizeof t);
	CHECK("answers at once", !strcmp(t, "answers, 0 ms"));
	df_state_text(DF_ST_UP, 123456, t, sizeof t);
	CHECK("a time that cannot be: capped", !strcmp(t, "answers, 9999 ms"));
	df_state_text(DF_ST_UP, 10000, t, sizeof t);
	CHECK("the cap is 9999", !strcmp(t, "answers, 9999 ms"));
	df_state_text(DF_ST_UP, 9999, t, sizeof t);
	CHECK("9999 itself is shown", !strcmp(t, "answers, 9999 ms"));
	df_state_text(DF_ST_UP, -5, t, sizeof t);
	CHECK("a time below zero: zero", !strcmp(t, "answers, 0 ms"));
	df_state_text(DF_ST_DOWN, 48, t, sizeof t);
	CHECK("no answer, and no time with it", !strcmp(t, "no answer"));
	df_state_text(DF_ST_BUSY, 0, t, sizeof t);
	CHECK("asking", !strcmp(t, "asking..."));
	df_state_text(DF_ST_NONET, 0, t, sizeof t);
	CHECK("no network", !strcmp(t, "no network"));
	df_state_text(DF_ST_BADIP, 0, t, sizeof t);
	CHECK("bad address", !strcmp(t, "bad address"));
	df_state_text(DF_ST_NONE, 0, t, sizeof t);
	CHECK("not asked", !strcmp(t, "not asked"));
	memset(t, 'z', sizeof t);
	df_state_text(DF_ST_UP, 48, t, 8);
	CHECK("a short room is not overrun", strlen(t) == 7 && t[8] == 'z');

	/* ---- the list ---- */
	n = df_lines(l, DF_GAMES + 24, has5, 5, 3);
	CHECK("4 servers, the heading, 3 games", n == 8);
	CHECK("the preset without an address is left out", l[0].kind == DF_L_SERVER && l[0].ref == 1 && l[3].ref == 4);
	CHECK("the heading says how many games follow", l[4].kind == DF_L_HEAD && l[4].ref == 3);
	CHECK("the games in their order", l[5].kind == DF_L_GAME && l[5].ref == 0 && l[7].kind == DF_L_GAME && l[7].ref == 2);
	n = df_lines(l, DF_GAMES + 24, has5, 5, 0);
	CHECK("no games: servers and the heading", n == 5 && l[4].kind == DF_L_HEAD && l[4].ref == 0);
	n = df_lines(l, DF_GAMES + 24, has5, 5, 100);
	CHECK("more games than the list takes", n == 4 + 1 + DF_GAMES && l[4].ref == DF_GAMES && l[n - 1].ref == DF_GAMES - 1);
	n = df_lines(l, DF_GAMES + 24, none3, 3, 2);
	CHECK("no server with an address", n == 3 && l[0].kind == DF_L_HEAD && l[1].kind == DF_L_GAME);
	n = df_lines(l, DF_GAMES + 24, has5, 0, 0);
	CHECK("an empty table", n == 1 && l[0].kind == DF_L_HEAD);
	n = df_lines(l, 3, has5, 5, 3);
	CHECK("a list of three lines takes three", n == 3 && l[2].kind == DF_L_SERVER && l[2].ref == 3);
	n = df_lines(l, 6, has5, 5, 3);
	CHECK("a list cut inside the games", n == 6 && l[5].kind == DF_L_GAME && l[5].ref == 0);
	n = df_lines(l, DF_GAMES + 24, has5, 5, -1);
	CHECK("a count below zero is none", n == 5 && l[4].ref == 0);

	/* ---- Up and Down ---- */
	n = df_lines(l, DF_GAMES + 24, has5, 5, 3);	/* S S S S H G G G */
	CHECK("opens on the first server", df_first(l, n) == 0);
	CHECK("Down inside the servers", df_step(l, n, 0, 1) == 1);
	CHECK("Down from the last server passes the heading", df_step(l, n, 3, 1) == 5);
	CHECK("Up from the first game passes the heading", df_step(l, n, 5, -1) == 3);
	CHECK("Down from the last game comes round", df_step(l, n, 7, 1) == 0);
	CHECK("Up from the first server comes round", df_step(l, n, 0, -1) == 7);
	for (k = 0, n = df_lines(l, DF_GAMES + 24, has5, 5, 3); k < n; k++)
		if (l[k].kind != DF_L_HEAD)
			CHECK("no step ends on the heading", l[df_step(l, n, k, 1)].kind != DF_L_HEAD && l[df_step(l, n, k, -1)].kind != DF_L_HEAD);
	n = df_lines(l, DF_GAMES + 24, has5, 5, 0);	/* S S S S H */
	CHECK("no games: Down from the last server comes round", df_step(l, n, 3, 1) == 0);
	CHECK("no games: Up from the first server passes the heading", df_step(l, n, 0, -1) == 3);
	n = df_lines(l, DF_GAMES + 24, none3, 3, 2);	/* H G G */
	CHECK("no servers: opens on the first game", df_first(l, n) == 1);
	CHECK("no servers: Up from the first game comes round", df_step(l, n, 1, -1) == 2);
	n = df_lines(l, DF_GAMES + 24, none3, 3, 0);	/* H */
	CHECK("only the heading: opens on 0", df_first(l, n) == 0);
	CHECK("only the heading: a step stays", df_step(l, n, 0, 1) == 0 && df_step(l, n, 0, -1) == 0);
	CHECK("an empty list: a step stays", df_step(l, 0, 0, 1) == 0 && df_first(l, 0) == 0);
	n = df_lines(l, DF_GAMES + 24, has5 + 4, 1, 0);	/* S H */
	CHECK("one line to choose: a step stays on it", df_step(l, n, 0, 1) == 0 && df_step(l, n, 0, -1) == 0);

	ask_tests();
	printf("dnsfind_test: %d checks, %d failed\n", checks, failed);
	return failed ? 1 : 0;
}
