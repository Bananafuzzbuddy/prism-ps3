/* The module's own libc: nothing here calls netemu, so the PC stand-in needs no model of it. */
#ifndef PRISM_NE_LIBC_H
#define PRISM_NE_LIBC_H

#include <stddef.h>

void *memcpy(void *d, const void *s, size_t n);
void *memmove(void *d, const void *s, size_t n);
void *memset(void *d, int c, size_t n);
int memcmp(const void *a, const void *b, size_t n);
size_t strlen(const char *s);
int strcmp(const char *a, const char *b);
int strncmp(const char *a, const char *b, size_t n);
char *strcpy(char *d, const char *s);
void *malloc(size_t n);		/* bump allocator over a fixed arena in the module's bss; never freed */
void free(void *p);

#endif
