/* 12-19: host test of src/fwrow_core.c (the firmware row lookup, "compiled in" test, fw_row.bin). gcc -fsanitize; see fwrow_test.sh.
 * Prints FAIL lines and "fwrow_test: N checks, M failed". */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include "fwrow.h"

static int n, bad;
#define CK(c, ...) do { n++; if (!(c)) { bad++; printf("FAIL line %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static void upper(char *d, const char *s) { size_t i; for (i = 0; (d[i] = (char)toupper((unsigned char)s[i])); i++) ; }

static int same(const fw_rowfile_t *o, const fw_row_t *r)
{
	char h[65]; int i, k;
	for (i = 0; i < 32; i++) sprintf(h + 2 * i, "%02x", o->sha256[i]);
	if (strcmp(h, r->vsh_sha256) || o->size != r->vsh_size) return 0;
	if (o->slot_render != r->slot_render || o->mode_at != r->mode_at || o->fade_at != r->fade_at || o->settings_obj != r->settings_obj || o->code_hi != r->code_hi) return 0;
	if (o->ctl_get != r->ctl_get || o->ctl_set != r->ctl_set || o->ctl_toc != r->ctl_toc || o->n_guard != r->n_guard) return 0;
	if (memcmp(o->ctl_range, r->ctl_range, sizeof o->ctl_range) || memcmp(o->ctl_hash, r->ctl_hash, sizeof o->ctl_hash)) return 0;
	for (k = 0; k < r->n_guard; k++) if (o->guard[k][0] != r->guard[k][0] || o->guard[k][1] != r->guard[k][1]) return 0;
	return 1;
}

int main(void)
{
	int N = fw_row_count(), i, k;
	static unsigned char f[FW_ROW_FILE_MAX + 8], g[FW_ROW_FILE_MAX + 8];
	static fw_rowfile_t o;
	char up[80];

	CK(N >= 3, "rows %d", N);
	CK(!strcmp(fw_row_at(0)->vsh_sha256, "4135c4a5afa2e1ea59676685319d52ef51aa9df1b48b532b098309b922e471d6") && fw_row_at(0)->tested == 1, "row 0 is the E01 (PEX), tested");
	CK(!strncmp(fw_row_at(1)->vsh_sha256, "6ae8e831", 8), "row 1 is 4.93 CEX");
	CK(fw_row_at(N) == NULL && fw_row_at(-1) == NULL, "at() range");
	for (i = 0; i < N; i++)
	{
		const fw_row_t *r = fw_row_at(i);
		const char *w = r->what;
		int want = i < 2;	/* the EXPECTED set: 4.93 PEX and 4.93 CEX only; the D-PEX row and every other firmware are off */
		for (k = 0; k < i; k++) CK(strcmp(fw_row_at(k)->vsh_sha256, r->vsh_sha256), "duplicate hash rows %d %d", k, i);
		CK(fw_row_find(r->vsh_size, r->vsh_sha256) == r, "row %d: (size, sha) -> itself", i);
		upper(up, r->vsh_sha256);
		CK(fw_row_find(r->vsh_size, up) == r, "row %d: uppercase hex", i);
		CK(fw_row_find(r->vsh_size + 1, r->vsh_sha256) == NULL, "row %d: wrong size", i);
		strcpy(up, r->vsh_sha256); up[63] = up[63] == '0' ? '1' : '0';
		CK(fw_row_find(r->vsh_size, up) == NULL, "row %d: size matches, last hex digit wrong -> NULL", i);
		strcpy(up, r->vsh_sha256); up[0] = up[0] == '0' ? '1' : '0';
		CK(fw_row_find(r->vsh_size, up) == NULL, "row %d: first hex digit wrong -> NULL", i);
		CK(fw_row_find(r->vsh_size, "") == NULL && fw_row_find(r->vsh_size, NULL) == NULL, "row %d: empty / NULL hash", i);
		strcpy(up, r->vsh_sha256); strcat(up, "0");
		CK(fw_row_find(r->vsh_size, up) == NULL, "row %d: hash too long", i);
		up[0] = 0; strncat(up, r->vsh_sha256, 63);
		CK(fw_row_find(r->vsh_size, up) == NULL, "row %d: hash too short", i);
		CK(fw_row_compiled(r) == want, "row %d (%.40s): compiled %d want %d", i, w, fw_row_compiled(r), want);
		CK(fw_row_mods(r) == (want ? r->allow : 0), "row %d: mods", i);
		for (k = 0; k < 4; k++)
		{
			unsigned b = 1u << k;
			CK(fw_allows(r, b) == (want && (r->allow & b) != 0), "row %d bit %u", i, b);
		}
		CK(fw_allows(r, FW_ALL) == (want && r->allow != 0), "row %d all", i);
		/* file round trip */
		memset(f, 0xA5, sizeof f);
		k = fw_row_file(r, f, (int)sizeof f);
		CK(k > 0 && k <= FW_ROW_FILE_MAX, "row %d: file length %d", i, k);
		if (k > 0)
		{
			int j;
			CK(fw_row_file(r, g, k - 1) == -1, "row %d: no room refused", i);
			CK(fw_row_file(r, g, k) == k && !memcmp(f, g, (size_t)k), "row %d: deterministic, exact fit", i);
			CK(fw_row_parse(f, k, &o) == 0 && same(&o, r), "row %d: round trip", i);
			for (j = 0; j < k; j++)
			{
				memcpy(g, f, (size_t)k); g[j] ^= 0x01;
				if (fw_row_parse(g, k, &o) == 0) { CK(0, "row %d: flipped byte %d accepted", i, j); break; }
			}
			CK(fw_row_parse(f, k - 1, &o) != 0, "row %d: truncated by 1", i);
			CK(fw_row_parse(f, k + 0, &o) == 0, "row %d: untruncated again", i);
			memcpy(g, f, (size_t)k + 1); g[k] = 0;
			CK(fw_row_parse(g, k + 1, &o) != 0, "row %d: one byte too long", i);
			CK(fw_row_parse(f, 0, &o) != 0 && fw_row_parse(NULL, 10, &o) != 0, "row %d: empty", i);
			/* bad magic / version 2 with a VALID crc: each must be refused for its own reason, not only by the CRC */
			memcpy(g, f, (size_t)k); g[0] = 'X'; { u32 c = fw_crc32(g, (size_t)k - 4); g[k-4] = (unsigned char)(c >> 24); g[k-3] = (unsigned char)(c >> 16); g[k-2] = (unsigned char)(c >> 8); g[k-1] = (unsigned char)c; }
			CK(fw_row_parse(g, k, &o) == -2, "row %d: bad magic (valid CRC)", i);
			memcpy(g, f, (size_t)k); g[11] = 2; { u32 c = fw_crc32(g, (size_t)k - 4); g[k-4] = (unsigned char)(c >> 24); g[k-3] = (unsigned char)(c >> 16); g[k-2] = (unsigned char)(c >> 8); g[k-1] = (unsigned char)c; }
			CK(fw_row_parse(g, k, &o) == -3, "row %d: version 2 (valid CRC)", i);
			/* a valid CRC over the wrong LENGTH: 8 extra bytes before the CRC; and n_guard one too small / too big */
			memcpy(g, f, (size_t)k - 4); memset(g + k - 4, 0, 8); { u32 c = fw_crc32(g, (size_t)k + 4); g[k+4] = (unsigned char)(c >> 24); g[k+5] = (unsigned char)(c >> 16); g[k+6] = (unsigned char)(c >> 8); g[k+7] = (unsigned char)c; }
			CK(fw_row_parse(g, k + 8, &o) == -1, "row %d: valid CRC, 8 bytes too long", i);
			{ int off = 12 + 32 + 8 + 8 * 4 + 8 * 2 * 4 + 8 * 8 * 4 + 3, d2; for (d2 = -1; d2 <= 1; d2 += 2) { memcpy(g, f, (size_t)k); g[off] = (unsigned char)(g[off] + d2); { u32 c = fw_crc32(g, (size_t)k - 4); g[k-4] = (unsigned char)(c >> 24); g[k-3] = (unsigned char)(c >> 16); g[k-2] = (unsigned char)(c >> 8); g[k-1] = (unsigned char)c; } CK(fw_row_parse(g, k, &o) == -1, "row %d: valid CRC, n_guard %+d", i, d2); } }
			memcpy(g, f, (size_t)k); g[k-1] ^= 1;
			CK(fw_row_parse(g, k, &o) == -4, "row %d: bad CRC only", i);
		}
	}
	CK(!strstr(fw_row_at(N - 1)->what, "D-PEX") ? 1 : fw_row_compiled(fw_row_at(N - 1)) == 0, "D-PEX off");
	{ int dp = 0; for (i = 0; i < N; i++) if (strstr(fw_row_at(i)->what, "D-PEX")) { dp++; CK(!fw_row_compiled(fw_row_at(i)) && !fw_allows(fw_row_at(i), FW_BTFIX), "D-PEX row %d is off", i); } CK(dp == 3, "three D-PEX rows (4.92, 4.92.2, 4.93), %d", dp); }
	CK(!strncmp(fw_row_at(N - 1)->vsh_sha256, "c0a89a38", 8) && strstr(fw_row_at(N - 1)->what, "4.93 Evilnat [D-PEX]"), "last row is 4.93 D-PEX");
	CK(fw_row_find(0, "x") == NULL, "unknown size");
	CK(!fw_row_compiled(NULL) && !fw_allows(NULL, FW_BTFIX) && fw_row_mods(NULL) == 0 && fw_row_file(NULL, f, (int)sizeof f) == -1, "NULL row");

	/* synthetic rows: row 0 with ONE module value changed must stop being "compiled" (every field, every guard word) */
	{
		static u32 gd[FW_GUARD_MAX][2]; fw_row_t s;
		const fw_row_t *z = fw_row_at(0);
		int j;
		#define MUT(field, what) do { s = *z; s.field; CK(fw_row_compiled(&s) == 0 && !fw_allows(&s, FW_BTFIX), "changed %s still compiled", what); } while (0)
		memcpy(gd, z->guard, (size_t)z->n_guard * 8); s = *z; s.guard = (const u32 (*)[2])gd;
		CK(fw_row_compiled(&s) == 1, "copy of row 0 is compiled");
		MUT(slot_render ^= 4, "slot_render"); MUT(mode_at ^= 4, "mode_at"); MUT(fade_at ^= 4, "fade_at"); MUT(settings_obj ^= 4, "settings_obj");
		MUT(code_hi ^= 4, "code_hi"); MUT(ctl_get ^= 4, "ctl_get"); MUT(ctl_set ^= 4, "ctl_set"); MUT(ctl_toc ^= 4, "ctl_toc");
		MUT(n_guard -= 1, "n_guard"); MUT(n_guard += 1, "n_guard+1");
		for (j = 0; j < 8; j++) { MUT(ctl_range[j][0] ^= 4, "ctl_range addr"); MUT(ctl_range[j][1] ^= 4, "ctl_range len"); MUT(ctl_hash[j][0] ^= 1, "ctl_hash first"); MUT(ctl_hash[j][7] ^= 1, "ctl_hash last"); }
		/* allow: only the bit asked counts */
		for (k = 0; k < 4; k++) { s = *z; s.allow = 1u << k; for (j = 0; j < 4; j++) CK(fw_allows(&s, 1u << j) == (j == k), "allow %u asked %u", s.allow, 1u << j); }
		s = *z; s.allow = 0; CK(!fw_allows(&s, FW_ALL) && fw_row_mods(&s) == 0, "allow 0");
		/* every guard word and address, one at a time (on a copy that has its own guard array) */
		for (j = 0; j < z->n_guard; j++)
		{
			s = *z; s.guard = (const u32 (*)[2])gd;
			gd[j][1] ^= 1; CK(fw_row_compiled(&s) == 0, "guard word %d changed still compiled", j); gd[j][1] ^= 1;
			gd[j][0] ^= 4; CK(fw_row_compiled(&s) == 0, "guard address %d changed still compiled", j); gd[j][0] ^= 4;
		}
		/* the file carries the guards: a synthetic row's file round trips and differs from row 0's */
		s = *z; s.guard = (const u32 (*)[2])gd; gd[5][1] ^= 1;
		{ int a = fw_row_file(z, f, (int)sizeof f), b = fw_row_file(&s, g, (int)sizeof g); CK(a == b && a > 0 && memcmp(f, g, (size_t)a) != 0, "guard change changes the file"); }
	}
	printf("fwrow_test: %d checks, %d failed\n", n, bad);
	return bad != 0;
}
