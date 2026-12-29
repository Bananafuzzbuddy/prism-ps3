/* The player's own address for .CONFIG files: what may be typed, the address asked for one game, and what may be kept. Pure C; host/cfgsrc_test.c.
 * The address is a folder ("example.com/configs") or a question that ends with '=' ("example.com/get?id="): Prism adds "<serial>.CONFIG". */
#ifndef PRISM_CFGSRC_CORE_H
#define PRISM_CFGSRC_CORE_H

#define CS_TEXT		180	/* the longest address, without "https://" */
typedef struct { char host[64], path[CS_TEXT + 2]; } cs_addr;	/* path: from '/', up to where the serial goes */

/* "https://" in front may be left out. NULL = good; else what is wrong, in words */
const char *cs_parse(const char *text, cs_addr *a);
/* the first line of the address file that is not empty and no '#' comment, into out (CS_TEXT + 9). 0 = none */
int cs_file_line(const char *text, char *out, int n);
void cs_request(const cs_addr *a, const char *serial, char *out, int n);	/* the path asked for */
/* NULL = a config file by its size and its start; else what is wrong */
const char *cs_accept(const unsigned char *b, int len);
#endif
