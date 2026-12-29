/* 0.99: net.c's reply reading (body_read, line_read, skip, one_req, https_req) run on the PC as it is, the TLS read
 * replaced by a script of bytes. Built with the address sanitizer by net_chunk_test.sh, which cuts net.c from body_read
 * to its end into net_extract.inc. The cases: lengths a site states that do not fit, bodies that are not kept, what a
 * failure is called once https_limit's time is over, and the one second try. NOT run here: late() itself (the
 * console's clock), the limit's tick rate, the certificate date floor, the name lookup and the connect. */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <stdint.h>

typedef uint8_t u8;
typedef uint32_t u32;
typedef uint64_t u64;

#define E_DNS		-1
#define E_CONNECT	-2
#define E_TLS		-3
#define E_REPLY		-4
#define E_BIG		-5
#define E_CHUNK		-6
#define E_SLOW		-7	/* net_chunk_test.sh fails when net.c says another number */

typedef struct { int unused; } br_sslio_context;
static br_sslio_context ioc;
static int fd = 3;
static char cur_host[64] = "h";
static char rest[4096];
static int n_rest;

static const char *script, *refill;	/* refill: what the site sends from the second request on */
static size_t script_n, script_at, refill_n;
static int late_now, write_fails, writes, opens;

static int late(void) { return late_now; }

static int br_sslio_read(br_sslio_context *c, void *dst, size_t len)
{
	size_t k = script_n - script_at;

	(void)c;
	if (!k)
		return -1;
	if (k > len)
		k = len;
	memcpy(dst, script + script_at, k);
	script_at += k;
	return (int)k;
}

static int br_sslio_write_all(br_sslio_context *c, const void *b, size_t n)
{
	(void)c; (void)b; (void)n;
	if (++writes == 2 && refill)
	{
		script = refill; script_n = refill_n; script_at = 0;
	}
	return write_fails ? -1 : 0;
}
static int br_sslio_flush(br_sslio_context *c) { (void)c; return 0; }
static int open_tls(const char *h) { (void)h; fd = 3; opens++; return 0; }
static void https_end(void) { fd = -1; n_rest = 0; }

#include "net_extract.inc"

#define CAP	16
static int bad, checks;

/* one reply; want = the result, wlen = the bytes kept (-1: not judged), open = 1 the connection is kept, 0 closed, -1 not judged */
static void t(const char *name, const char *reply, size_t n, int want, int wlen, int open)
{
	u8 *body = malloc(CAP);		/* its own block: one byte past it is seen by the sanitizer */
	u32 len = 99;
	int sent = 0, r;

	script = reply; script_n = n; script_at = 0; fd = 3; n_rest = 0; refill = NULL; late_now = write_fails = writes = opens = 0;
	r = one_req("h", "/x", 0, body, CAP, &len, &sent);
	checks++;
	if (r != want || (wlen >= 0 && (int)len != wlen) || (open >= 0 && (fd >= 0) != open))
	{
		bad++;
		printf("FAIL %s: returned %d (want %d), len %u (want %d), connection %s\n", name, r, want, len, wlen, fd >= 0 ? "kept" : "closed");
	}
	else
		printf("ok   %s\n", name);
	free(body);
}
#define T(name, reply, want, wlen, open) t(name, reply, sizeof reply - 1, want, wlen, open)

/* one https_req on a connection that is open (fd 3): first what the site sends to the first request, then to a second one
 * (NULL: nothing); is_late: the limit is over; wfail: every write fails. want = the result, wwrites = requests written */
static void h(const char *name, const char *first, const char *second, int is_late, int wfail, int want, int wlen, int wwrites)
{
	u8 *body = malloc(CAP);
	u32 len = 99;
	int r;

	script = first; script_n = strlen(first); script_at = 0; fd = 3; n_rest = 0;
	refill = second; refill_n = second ? strlen(second) : 0; late_now = is_late; write_fails = wfail; writes = opens = 0;
	r = https_req("h", "/x", 0, body, CAP, &len);
	checks++;
	if (r != want || (wlen >= 0 && (int)len != wlen) || writes != wwrites || (r < 0 && fd >= 0))
	{
		bad++;
		printf("FAIL %s: returned %d (want %d), len %u (want %d), %d requests written (want %d), connection %s\n", name, r, want, len, wlen,
			writes, wwrites, fd >= 0 ? "kept" : "closed");
	}
	else
		printf("ok   %s\n", name);
	free(body);
}
#define GOOD	"HTTP/1.1 200 OK\r\nContent-Length: 4\r\n\r\nABCD"

int main(void)
{
	T("chunked, two chunks of 4", "HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n4\r\n=\0\0\0\r\n4\r\nABCD\r\n0\r\n\r\n", 200, 8, 1);
	T("a chunk length that wraps the sum (ffffffffffffffff after one byte)",
	  "HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n1\r\nA\r\nffffffffffffffff\r\nBBBBBBBBBBBBBBBB\r\n0\r\n\r\n", E_BIG, -1, -1);
	T("a chunk length of 2^31", "HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n80000000\r\nBBBBBBBBBBBBBBBB\r\n0\r\n\r\n", E_BIG, -1, -1);
	T("a chunk length of 2^32 + 4", "HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n100000004\r\nBBBB\r\n0\r\n\r\n", E_BIG, -1, -1);
	T("one chunk of exactly the buffer", "HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n10\r\n0123456789abcdef\r\n0\r\n\r\n", 200, 16, 1);
	T("one chunk one byte over the buffer", "HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n11\r\n0123456789abcdefg\r\n0\r\n\r\n", E_BIG, -1, -1);
	T("two chunks, together one byte over", "HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n10\r\n0123456789abcdef\r\n1\r\ng\r\n0\r\n\r\n", E_BIG, -1, -1);
	T("a chunk shorter than it says", "HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n8\r\nABC", E_CHUNK, -1, -1);
	T("a length of exactly the buffer", "HTTP/1.1 200 OK\r\nContent-Length: 16\r\n\r\n0123456789abcdef", 200, 16, 1);
	T("a length one byte over the buffer", "HTTP/1.1 200 OK\r\nContent-Length: 17\r\n\r\n0123456789abcdefg", E_BIG, -1, -1);
	T("a length of 2^32 + 4", "HTTP/1.1 200 OK\r\nContent-Length: 4294967300\r\n\r\nABCD", E_BIG, -1, -1);
	T("a negative length: the body runs to the end, up to the buffer", "HTTP/1.1 200 OK\r\nContent-Length: -5\r\n\r\n0123456789abcdefghij", 200, 16, 0);
	T("no length: to the end of the connection", "HTTP/1.1 200 OK\r\n\r\nABCDE", 200, 5, 0);
	T("404 with a short body: read past, the connection is kept", "HTTP/1.1 404 Not Found\r\nContent-Length: 5\r\n\r\nnope!", 404, 0, 1);
	T("404, chunked: not read, the connection is closed", "HTTP/1.1 404 Not Found\r\nTransfer-Encoding: chunked\r\n\r\nffffffff\r\nBBBB", 404, 0, 0);
	T("404 with a length of 5 GB: not read, closed", "HTTP/1.1 404 Not Found\r\nContent-Length: 5000000000\r\n\r\nBBBB", 404, 0, 0);
	T("404 with a length just over the limit: not read, closed", "HTTP/1.1 404 Not Found\r\nContent-Length: 262145\r\n\r\nBBBB", 404, 0, 0);
	T("302: the code comes back, nothing is followed", "HTTP/1.1 302 Found\r\nLocation: https://other/\r\nContent-Length: 0\r\n\r\n", 302, 0, 1);
	T("a reply that is no HTTP", "hello\r\n\r\n", E_REPLY, -1, -1);
	T("a code under 200: it comes back and the connection is closed (the real reply must not answer the next request)",
	  "HTTP/1.1 100 Continue\r\n\r\n" GOOD, 100, 0, 0);
	{
		/* a body that is not kept, of exactly the most that is read past (net.c SKIP_MAX, 262,144): read, the connection kept */
		static const char hd[] = "HTTP/1.1 404 Not Found\r\nContent-Length: 262144\r\n\r\n";
		size_t n = sizeof hd - 1 + 262144;
		char *big = malloc(n);

		memcpy(big, hd, sizeof hd - 1);
		memset(big + sizeof hd - 1, 'x', 262144);
		t("404 with a length of exactly the limit: read past, the connection is kept", big, n, 404, 0, 1);
		checks++;
		if (script_at != n)
		{
			bad++;
			printf("FAIL the body of exactly the limit was not read to its end (%u of %u)\n", (unsigned)script_at, (unsigned)n);
		}
		free(big);
	}
	/* https_req: the one second try, and what a failure is called once the limit is over */
	h("a kept connection the server has closed: one second try, which gets the reply", "", GOOD, 0, 0, 200, 4, 2);
	h("the server closed it and the second try gets nothing either: -3, two requests, no third", "", "", 0, 0, E_TLS, -1, 2);
	h("nothing at all and the limit is over: -7, no second try", "", GOOD, 1, 0, E_SLOW, -1, 1);
	h("the request cannot be written and the limit is over: -7, no second try", GOOD, GOOD, 1, 1, E_SLOW, -1, 1);
	h("the request cannot be written, the limit is not over: -3 after the second try", GOOD, GOOD, 0, 1, E_TLS, -1, 2);
	h("a body that breaks off, the limit not over: -4, no second try", "HTTP/1.1 200 OK\r\nContent-Length: 10\r\n\r\nABC", GOOD, 0, 0, E_REPLY, -1, 1);
	h("a body that breaks off after the limit: -7", "HTTP/1.1 200 OK\r\nContent-Length: 10\r\n\r\nABC", GOOD, 1, 0, E_SLOW, -1, 1);
	h("a chunk that breaks off after the limit: -7", "HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n8\r\nABC", GOOD, 1, 0, E_SLOW, -1, 1);
	h("headers that break off after the limit: -7", "HTTP/1.1 200 OK\r\nContent-Le", GOOD, 1, 0, E_SLOW, -1, 1);
	h("too big stays too big after the limit", "HTTP/1.1 200 OK\r\nContent-Length: 17\r\n\r\n0123456789abcdefg", GOOD, 1, 0, E_BIG, -1, 1);
	h("a good reply after the limit is still a good reply", GOOD, NULL, 1, 0, 200, 4, 1);
	h("a body with no stated length that stops when the limit is over: -7, not a whole file", "HTTP/1.1 200 OK\r\n\r\nABC", GOOD, 1, 0, E_SLOW, -1, 1);
	h("a body with no stated length, the limit not over: the end of the connection is its end", "HTTP/1.1 200 OK\r\n\r\nABC", NULL, 0, 0, 200, 3, 1);
	h("a status of -7 is no status: -4, not our own words for a slow site", "HTTP/1.1 -7 x\r\n\r\n", GOOD, 0, 0, E_REPLY, -1, 1);
	h("a status of -3 is no status: -4, and no second try", "HTTP/1.1 -3 x\r\n\r\n", GOOD, 0, 0, E_REPLY, -1, 1);
	h("a status of 99: -4", "HTTP/1.1 99 x\r\nContent-Length: 0\r\n\r\n", GOOD, 0, 0, E_REPLY, -1, 1);
	h("a status of 600: -4", "HTTP/1.1 600 x\r\nContent-Length: 0\r\n\r\n", GOOD, 0, 0, E_REPLY, -1, 1);
	h("a status of 599 comes back as it is", "HTTP/1.1 599 x\r\nContent-Length: 0\r\n\r\n", GOOD, 0, 0, 599, 0, 1);
	printf("net_chunk_test: %d checks, %d failed\n", checks, bad);
	return bad ? 1 : 0;
}
