CC			:= ppu-gcc
CXX			:= ppu-g++
LD			:= ppu-ld 
OBJCOPY		:= ppu-objcopy
OBJDUMP		:= ppu-objdump
AR 			:= ppu-ar
STRIP		:= ppu-strip
INCLUDE		=  ../common ../../ps2emu/include ../../lv2/include ../../lv1/include ../../debug/include
INCLUDE		+= $(PS3DEV)/ppu/ppu/include
LIBSDIR     =
LIBS        =
BUILD_TYPE  = release
OUTPUT		= ps2gxemu_stage2.bin

CFLAGS = -ffunction-sections -fdata-sections -O2 -m64 -fno-builtin -fno-exceptions \
			   -O2 -Wall -Wno-strict-aliasing $(foreach dir,$(INCLUDE),-I$(dir)) \
			   -DPS2EMU -DPS2GXEMU -DFIRMWARE_CEX -ffreestanding 
CFLAGS += --std=gnu99 -mno-pltseq -fno-strict-aliasing -mno-altivec -mno-vsx -msoft-float

ifeq ($(BUILD_TYPE), debug)
CFLAGS += -DDEBUG
endif

ifeq ($(BUILD_TYPE), release)
endif

LDFLAGS= -T ldscript.ld -nostartfiles -nostdlib -nodefaultlibs -Wl,-static -Wl,-s -L. $(foreach dir,$(LIBSDIR),-L$(dir)) $(LIBS) \
	-Wl,--gc-sections -Wl,-Map=ps2gxemu_stage2.map

OBJS = start.o crt0.o main.o ../../ps2emu/src/libc.o ../../ps2emu/src/libc_c.o ../../ps2emu/src/memory.o ../../ps2emu/src/io.o \
	../../ps2emu/src/vuart.o ../../ps2emu/src/patch.o 

ifeq ($(BUILD_TYPE), debug)
OBJS += ../../lv1/src/hvcall.o ../../lv1/src/device.o ../../debug/src/debug.o ../../debug/src/printf.o 
endif

# --- PlayStation Prism S36 (LR gates). LR_GATE=0 builds stock Cobra. PRISM-WIRING-3 ---
LR_GATE ?= 0
# 12-09 (a session): LR_DIAG_SLIM=1 (an OPL build, not LR_REL): the E01 two-hub diagnostic with the census AND the hub fix
# in the 64 KB window. Compiler flags only here (no unwind tables, no traceback words); the source gates are #if LR_DIAG_SLIM
ifeq ($(LR_DIAG_SLIM),1)
CFLAGS += -DLR_DIAG_SLIM=1 -fno-asynchronous-unwind-tables -mtraceback=no
endif
# 12-09 12:5x: LR_PD_SCAN=<bytes> (PC TESTS ONLY): pd_watch_slim's IOP-RAM scan step; the PC model interprets every
# load in Python, so the console's 256 KB per poll takes hours there. Unset = the console build, unchanged.
ifneq ($(LR_PD_SCAN),)
CFLAGS += -DPD_SCAN=$(LR_PD_SCAN)
endif
ifeq ($(LR_REL),1)
ifneq ($(LR_GATE):$(LR_OPL),5:1)
$(error LR_REL=1 requires LR_GATE=5 and LR_OPL=1)
endif
endif
ifneq ($(LR_GATE),0)
CFLAGS += -DPRISM_LR=$(LR_GATE) -I../prism -fno-delete-null-pointer-checks
OBJS += ../prism/lr_main.o ../prism/lr_log.o ../prism/lr_probe.o
ifeq ($(LR_GATE),5)
# gate 5 makes no hypercall at all: no UDP mirror, no lv1 wrappers (and it needs the room)
ifeq ($(LR_OPL),1)
# OPL for Prism (lr/opl/DESIGN.md): the card window instead of the file system and card layer
CFLAGS += -DLR_OPL=1
# 12-09 (a session): LR_HUBFIX=1 adds the two-hub fix (prism/lr_hubfix.h, lr/opl/hubfix): two hub dongles on the PS2
# side. The only helper code that stores into the emulator's state; test builds until a console run passes
ifeq ($(LR_HUBFIX),1)
CFLAGS += -DLR_HUBFIX=1
endif
# 12-12 (gxprobe): LR_GXHOLD=1 (with LR_HUBFIX and LR_DIAG_SLIM, or the LR_REL release) = the plug-in freeze hold; 12-13 into the BT tree (BT11)
# 12-14 XR1 (BT session): LR_BT_OUT=1 = log the emulator's outgoing HCI / BCCMD / ACL control (diag only, not with LR_BT_LEAN)
ifeq ($(LR_BT_OUT),1)
CFLAGS += -DLR_BT_OUT=1
endif
# 12-14 XR3s (BT session): LR_BT_UPFIX=1 = the first-press link-up fix (patch_upfix.py)
ifeq ($(LR_BT_UPFIX),1)
CFLAGS += -DLR_BT_UPFIX=1
endif
# 12-15 fix C: LR_BT_EXITFIX=1 = the DS4 stays out of the list handed back to the XMB
ifeq ($(LR_BT_EXITFIX),1)
CFLAGS += -DLR_BT_EXITFIX=1
endif
ifeq ($(LR_BT_XR2),1)
CFLAGS += -DLR_BT_XR2=1
endif
ifeq ($(LR_GXHOLD),1)
CFLAGS += -DLR_GXHOLD=1
endif
# 12-13 (BT session, Bananafuzzbuddy: "yes i need bluetooth and ps button to fit together"): LR_BT_LEAN=1 with LR_BT=10 = BT13, the
# release BT: BT11 without the raw BT event dump (e/l/h/p/q lines, stamps); the dump stays in the BT diag builds
ifeq ($(LR_BT_LEAN),1)
# -mno-sum-in-toc: symbol+offset as addi after the TOC load, not a TOC entry of its own (size only)
CFLAGS += -DBT_LEAN=1 -mno-sum-in-toc
endif
ifeq ($(LR_REL),1)
# E01 release: audio copier and menu levels, with census, tracing and GSM disabled.
ifeq ($(LR_HUBFIX),1)
# 12-09: the hub-fix TEST build: no room for all, so the PS-button menu work (LR_MV headset levels, and LR_PB, the
# DS4 PS button, which lives inside LR_MV) is left out
CFLAGS += -DLR_REL=1 -DLR_HS_ONLY=1 -DLR_CEN=1 -DLR_GA=1
ifeq ($(LR_REL_PB),1)
# 12-10 (Bananafuzzbuddy: "get the ps button working again"): the hub-fix release WITH the menu levels + DS4 PS button. Room
# from the compiler flags the LR_DIAG_SLIM test helpers ran with on the E01 all of 12-09/10 (no unwind tables, no
# traceback words, every object)
CFLAGS += -DLR_MV=1 -DLR_PB=1 -fno-asynchronous-unwind-tables -mtraceback=no
endif
else
CFLAGS += -DLR_REL=1 -DLR_HS_ONLY=1 -DLR_CEN=1 -DLR_GA=1 -DLR_MV=1 -DLR_PB=1
endif
ifeq ($(LR_BT),1)
# 12-10 (a session): the DS4-over-Bluetooth diagnostic BT1 (prism/lr_bt.c, lr/opl/btds4): the BT stack's spins become
# exits, its connect traffic logged. A test build; with LR_REL + LR_HUBFIX (room)
CFLAGS += -DLR_BT=1 -fno-asynchronous-unwind-tables -mtraceback=no
OBJS += ../prism/lr_bt.o
endif
ifeq ($(LR_BT),3)
# 12-10 23:4x: BT4 = BT3 + connect/auth HCI events off the cap, link-key bytes of 0x18 never logged
CFLAGS += -DLR_BT=3 -fno-asynchronous-unwind-tables -mtraceback=no
OBJS += ../prism/lr_bt.o
endif
ifeq ($(LR_BT),4)
# 12-11 (BT session): BT5 = BT4 + who sends the host disconnect (0x20F50C), the L2CAP link / channel and DM security state
# machines (0x227F68), L2CAP signalling in, 0x0E noise dropped. LR_NOSNAP: no boot snapshots / probes (room, log space)
CFLAGS += -DLR_BT=4 -DLR_NOSNAP=1 -fno-asynchronous-unwind-tables -mtraceback=no
OBJS += ../prism/lr_bt.o
endif
ifeq ($(LR_BT),5)
# 12-11 (BT session): BT6 = BT5 with the engine / disconnect hooks storing records only; the HCI-in hook writes the lines
CFLAGS += -DLR_BT=5 -DLR_NOSNAP=1 -fno-asynchronous-unwind-tables -mtraceback=no
OBJS += ../prism/lr_bt.o
endif
ifeq ($(LR_BT),11)
# 12-13 (BT session): BT12d = BT11 + the app registry / pad-port lines at each connection and 8006 (the app-start failure). Diag
CFLAGS += -DLR_BT=11 -DLR_NOSNAP=1 -fno-asynchronous-unwind-tables -mtraceback=no
OBJS += ../prism/lr_bt.o
endif
ifeq ($(LR_BT),10)
# 12-13 (BT session): BT11 = BT10 + a time stamp (ms) on every bt line (the hold vs link-up race), the q ring 32 -> 8
# (room), and LR_GXHOLD below = the plug-in freeze hold (gxprobe A3 / m17gxh) so the DS4 can be plugged in at any time
CFLAGS += -DLR_BT=10 -DLR_NOSNAP=1 -fno-asynchronous-unwind-tables -mtraceback=no
OBJS += ../prism/lr_bt.o
endif
ifeq ($(LR_BT),9)
# 12-13 (BT session): BT10 = BT9 + no second HIDH record for a DS4 the PS3 already lists as a controller
# (BT9 console: the extra record moved the registry entry to idx 11, the link came in on idx 0 = no pad slot)
CFLAGS += -DLR_BT=9 -DLR_NOSNAP=1 -fno-asynchronous-unwind-tables -mtraceback=no
OBJS += ../prism/lr_bt.o
endif
ifeq ($(LR_BT),8)
# 12-13 (BT session): BT9 = BT8 + the DS4 slot's revision word = 3 (BT8 wrote 1: 0x7ECA8 then skips the
# active-low inversion and the PS byte = the console's haywire d-pad / stuck triangle / dead PS)
CFLAGS += -DLR_BT=8 -DLR_NOSNAP=1 -fno-asynchronous-unwind-tables -mtraceback=no
OBJS += ../prism/lr_bt.o
endif
ifeq ($(LR_BT),7)
# 12-12 (BT session): BT8 = BT7 + L2CAP data that overtakes the link-up is held and given back after it
CFLAGS += -DLR_BT=7 -DLR_NOSNAP=1 -fno-asynchronous-unwind-tables -mtraceback=no
OBJS += ../prism/lr_bt.o
endif
ifeq ($(LR_BT),6)
# 12-12 (BT session): BT7 = BT6 + a keyed DS4's address is given to HIDH (0x93C98) when it connects
CFLAGS += -DLR_BT=6 -DLR_NOSNAP=1 -fno-asynchronous-unwind-tables -mtraceback=no
OBJS += ../prism/lr_bt.o
endif
ifeq ($(LR_BT),2)
# 12-10 evening (a session): BT2 = BT1 + the DS4 link key answered from /tmp/prism_bt.key + DS4 reports -> DS3 layout
CFLAGS += -DLR_BT=2 -fno-asynchronous-unwind-tables -mtraceback=no
OBJS += ../prism/lr_bt.o
endif
ifeq ($(LR_PB_DIAG),1)
# 12-08: E01 diagnosis of the DS4 PS menu (no game-audio copier; page changes and port 0 traced into the log)
CFLAGS += -DLR_PB_DIAG=1
endif
OBJS += ../prism/lr_hc.o ../prism/lr_usb.o ../prism/lr_opl.o ../prism/lr_usbcen.o
else
ifeq ($(LR_OPL_TRACE),1)
# G2 diagnosis build (11-28): every PS2 read past the carrier recorded in /dev_hdd0/tmp/prism_opl_trace.bin
CFLAGS += -DLR_OPL_TRACE=1
endif
OBJS += ../prism/lr_hc.o ../prism/lr_usb.o ../prism/lr_opl.o
# 12-01: the read-only USB census (prism/lr_usbcen.c) in every OPL build
# 12-03: LR_CEN=0 leaves it out (with it the GSM build does not fit the 64 KB window: the GSM / Screen test helper)
ifneq ($(LR_CEN),0)
CFLAGS += -DLR_CEN=1
OBJS += ../prism/lr_usbcen.o
endif
# 12-03 night: LR_HS_ONLY=1 keeps only lr_usbcen.c's prism_hs watcher (the headset diagnostic helper; no census)
ifeq ($(LR_HS_ONLY),1)
CFLAGS += -DLR_HS_ONLY=1
endif
# 12-04: LR_AU_PROBE=1 (with LR_HS_ONLY) adds the game-audio probes R0..R5 (lr_usbcen.c au_probe): a probe build only
ifeq ($(LR_AU_PROBE),1)
CFLAGS += -DLR_AU_PROBE=1
endif
# 12-04: LR_GA=1 (with LR_HS_ONLY) adds the game-audio copier (lr_usbcen.c ga_*: the OHCI walker hooked at entry,
# SPE1 LS staging structs -> prism_hs's PRISMGA1 ring). Approved by a session 12-04 under #if LR_GA in lr_opl.c
ifeq ($(LR_GA),1)
CFLAGS += -DLR_GA=1
endif
# 12-04 night: LR_MV=1 (with LR_GA) adds the headset levels line in the emulator's PS-button menu (lr_usbcen.c mv_*:
# the string getter and the menu tick hooked at entry)
ifeq ($(LR_MV),1)
CFLAGS += -DLR_MV=1
endif
# 12-04 night: LR_PD_PROBE=1 (with LR_HS_ONLY, not LR_GA) appends 11 emulator words to each "pd" ring record (the USB
# pass-through's IOP-pause counter / state word / model flags: re_notes/gxemu_usb_passthrough_stall_2026-12-04.md s7)
ifeq ($(LR_PD_PROBE),1)
CFLAGS += -DLR_PD_PROBE=1
endif
# G10f (11-29): GSM / Screen settings on the E01 (prism/lr_gsm.c) in every gx OPL build; LR_GSM_LOG=1 adds the bench
# record and trigger keys. (A shipped E01 helper with it waits for its console gate.) G12 (11-30): LR_GSM=0 leaves it
# out (the E01 helper that ships before G10f's console run).
ifeq ($(LR_DIAG_SLIM),1)
LR_GSM := 0
endif
ifneq ($(LR_GSM),0)
CFLAGS += -DLR_GSM=1
OBJS += ../prism/lr_gsm.o
ifeq ($(LR_GSM_LOG),1)
CFLAGS += -DLR_GSM_LOG=1
endif
endif
endif # !LR_REL
else
OBJS += ../prism/lr_hc.o ../prism/lr_usb.o ../prism/lr_fs.o ../prism/lr_card.o
# 2026-11-29 (0.86 start-block capture, lr_main.c blk_try): the card-game helper had no room for it
# (gxemu: 8 bytes before .toc's ALIGN(256)). Prism's own objects drop their traceback tables, debugger
# metadata after each function that nothing reads at run time (-mtraceback=no). Cobra's objects and the
# LR_OPL builds are unchanged (byte-identical).
$(filter ../prism/%,$(OBJS)): CFLAGS += -mtraceback=no
endif
else
OBJS += ../prism/lr_net.o ../../lv1/src/hvcall.o ../../lv1/src/device.o
endif
ifeq ($(LR_GATE),3)
OBJS += ../prism/lr_ehci.o
endif
endif

all: $(OUTPUT)
	@cp $(OUTPUT) ../../../BIN	
	@rm -f *.o *.elf *.map ../../ps2emu/src/*.o ../../lv1/src/*.o ../../debug/src/*.o

objdump: $(OUTPUT)
	$(OBJDUMP) -D -EB -b binary -m powerpc:common64 $(OUTPUT)

%.bin: %.elf
	$(OBJCOPY) -O binary $< $@
	
ps2gxemu_stage2.elf: $(OBJS) ldscript.ld
	$(CC) $(LDFLAGS) -o $@ $(OBJS)

%.o: %.S
	$(CC) $(CFLAGS) -c -o $@ $<

%.o: %.c
	$(CC) $(CFLAGS) -c -o $@ $<

clean:
	@echo -e "\e[1;32mCleaning gxemu...\e[0m"
	@rm -f *.o *.elf *.bin *.map ../../ps2emu/src/*.o ../../lv1/src/*.o ../../debug/src/*.o

# 12-10: LR_REL_PB=1 also builds Prism's own objects at -O1 for size (-Os = the gcc 13 ICE rs6000_savres_routine_name,
# as the A01 test helper's lr_usbcen.o found). lr_usbcen.o alone at -O1 left the image 904 B over (66,440 B).
ifeq ($(LR_REL_PB),1)
$(filter ../prism/%,$(OBJS)): CFLAGS += -O1
endif
# 12-10 (a session): the BT1 diagnostic the same way (room)
ifeq ($(LR_BT),1)
$(filter ../prism/%,$(OBJS)): CFLAGS += -O1
endif
ifeq ($(LR_BT),2)
$(filter ../prism/%,$(OBJS)): CFLAGS += -O1
endif
ifeq ($(LR_BT),3)
$(filter ../prism/%,$(OBJS)): CFLAGS += -O1
endif
ifeq ($(LR_BT),4)
$(filter ../prism/%,$(OBJS)): CFLAGS += -O1
endif
ifeq ($(LR_BT),5)
$(filter ../prism/%,$(OBJS)): CFLAGS += -O1
endif
ifeq ($(LR_BT),7)
$(filter ../prism/%,$(OBJS)): CFLAGS += -O1
endif
ifeq ($(LR_BT),8)
$(filter ../prism/%,$(OBJS)): CFLAGS += -O1
endif
ifeq ($(LR_BT),9)
$(filter ../prism/%,$(OBJS)): CFLAGS += -O1
endif
ifeq ($(LR_BT),11)
$(filter ../prism/%,$(OBJS)): CFLAGS += -O1
endif
ifeq ($(LR_BT),10)
$(filter ../prism/%,$(OBJS)): CFLAGS += -O1
# 12-13 BT12 room probe: per-object optimisation overrides (make LR_OS_OBJS="../prism/x.o ..." LR_OS=-Os)
ifneq ($(LR_OS_OBJS),)
$(LR_OS_OBJS): CFLAGS += $(LR_OS)
endif
endif
# 12-13 BT13 room: Prism's objects without loop-header copying / loop-invariant motion (size only; -Os = the ICE). Measured
# 12-13: with the hold 0xFAE8 (1,304 B spare) against 0x101E8 at -O1 alone
# 12-14 XR1: the BT13 size flags without BT_LEAN (diag room)
ifeq ($(LR_BT_SMALL),1)
$(filter ../prism/%,$(OBJS)): CFLAGS += -fno-tree-ch -fno-move-loop-invariants
endif
ifeq ($(LR_BT_LEAN),1)
$(filter ../prism/%,$(OBJS)): CFLAGS += -fno-tree-ch -fno-move-loop-invariants
endif
ifeq ($(LR_BT),6)
$(filter ../prism/%,$(OBJS)): CFLAGS += -O1
endif
