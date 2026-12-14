#include "ne.h"
#include "ne_libc.h"

void *memcpy(void *d, const void *s, size_t n)
{
	u8 *dp = d;
	const u8 *sp = s;

	if ((((u64)dp | (u64)sp) & 7) == 0)
	{
		while (n >= 32)
		{
			u64 a = ((const u64 *)sp)[0], b = ((const u64 *)sp)[1], c = ((const u64 *)sp)[2], e = ((const u64 *)sp)[3];

			((u64 *)dp)[0] = a;
			((u64 *)dp)[1] = b;
			((u64 *)dp)[2] = c;
			((u64 *)dp)[3] = e;
			dp += 32;
			sp += 32;
			n -= 32;
		}
		while (n >= 8)
		{
			*(u64 *)dp = *(const u64 *)sp;
			dp += 8;
			sp += 8;
			n -= 8;
		}
	}
	while (n--)
		*dp++ = *sp++;
	return d;
}

void *memmove(void *d, const void *s, size_t n)
{
	u8 *dp = d;
	const u8 *sp = s;

	if (dp <= sp || dp >= sp + n)
		return memcpy(d, s, n);
	while (n--)
		dp[n] = sp[n];
	return d;
}

void *memset(void *d, int c, size_t n)
{
	u8 *dp = d;

	if (c == 0 && ((u64)dp & 7) == 0)
	{
		while (n >= 8)
		{
			*(u64 *)dp = 0;
			dp += 8;
			n -= 8;
		}
	}
	while (n--)
		*dp++ = (u8)c;
	return d;
}

int memcmp(const void *a, const void *b, size_t n)
{
	const u8 *x = a, *y = b;

	for (; n; n--, x++, y++)
		if (*x != *y)
			return (int)*x - (int)*y;
	return 0;
}

size_t strlen(const char *s)
{
	size_t n = 0;

	while (s[n])
		n++;
	return n;
}

int strcmp(const char *a, const char *b)
{
	while (*a && *a == *b)
	{
		a++;
		b++;
	}
	return (int)(u8)*a - (int)(u8)*b;
}

int strncmp(const char *a, const char *b, size_t n)
{
	for (; n; n--, a++, b++)
	{
		if (*a != *b)
			return (int)(u8)*a - (int)(u8)*b;
		if (!*a)
			return 0;
	}
	return 0;
}

char *strcpy(char *d, const char *s)
{
	char *r = d;

	while ((*d++ = *s++))
		;
	return r;
}

/* The arena: lr_fs takes 2048 extents (16 KB) and 256 catalogue entries (~60 KB). */
#define ARENA_SZ	0x14000
static u8 arena[ARENA_SZ] __attribute__((aligned(16)));
static u32 arena_used;

void *malloc(size_t n)
{
	void *p;

	n = (n + 15) & ~(size_t)15;
	if (n > ARENA_SZ - arena_used)
		return NULL;
	p = arena + arena_used;
	arena_used += (u32)n;
	return p;
}

void free(void *p)
{
	(void)p;
}
