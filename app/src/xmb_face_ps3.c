/* Prism's face over the XMB at start-up: xmb_face.c's ops bound to the console (sysFs), and what SETTINGS asks. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ppu-lv2.h>
#include <lv2/sysfs.h>
#include <sys/file.h>	/* sysLv2FsRename */
#include "xmb_face.h"
#include "xmb_pins.h"
#include "check.h"	/* 0.98: chk.fw_mods for xmb_fw_check */

static const xmb_vsh_t vsh_table[] = { XMB_VSH_TABLE };
static const xmb_pins_t pins = { vsh_table, XMB_PIN_MODULE, XMB_PIN_MODULE_SIZE, XMB_PIN_FONT, XMB_PIN_FONT_SIZE };

static int p_size(const char *path, unsigned long long *n)
{
	sysFSStat st;

	int r = sysFsStat(path, &st);

	if (r != 0)
		return (unsigned)r == 0x80010006u ? XMB_MISSING : -1;
	*n = (unsigned long long)st.st_size;
	return 0;
}

static int p_read(const char *path, unsigned char **d, unsigned long long *n)
{
	unsigned long long sz;
	s32 fd;
	u64 got = 0, at = 0;

	*d = NULL;
	*n = 0;
	if (p_size(path, &sz) != 0)
		return -1;
	*d = malloc(sz ? sz : 1);
	if (!*d)
		return -1;
	if (sysFsOpen(path, SYS_O_RDONLY, &fd, NULL, 0) != 0)
	{
		free(*d);
		*d = NULL;
		return -1;
	}
	while (at < sz)
	{
		if (sysFsRead(fd, *d + at, sz - at, &got) != 0 || got == 0)
			break;
		at += got;
	}
	sysFsClose(fd);
	if (at != sz)
	{
		free(*d);
		*d = NULL;
		return -1;
	}
	*n = at;
	return 0;
}

static int p_write(const char *path, const unsigned char *d, unsigned long long n)
{
	s32 fd;
	u64 w = 0, at = 0;
	int r;

	if (sysFsOpen(path, SYS_O_WRONLY | SYS_O_CREAT | SYS_O_TRUNC, &fd, NULL, 0) != 0)
		return -1;
	while (at < n)
	{
		if (sysFsWrite(fd, d + at, n - at, &w) != 0 || w == 0)
			break;
		at += w;
	}
	r = sysFsClose(fd) == 0 && at == n ? 0 : -1;
	sysFsChmod(path, 0666);
	return r;
}

static int p_rename(const char *a, const char *b)
{
	return sysLv2FsRename(a, b) == 0 ? 0 : -1;
}

static int p_unlink(const char *p)
{
	return sysFsUnlink(p) == 0 ? 0 : -1;
}

static int p_rmdir(const char *p)
{
	return sysFsRmdir(p) == 0 ? 0 : -1;
}

static int p_exists(const char *p)
{
	sysFSStat st;

	return sysFsStat(p, &st) == 0;
}

static void p_log(const char *line)
{
	FILE *f = fopen(XMB_LOG, "a");

	if (f)
	{
		fprintf(f, "%s\n", line);
		fclose(f);
	}
}

static const xmb_ops_t ops = { &pins, p_read, p_size, p_write, p_rename, p_unlink, p_rmdir, p_exists, p_log };
static xmb_view_t view = { XG_WEBMAN, 0, 0 };

static int auto_on, combo_on;

static void refresh_flags(void)
{
	auto_on = xmb_auto_on(&ops);
	combo_on = xmb_combo_on(&ops);
}

int xmb_face_auto_on(void) { return auto_on; }
int xmb_face_combo_on(void) { return combo_on; }

int xmb_face_setting_toggle(int combo)
{
	int r;
	if (!view.on)
		return -1;
	r = combo ? xmb_combo_toggle(&ops) : xmb_auto_toggle(&ops);
	refresh_flags();
	return r;
}

/* SETTINGS opened: the one hash of vsh.self for this visit */
void xmb_face_visit(void)
{
	xmb_visit(&ops, &view);
	refresh_flags();
}

int xmb_face_on(void)
{
	return view.on;
}

int xmb_face_stopped(void)
{
	return view.stopped;
}

int xmb_face_gate(void)
{
	return view.gate;
}

const char *xmb_face_why(void)
{
	return xmb_gate_why(view.gate);
}

int xmb_face_toggle(char *msg, int n)
{
	int r = xmb_toggle(&ops, &view, msg, n);
	refresh_flags();
	return r;
}

int xmb_face_confirm(char *msg, int n)
{
	int r = xmb_confirm(&ops, &view, msg, n);
	refresh_flags();
	return r;
}

/* once at Prism's start: a swap the power cut is finished or undone; XMB_FACE_DEFAULT_ON (0: nothing) */
void xmb_face_startup(char *msg, int n)
{
	msg[0] = 0;
	if (p_exists(XMB_SCRIPT_OLD) || p_exists(XMB_SCRIPT_NEW) || p_exists(XMB_MODULE XMB_TMP_SUFFIX) || p_exists(XMB_FONT XMB_TMP_SUFFIX))
		xmb_recover(&ops);
	xmb_default(&ops, XMB_FACE_DEFAULT_ON, msg, n);
	{
		/* 0.98: still on after other system software went in: Off (xmb_face.h). chk is this start's (main.c: check_console first) */
		char m[220];

		if (xmb_fw_check(&ops, (chk.fw_mods & FW_FACE) != 0, m, (int)sizeof m) != 0 && m[0])
			snprintf(msg, n, "%s", m);
	}
}
