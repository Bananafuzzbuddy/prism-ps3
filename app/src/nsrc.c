/* Network source (ps3netsrv) for Prism: the socket part. nsrc.h */
#include <string.h>
#include "nsrc.h"

#ifdef _WIN32
#include <winsock2.h>
#define CLOSE(s)	closesocket(s)
typedef int socklen_t;
#else
#include <unistd.h>
#ifdef __PPU__
#include <net/net.h>
#endif
#include <sys/socket.h>
#include <sys/time.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#define CLOSE(s)	close(s)
#endif

static void timeouts(int s)
{
#ifdef _WIN32
	DWORD ms = NSRC_TIMEOUT_MS;

	setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, (const char *)&ms, sizeof ms);
	setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, (const char *)&ms, sizeof ms);
#else
	struct timeval tv;

	tv.tv_sec = NSRC_TIMEOUT_MS / 1000;
	tv.tv_usec = (NSRC_TIMEOUT_MS % 1000) * 1000;
	setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);
	setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof tv);
#endif
}

int nsrc_connect(nsrc_t *c, uint32_t ip, uint16_t port)
{
	struct sockaddr_in sa;
	int s;

	c->s = -1;
	c->dead = 1;
	c->opened = 0;
	s = (int)socket(AF_INET, SOCK_STREAM, 0);
	if (s < 0)
		return NSRC_E_SOCK;
	timeouts(s);
	memset(&sa, 0, sizeof sa);
	sa.sin_family = AF_INET;
	sa.sin_port = htons(port);
	sa.sin_addr.s_addr = htonl(ip);
	if (connect(s, (struct sockaddr *)&sa, sizeof sa) != 0)
	{
		CLOSE(s);
		return NSRC_E_CONNECT;
	}
	c->s = s;
	c->dead = 0;
	return 0;
}

void nsrc_close(nsrc_t *c)
{
	if (c && c->s >= 0)
		CLOSE(c->s);
	if (c)
	{
		c->s = -1;
		c->dead = 1;
	}
}

/* every result < 0 passes through here: the connection is not used again */
static int64_t die(nsrc_t *c, int64_t r)
{
	if (r < 0)
		c->dead = 1;
	return r;
}

static int tx(int s, const void *p, int n)
{
	const char *c = p;

	while (n > 0)
	{
		int k = (int)send(s, c, n, 0);

		if (k <= 0)
			return NSRC_E_SEND;
		c += k;
		n -= k;
	}
	return 0;
}

static int rx(int s, void *p, int n)
{
	char *c = p;

	while (n > 0)
	{
		int k = (int)recv(s, c, n, 0);

		if (k <= 0)
			return NSRC_E_RECV;
		c += k;
		n -= k;
	}
	return 0;
}

static int list(nsrc_t *c, const char *dir, nsrc_cb cb, void *ctx)
{
	int s = c->s;
	uint8_t q[NSRC_CMD + NSRC_PATH_MAX], e[NSRC_DIRENT];
	char path[16];
	int64_t cnt, i;
	int n, given = 0, stop = 0, r;
	nsrc_ent_t ent;

	for (n = 0; n < NSRC_NDIRS && (!dir || strcmp(dir, nsrc_dirs[n])); n++)
		;
	if (n == NSRC_NDIRS || !cb)
		return NSRC_E_ARG;
	path[0] = '/';
	strcpy(path + 1, dir);
	n = nsrc_req_open_dir(q, sizeof q, path);
	if ((r = tx(s, q, n)) || (r = rx(s, e, 4)))
		return r == NSRC_E_RECV ? NSRC_E_NODIR : r;	/* the server closes the connection for a missing folder */
	if (nsrc_s32(e) != 0)
		return NSRC_E_NODIR;
	n = nsrc_req_read_dir(q, sizeof q);
	if ((r = tx(s, q, n)) || (r = rx(s, e, 8)))
		return r;
	cnt = nsrc_s64(e);
	if (cnt < 0 || cnt > 100000)
		return NSRC_E_BADDIR;
	for (i = 0; i < cnt; i++)	/* every entry is read, even after cb says stop, so the connection stays in step */
	{
		if ((r = rx(s, e, NSRC_DIRENT)))
			return r;
		if (stop || nsrc_ent(e, &ent) || !nsrc_list_ok(&ent, dir))
			continue;
		given++;
		stop = cb(ctx, dir, &ent) != 0;
	}
	return given;
}

static int64_t open_(nsrc_t *c, const char *rel)
{
	int s = c->s;
	uint8_t q[NSRC_CMD + NSRC_PATH_MAX], a[16];
	int n = nsrc_req_open_file(q, sizeof q, rel), r;
	int64_t size;

	if (n < 0)
		return NSRC_E_ARG;
	if ((r = tx(s, q, n)) || (r = rx(s, a, 16)))
		return r;
	size = nsrc_s64(a);
	return size < 0 ? NSRC_E_OPEN : size;
}

static int64_t read_(nsrc_t *c, uint64_t off, void *buf, uint64_t n)
{
	int s = c->s;
	uint8_t q[NSRC_CMD], a[4];
	uint64_t done = 0;
	int r;

	if (!buf)
		return NSRC_E_ARG;
	while (done < n)
	{
		uint32_t want = n - done > NSRC_READ_MAX ? NSRC_READ_MAX : (uint32_t)(n - done);
		int32_t got;

		nsrc_req_read_file(q, sizeof q, off + done, want);
		if ((r = tx(s, q, NSRC_CMD)) || (r = rx(s, a, 4)))
			return r;
		got = nsrc_s32(a);
		if (got < 0 || (uint32_t)got > want)
			return NSRC_E_READ;
		if (got && (r = rx(s, (char *)buf + done, got)))
			return r;
		done += (uint32_t)got;
		if ((uint32_t)got < want)
			break;	/* the end of the file */
	}
	return (int64_t)done;
}

int nsrc_list(nsrc_t *c, const char *dir, nsrc_cb cb, void *ctx)
{
	return !c || c->dead ? NSRC_E_DEAD : (int)die(c, list(c, dir, cb, ctx));
}

int64_t nsrc_open(nsrc_t *c, const char *rel)
{
	if (!c || c->dead)
		return NSRC_E_DEAD;
	if (c->opened)
		return NSRC_E_ONEFILE;
	c->opened = 1;
	return die(c, open_(c, rel));
}

int64_t nsrc_read(nsrc_t *c, uint64_t off, void *buf, uint64_t n)
{
	return !c || c->dead ? NSRC_E_DEAD : die(c, read_(c, off, buf, n));
}

const char *nsrc_err(int e)
{
	switch (e)
	{
	case NSRC_E_SOCK: return "no socket";
	case NSRC_E_CONNECT: return "the server did not answer (is ps3netsrv running, and allowed through the PC's firewall?)";
	case NSRC_E_SEND: return "the connection broke while sending";
	case NSRC_E_RECV: return "the connection broke or timed out";
	case NSRC_E_ARG: return "bad request";
	case NSRC_E_NODIR: return "the server has no such folder";
	case NSRC_E_OPEN: return "the server could not open the file";
	case NSRC_E_READ: return "the server could not read the file";
	case NSRC_E_BADDIR: return "the server's folder list made no sense";
	case NSRC_E_DEAD: return "the connection already failed (reconnect)";
	case NSRC_E_ONEFILE: return "one file per connection (reconnect)";
	}
	return "unknown error";
}
