/* 12-15: the false DS4 records. Prism's Bluetooth DS4 for OPL (0.95) could make the XMB keep a DS4 a second time, as a DS3,
 * in /setting/bt/controllerN: after a restart the DS4 then connects at the XMB but gives no input. This is the part with
 * no console calls (host/ctlfix_test.py runs it on the PC): count them in the bytes of xRegistry.sys, the request and
 * result lines shared with ctlfix.sprx, and what SETTINGS may offer. It must use the SAME rule as ctlfix.sprx
 * (ctlcore.h): the module refuses when its own count differs. Never logs or returns an address, a key or a name. */
#ifndef PRISM_APP_CTLFIX_CORE_H
#define PRISM_APP_CTLFIX_CORE_H
#include <stddef.h>
#include <stdint.h>

#define CTLFIX_MAX	4	/* one per paired pad (hid1 .. hid4); more = not understood, nothing is offered */

typedef struct
{
	int pads;		/* valid Sony pads (DS4, DS4 v2, DualSense, Edge) in hid1..4 */
	int matches;		/* false records: controllerN kept as a DS3 with the address of one of those pads */
	unsigned mask;		/* bit 0 = controller1 */
	int unreadable;		/* records of a length that the XMB would not take, or missing from the table */
} ctlfix_scan_t;

/* 0 = read; -1 = these bytes are not a registry */
int ctlfix_scan(const uint8_t *reg, size_t n, ctlfix_scan_t *o);

/* the request line; its length, 0 = count out of range */
int ctlfix_request(char *out, size_t on, int count);

enum { CTLFIX_DONE, CTLFIX_CODE, CTLFIX_NOPAD, CTLFIX_UNREADABLE, CTLFIX_COUNT, CTLFIX_NOT_ALL, CTLFIX_ENDS };
typedef struct
{
	unsigned end, asked, found, wiped, left, unreadable, changed;
} ctlfix_result_t;
/* 0 = exactly one line of ours */
int ctlfix_result(const char *t, size_t n, ctlfix_result_t *r);

typedef enum
{
	CF_OFF,			/* not a CECHA / B / C / E: Prism's Bluetooth never ran here */
	CF_UNKNOWN,		/* the registry could not be read, or it holds something not understood */
	CF_NONE,		/* nothing to repair */
	CF_FIRMWARE,		/* found, but not 4.93 */
	CF_HELPER,		/* found, but this Prism's Bluetooth helper would make them again */
	CF_OFFER,		/* found: the button works */
	CF_LEAVE,		/* pressed: the module waits for the XMB */
	CF_RESTART		/* the module has run and wrote something: the PS3 must restart */
} ctlfix_state_t;
typedef struct
{
	int gx, fw493, fixc;	/* CECHA / B / C / E (the name is from 0.95.1); 4.93; the helper is one that does not make the records */
	int scan_ok;
	ctlfix_scan_t scan;
	int marked, restarted;	/* the button was pressed (file), and the console has restarted since */
	int request;		/* the request file is still there */
	int result_ok;
	ctlfix_result_t result;
} ctlfix_in_t;
ctlfix_state_t ctlfix_state(const ctlfix_in_t *in);

#endif
