/* host test of src/bt_pads.c against mk_padfile.py / padfile.py (host/bt_pads_vec.py writes their answers).
 * Prints case numbers and kinds only, never bytes: a real registry may be among the vectors.
 * gcc -I../src bt_pads_test.c ../src/bt_pads.c && ./a.out vectors.bin */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "bt_pads.h"

static int fails, runs;
#define T(c, what) do { runs++; if (!(c)) { fails++; printf("FAIL %s (line %d)\n", what, __LINE__); } } while (0)

static uint32_t rd32(const uint8_t *p) { return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3]; }

/* fixed cases that do not need Python */
static void fixed(void)
{
	static uint8_t out[BT_PADS_BYTES], small[BT_PADS_BYTES - 1], reg[16];
	int pads = 9;

	T(bt_pads_crc32((const uint8_t *)"123456789", 9) == 0xCBF43926u, "crc32 check value");
	T(bt_pads_crc32(NULL, 0) == 0, "crc32 of nothing");
	T(bt_pads_make(NULL, 0, out, sizeof out, &pads) == -2 && pads == 0, "no registry");
	T(bt_pads_make(reg, sizeof reg, NULL, sizeof out, NULL) == -2, "no out");
	T(bt_pads_make(reg, sizeof reg, small, sizeof small, NULL) == -2, "out too small");
	T(bt_pads_check((const uint8_t *)"PDP1", 4) == BT_PADS_E_SHORT, "short");
	{
		uint8_t h[BT_PADS_HDR] = { 'P', 'D', 'P', '1', 0, 0, 0, 0, 0, 0, 0, 0 };
		T(bt_pads_check(h, sizeof h) == BT_PADS_OK, "empty file is valid (crc of nothing = 0)");
		h[4] = 5;
		T(bt_pads_check(h, sizeof h) == BT_PADS_E_COUNT, "five pads");
	}
}

int main(int argc, char **argv)
{
	static uint8_t out[BT_PADS_BYTES], blob[BT_PADS_REC];
	FILE *f;
	uint8_t *v;
	long len, p = 0;
	int k[4] = { 0 }, cs = 0;

	fixed();
	if (argc < 2 || !(f = fopen(argv[1], "rb")))
	{
		printf("usage: bt_pads_test vectors.bin\n");
		return 2;
	}
	fseek(f, 0, SEEK_END);
	len = ftell(f);
	fseek(f, 0, SEEK_SET);
	v = malloc((size_t)len);
	if (!v || fread(v, 1, (size_t)len, f) != (size_t)len)
		return 2;
	fclose(f);
	while (p + 5 <= len)
	{
		const int kind = v[p];
		const uint32_t in_n = rd32(v + p + 1);
		const uint8_t *in = v + p + 5;
		const int32_t rc = (int32_t)rd32(in + in_n);
		const uint32_t ex_n = rd32(in + in_n + 4);
		const uint8_t *ex = in + in_n + 8;
		char what[64];
		int r, pads = -1;

		snprintf(what, sizeof what, "case %d kind %d", cs, kind);
		if (kind == 1)
		{
			r = bt_pads_make(in, in_n, out, sizeof out, &pads);
			T(r == rc && (r <= 0 || ((uint32_t)r == ex_n && !memcmp(out, ex, ex_n) && pads == out[4])) && (r > 0 || pads == 0), what);
		}
		else if (kind == 2)
		{
			memcpy(blob, in, BT_PADS_REC);
			r = bt_pads_fix_hat(blob);
			T(r == rc && (r < 0 || !memcmp(blob, ex, BT_PADS_REC)), what);
		}
		else
		{
			r = bt_pads_check(in, in_n);
			T(r == rc, what);
		}
		k[kind & 3]++;
		cs++;
		p = (long)(ex - v) + (long)ex_n;
	}
	memset(v, 0, (size_t)len);
	memset(out, 0, sizeof out);
	free(v);
	T(p == len, "vector file read to its end");
	T(k[1] >= 400 && k[2] >= 600 && k[3] >= 400, "every kind of vector there");
	printf("bt_pads: %d checks, %d failed (make %d, fix_hat %d, check %d)\n", runs, fails, k[1], k[2], k[3]);
	return fails != 0;
}
