/* 0.97 test 12: see disc_have.h */
#include "disc_have.h"

static int norm(const char *s, char *o, int n)
{
	int k = 0;

	for (; s && *s && k < n - 1; s++)
		if ((*s >= '0' && *s <= '9') || (*s >= 'A' && *s <= 'Z'))
			o[k++] = *s;
		else if (*s >= 'a' && *s <= 'z')
			o[k++] = (char)(*s - 'a' + 'A');
	o[k] = 0;
	return k;
}

int dh_same_id(const char *a, const char *b)
{
	char x[24], y[24];
	int i;

	if (!norm(a, x, sizeof x) || !norm(b, y, sizeof y))
		return 0;
	for (i = 0; x[i] || y[i]; i++)
		if (x[i] != y[i])
			return 0;
	return 1;
}

int dh_rank(int where, int kind)
{
	if (kind > 3)		/* 4 the disc, 5 a shortcut, 6 OPL */
		return -1;
	if (where == 2)
		return 0;
	if (where >= 3 && where <= 10)
		return 1;
	if (where == 14)
		return 2;
	return -1;
}
