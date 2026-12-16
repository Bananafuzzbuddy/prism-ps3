CC			:= ppu-gcc
CXX			:= ppu-g++
LD			:= ppu-ld 
OBJCOPY		:= ppu-objcopy
OBJDUMP		:= ppu-objdump
AR 			:= ppu-ar
STRIP		:= ppu-strip
INCLUDE		=  ../common ../../ps2emu/include ../../lv1/include ../../debug/include
INCLUDE		+= $(PS3DEV)/ppu/ppu/include
LIBSDIR     =
LIBS 		=
BUILD_TYPE 	= release
OUTPUT		= ps2hwemu_stage2.bin

CFLAGS = -ffunction-sections -fdata-sections -O2 -m64 -fno-builtin -fno-exceptions \
			   -O2 -Wall -Wno-strict-aliasing $(foreach dir,$(INCLUDE),-I$(dir)) \
			   -DPS2EMU -DPS2HWEMU -DFIRMWARE_CEX -ffreestanding 
CFLAGS += --std=gnu99 -mno-pltseq -fno-strict-aliasing -mno-altivec -mno-vsx -msoft-float

ifeq ($(BUILD_TYPE), debug)
CFLAGS += -DDEBUG
endif

ifeq ($(BUILD_TYPE), release)
endif

LDFLAGS= -T ldscript.ld -nostartfiles -nostdlib -nodefaultlibs -Wl,-static -Wl,-s -L. $(foreach dir,$(LIBSDIR),-L$(dir)) $(LIBS) \
	-Wl,--gc-sections -Wl,-Map=ps2hwemu_stage2.map

OBJS = start.o crt0.o main.o ../../ps2emu/src/libc.o ../../ps2emu/src/libc_c.o ../../ps2emu/src/memory.o ../../ps2emu/src/io.o ../../ps2emu/src/patch.o 

ifeq ($(BUILD_TYPE), debug)
OBJS += ../../lv1/src/hvcall.o ../../lv1/src/device.o ../../debug/src/debug.o ../../debug/src/printf.o 
endif

# --- PlayStation Prism S36 (LR gate 5 on ps2_emu). LR_GATE=0 builds stock Cobra. PRISM-WIRING-HW ---
LR_GATE ?= 0
ifneq ($(LR_GATE),0)
ifneq ($(LR_GATE),5)
$(error hwemu: only LR_GATE=5 is supported)
endif
CFLAGS += -DPRISM_LR=$(LR_GATE) -I../prism -fno-delete-null-pointer-checks
# 2026-11-24 (A01 kit): no alignment padding - layout only; -Os ICEs gcc 13 (port_tree.sh #3)
CFLAGS += -falign-functions=4 -falign-jumps=4 -falign-loops=4 -falign-labels=4
OBJS += ../prism/lr_main.o ../prism/lr_log.o ../prism/lr_probe.o
ifeq ($(LR_OPL),1)
# OPL for Prism (lr/opl/DESIGN.md): the card window instead of the file system and card layer
CFLAGS += -DLR_OPL=1
OBJS += ../prism/lr_hc.o ../prism/lr_usb.o ../prism/lr_opl.o
# 12-01: the read-only USB census (prism/lr_usbcen.c) in every OPL build
OBJS += ../prism/lr_usbcen.o
# 12-09 (a session): LR_HUBFIX=1 adds the two-hub fix (prism/lr_hubfix.h, lr/opl/hubfix): two hub dongles on the PS2
# side. The only helper code that stores into the emulator's state; test builds until a console run passes
ifeq ($(LR_HUBFIX),1)
CFLAGS += -DLR_HUBFIX=1 -DLR_CEN=1
# census + fix is 592 B over the 64 KB window: Prism's objects drop their traceback tables, as the card-game helper's do
$(filter ../prism/%,$(OBJS)): CFLAGS += -mtraceback=no
# and the census + fix object at -O1 (still 80 B over without it; -Os is gcc 13 ICE rs6000_savres_routine_name)
../prism/lr_usbcen.o: CFLAGS += -O1
else ifeq ($(LR_CEN),1)
CFLAGS += -DLR_CEN=1
endif
# 12-09 (a session): lr_main.c calls the census only under LR_CEN, which this Makefile never defined, so an A01 OPL
# helper built from the tree since that guard has NO census (the shipped 0.92.4 A01 test helper, a 12-01 build, has
# it). LR_CEN=1 puts it back; LR_HUBFIX=1 needs it (the fix runs from the census poll). Default left as it is.
else
OBJS += ../prism/lr_hc.o ../prism/lr_usb.o ../prism/lr_fs.o ../prism/lr_card.o
# 2026-11-29 (0.86 start-block capture, lr_main.c blk_try): the card-game helper had no room for it
# (gxemu: 8 bytes before .toc's ALIGN(256)). Prism's own objects drop their traceback tables, debugger
# metadata after each function that nothing reads at run time (-mtraceback=no). Cobra's objects and the
# LR_OPL builds are unchanged (byte-identical).
$(filter ../prism/%,$(OBJS)): CFLAGS += -mtraceback=no
endif
endif

# A01 BT (BT session 12-14, room probe): BT13 lean on ps2_emu
ifeq ($(LR_BT),10)
CFLAGS += -DLR_BT=10 -DLR_NOSNAP=1 -fno-asynchronous-unwind-tables -mtraceback=no
OBJS += ../prism/lr_bt.o
endif
# scratch 12-15: the XR3s link-up fix on ps2_emu
ifeq ($(LR_BT_EXITFIX),1)
CFLAGS += -DLR_BT_EXITFIX=1
endif
ifeq ($(LR_BT_UPFIX),1)
CFLAGS += -DLR_BT_UPFIX=1
# room for the fix in the lean + hub fix line: only the logger and the census change code shape
ifeq ($(LR_BT_LEAN),1)
../prism/lr_log.o: CFLAGS += -O1
../prism/lr_usbcen.o: CFLAGS += -fno-shrink-wrap
endif
endif
ifeq ($(LR_BT_LEAN),1)
CFLAGS += -DBT_LEAN=1 -mno-sum-in-toc
$(filter ../prism/%,$(OBJS)): CFLAGS += -fno-tree-ch -fno-move-loop-invariants
endif

all: $(OUTPUT)
	@cp $(OUTPUT) ../../../BIN
	@rm -f *.o *.elf *.map ../../ps2emu/src/*.o ../../lv1/src/*.o ../../debug/src/*.o

objdump: $(OUTPUT)
	$(OBJDUMP) -D -EB -b binary -m powerpc:common64 $(OUTPUT)

%.bin: %.elf
	$(OBJCOPY) -O binary $< $@
	
ps2hwemu_stage2.elf: $(OBJS) ldscript.ld
	$(CC) $(LDFLAGS) -o $@ $(OBJS)

%.o: %.S
	$(CC) $(CFLAGS) -c -o $@ $<

%.o: %.c
	$(CC) $(CFLAGS) -c -o $@ $<

clean:
	@echo -e "\e[1;32mCleaning hwemu...\e[0m"
	@rm -f *.o *.elf *.bin *.map ../../ps2emu/src/*.o ../../lv1/src/*.o ../../debug/src/*.o
