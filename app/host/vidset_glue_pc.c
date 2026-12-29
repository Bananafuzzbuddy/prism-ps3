/* 0.99: src/vidset.c built on the PC, UNCHANGED: the file is included as it is. Only the place of the default's
 * file is moved (the console's /dev_hdd0/game/PRSM00001/USRDIR/video.txt does not exist on a PC), and one helper
 * stands for "Prism was closed and started again". Used by host/vidset_glue_test.c. */
#include "vidset.h"
#undef VID_FILE
char glue_vid_file[400];
#define VID_FILE glue_vid_file
#include "vidset.c"

void glue_vid_restart(void)
{
	dflt = -1;	/* vidset.c reads the file again at the next question, as after a start of Prism */
}
