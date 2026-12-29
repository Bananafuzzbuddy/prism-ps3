/* NE log: the S36 formatter (lr_log.c, unchanged) + a RAM log written in place to
 * /dev_hdd0/tmp/prism_ne.log through netemu's UFS. The file must already exist and be big
 * enough (bench/ne_bench.py makes it): a write here never grows a file. */
#include "ne.h"
#include "ne_libc.h"
#include "ne_entry.h"
#include "lr.h"
#include "ne_api.h"
#include "ne_net.h"
#include "ne_wl.h"
#include "ne_lat.h"

/* --------------------------------------------------------------- formatter */
/* %s %c %d %u %x %X %p, flags: 0, width, l / ll. Always NUL-terminates. Returns length. */

static void put(char *out, int size, int *n, char c)
{
	if (*n + 1 < size)
		out[*n] = c;
	(*n)++;
}

int lr_vfmt(char *out, int size, const char *fmt, va_list ap)
{
	int n = 0;

	while (*fmt)
	{
		char c = *fmt++;

		if (c != '%')
		{
			put(out, size, &n, c);
			continue;
		}

		int zero = 0, width = 0, lng = 0;

		if (*fmt == '0')
		{
			zero = 1;
			fmt++;
		}
		while (*fmt >= '0' && *fmt <= '9')
			width = width * 10 + (*fmt++ - '0');
		while (*fmt == 'l')
		{
			lng = 1;
			fmt++;
		}

		c = *fmt ? *fmt++ : 0;

		if (c == 's')
		{
			const char *s = va_arg(ap, const char *);
			int l = 0;

			if (!s)
				s = "(null)";
			while (s[l])
				l++;
			for (; width > l; width--)
				put(out, size, &n, ' ');
			while (*s)
				put(out, size, &n, *s++);
		}
		else if (c == 'c')
		{
			put(out, size, &n, (char)va_arg(ap, int));
		}
		else if (c == 'd' || c == 'u' || c == 'x' || c == 'X' || c == 'p')
		{
			u64 v;
			int neg = 0, base = (c == 'd' || c == 'u') ? 10 : 16;
			char tmp[24];
			int l = 0;

			if (c == 'p')
				v = (u64)va_arg(ap, void *);
			else if (c == 'd')
			{
				s64 sv = lng ? va_arg(ap, long) : (s64)va_arg(ap, int);

				if (sv < 0)
				{
					neg = 1;
					sv = -sv;
				}
				v = (u64)sv;
			}
			else
				v = lng ? va_arg(ap, unsigned long) : (u64)va_arg(ap, unsigned int);

			do
			{
				int dgt = (int)(v % base);

				tmp[l++] = (char)(dgt < 10 ? '0' + dgt : (c == 'X' ? 'A' : 'a') + dgt - 10);
				v /= base;
			} while (v && l < 22);

			if (neg)
				tmp[l++] = '-';
			for (; width > l; width--)
				put(out, size, &n, zero ? '0' : ' ');
			while (l)
				put(out, size, &n, tmp[--l]);
		}
		else if (c)
		{
			put(out, size, &n, c);
		}
	}

	if (size > 0)
		out[n < size ? n : size - 1] = 0;

	return n < size ? n : size - 1;
}

int lr_fmt(char *out, int size, const char *fmt, ...)
{
	va_list ap;
	int n;

	va_start(ap, fmt);
	n = lr_vfmt(out, size, fmt, ap);
	va_end(ap);

	return n;
}

/* --------------------------------------------------------------- timebase */
/* mftb r3 encoded as S36 does (0x7c6c42e6, the form gxemu and netemu use): the assembler's
 * "mftb" may pick the mfspr form */
static u64 __attribute__((noinline)) tb_raw(void)
{
	register u64 v __asm__("3");

	__asm__ volatile(".long 0x7c6c42e6" : "=r"(v));
	return v;
}

u64 lr_tb(void)
{
	u64 v;
	int guard = 64;

	do
		v = tb_raw();
	while ((u32)v == 0 && --guard);
	return v;
}

void lr_mdelay(u32 ms)
{
	ne_usleep(ms * 1000u);
}

/* --------------------------------------------------------------------- log */
static char logbuf[LR_LOG_SZ];
static u32 loglen;
static u8 log_full, log_warned;

void lr_log(const char *fmt, ...)
{
	char line[240];
	va_list ap;
	int n;

	va_start(ap, fmt);
	n = lr_vfmt(line, sizeof(line), fmt, ap);
	va_end(ap);

	if (loglen + (u32)n < LR_LOG_SZ - 8)
	{
		memcpy(logbuf + loglen, line, (size_t)n);
		loglen += (u32)n;
	}
	else if (!log_full)
	{
		memcpy(logbuf + LR_LOG_SZ - 8, "\n#FULL#\n", 8);
		log_full = 1;
	}
	if (ne_net.up)
		if (!ne_wl_up())	/* W7: on Wi-Fi the wire stays silent: both use the same MAC */
			ne_net_udp(line, n);	/* best effort; the RAM / file log is the record */
}

void lr_log_flush(void)
{
	int fd;
	s64 size;

	ne_lat_mark(NE_LAT_LOG_BEGIN);	/* ne78lat: nothing unless events are being recorded */
	fd = ne_ufs_open(LR_LOG_FILE);
	if (fd < 0)
	{
		ne_lat_mark(NE_LAT_LOG_END);
		return;
	}
	size = ne_ufs_size(fd);
	if (size >= LR_LOG_SZ)
		ne_ufs_write(fd, 0, logbuf, LR_LOG_SZ);
	else if (!log_warned)
	{
		log_warned = 1;
		lr_log("log: %s is %ld bytes, need %d\n", LR_LOG_FILE, (long)size, LR_LOG_SZ);
	}
	ne_ufs_close(fd);
	ne_lat_mark(NE_LAT_LOG_END);
}

void lr_log_tail(const char *fmt, ...)
{
	char rec[LR_TAIL_SZ];
	va_list ap;
	int fd;

	memset(rec, 0, sizeof(rec));
	va_start(ap, fmt);
	lr_vfmt(rec, sizeof(rec) - 1, fmt, ap);
	va_end(ap);

	fd = ne_ufs_open(LR_LOG_FILE);
	if (fd < 0)
		return;
	if (ne_ufs_size(fd) >= LR_TAIL_OFF + LR_TAIL_SZ)
		ne_ufs_write(fd, LR_TAIL_OFF, rec, LR_TAIL_SZ);
	ne_ufs_close(fd);
}
