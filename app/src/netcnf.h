/* PS2 "Your Network Configuration File" (the BWNETCNF save) as Prism's Memory Cards page edits it.
 *
 * Facts (measured 2026-12-08 on the slim's internal card, lr/netemu/PRISM_NETCFG_DESIGN.md):
 *  - the folder holds icon.sys, SYS_NET.ICO, an index file BWNETCNF (plain text, one line per entry:
 *    "<type>,1,<file>,<name>"; type 0 = a combination (net*.cnf), 1 = a connection (ifc*.dat),
 *    2 = a device (dev*.dat)), and the entries' files;
 *  - *.dat files are encoded, *.cnf files are plain; every file's text starts with
 *    "# <Sony Computer Entertainment Inc.>\n\n";
 *  - the encoding: each little-endian u16 rotated left by 1, then XOR 0xFFFF (an odd last byte: the same
 *    on 8 bits). Rotation 1 everywhere = a console ID of zeros: what every config made under ps2_netemu
 *    holds (Sony's module XORs in the i.LINK ID; netemu gives it none). Re-encoding the card's three
 *    .dat files gave them back byte for byte.
 * Written by Prism from those facts; GPL-3.0-or-later like the rest of Prism. */
#ifndef PRISM_NETCNF_H
#define PRISM_NETCNF_H
#include <stdint.h>

#define NC_FOLDER	"BWNETCNF"
#define NC_FILES	40
#define NC_COMBOS	10	/* read from a card */
#define NC_MC_MAX	6	/* written to a card: Sony's library loads Combination1..6 only on a memory card */
#define NC_NAME		40
#define NC_IP		16

typedef struct
{
	char name[33];
	uint8_t *data;		/* as on the card (encoded for .dat) */
	uint32_t len;
} nc_file;

typedef struct
{
	char name[NC_NAME];	/* the combination's name: its KEY, "Combination<N>", N 1..6 (12-08: Sony's library
				 * loads a combination by the digits of this name, ps2sdk netcnf.c do_handle_combination_path;
				 * a setting named "CoD" was not offered by CoD3). Prism never lets it be typed: nc_build
				 * gives any other name the lowest free number. */
	char label[NC_NAME];	/* its connection's name in the index ("Setting 1"): free text, Prism's "Name" row */
	char net[33];		/* its file, netNNN.cnf */
	char ifc[33];		/* the connection it uses, ifcNNN.dat */
	char dev[33];		/* the device it uses, devNNN.dat */
	int dhcp;		/* 1 = the address comes from the router */
	char addr[NC_IP], mask[NC_IP], gw[NC_IP];
	char dns1[NC_IP], dns2[NC_IP];	/* "" = from the router (with dhcp) */
	int is_new;		/* added on this page, not on the card yet */
	int deleted;
} nc_combo;

typedef struct
{
	nc_combo c[NC_COMBOS];
	int n;
	int top;		/* >= 0 = this combination's line goes first in the index (games list them in this order);
				 * -1 = the order stays */
} nc_cfg;

void nc_decode(const uint8_t *in, uint32_t n, uint8_t *out);
void nc_encode(const uint8_t *in, uint32_t n, uint8_t *out);
int  nc_ip_ok(const char *s);			/* 1 = a dotted IPv4 address */

/* the folder's files -> the combinations; 0 = read, else why[] says why not */
int  nc_parse(const nc_file *f, int nf, nc_cfg *cfg, char *why, int why_n);
/* a new combination copied from combination `from` (its own connection file), its connection named label; its
 * name is the lowest free Combination<N>; its index, or -1 (NC_MC_MAX settings already) */
int  nc_add_copy(nc_cfg *cfg, int from, const char *label);
/* any name not a unique Combination1..6 -> the lowest free one (nc_build does the same on its own copy); how many changed */
int  nc_fix_names(nc_cfg *cfg);
/* the folder's files after the changes in cfg: out[] gets every file the folder must hold (unchanged files
 * share in[]'s data; new / changed ones are malloc'd and listed in owned[]); 0 = built */
int  nc_build(const nc_file *in, int nf, const nc_cfg *cfg, nc_file *out, int *nout, uint8_t **owned,
	      int *nowned, char *why, int why_n);
#endif
