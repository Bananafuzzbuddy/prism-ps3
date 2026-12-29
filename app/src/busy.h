/* busy.c: the loading screen keeps moving while the app waits (1.00) */
#ifndef BUSY_H
#define BUSY_H
int busy_init(void);		/* after gfx_init: 0, or why not (not the RSX drawing, no mutex, no thread) */
void busy_save(const void *g, const char *head, const char *title, float done, const char *what);
void busy_lend(void);
int busy_watch_start(unsigned was);	/* 0.98 final: the pad is watched while the drawing is lent; 1 = there is a ticker to do it */
unsigned busy_watch_stop(unsigned *was, unsigned *looks);	/* the buttons that went down meanwhile; *was = the last look's */
extern unsigned busy_frames;
#endif
