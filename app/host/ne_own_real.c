/* host: ne_own_prepare on the REAL stock netemu + the user's keys + pc_kit/ne19rel.nepatch. Verdicts only, no key bytes. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ne_own.h"
static unsigned char *rd(const char *p, size_t *n) { FILE *f = fopen(p, "rb"); if (!f) return NULL; fseek(f, 0, 2); long z = ftell(f); fseek(f, 0, 0);
  unsigned char *b = malloc(z + 1); *n = fread(b, 1, z, f); fclose(f); b[*n] = 0; return b; }
int main(int c, char **v) {
  size_t kn, cn, sn, pn, on; char msg[300]; unsigned char *out;
  unsigned char *k = rd(v[1], &kn), *cv = rd(v[2], &cn), *s = rd(v[3], &sn), *p = rd(v[4], &pn);
  if (!k || !cv || !s || !p) { puts("BROKEN inputs"); return 2; }
  int r = ne_own_prepare(s, sn, (char *)k, kn, cv, cn, p, pn, &out, &on, msg, sizeof msg);
  printf("prepare rc %d: %s\n", r, msg);
  if (r) return 1;
  FILE *f = fopen(v[5], "wb"); fwrite(out, 1, on, f); fclose(f);
  /* mutant inputs: a flipped stock byte deep in the file, a damaged patch, a wrong base */
  s[sn - 100] ^= 1; r = ne_own_prepare(s, sn, (char *)k, kn, cv, cn, p, pn, &out, &on, msg, sizeof msg); printf("tampered stock: rc %d (%s)\n", r, msg); s[sn-100] ^= 1;
  p[pn - 1] ^= 1; r = ne_own_prepare(s, sn, (char *)k, kn, cv, cn, p, pn, &out, &on, msg, sizeof msg); printf("tampered patch byte: rc %d\n", r); p[pn-1] ^= 1;
  p[9] ^= 1; r = ne_own_prepare(s, sn, (char *)k, kn, cv, cn, p, pn, &out, &on, msg, sizeof msg); printf("wrong base: rc %d\n", r); p[9] ^= 1;
  r = ne_own_prepare(s, sn, (char *)k, kn, cv, cn, p, pn - 1, &out, &on, msg, sizeof msg); printf("short patch: rc %d\n", r);
  return 0; }
