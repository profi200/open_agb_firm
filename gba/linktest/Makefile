# Test ROM for the GBA <-> ARM11 channel. Needs devkitARM and libgba.
ifeq ($(strip $(DEVKITARM)),)
$(error "Please set DEVKITARM in your environment. export DEVKITARM=<path to>devkitARM")
endif

LIBGBA  ?= $(DEVKITPRO)/libgba
PREFIX  := $(DEVKITARM)/bin/arm-none-eabi-
ARCH    := -mthumb -mthumb-interwork -mcpu=arm7tdmi
CFLAGS  := $(ARCH) -std=gnu11 -O2 -Wall -Wextra -I../../include -isystem $(LIBGBA)/include
SOURCES := $(wildcard source/*.c)
HEADERS := $(wildcard source/*.h) ../../include/link_proto.h

.PHONY: all clean
all: linktest.gba

linktest.elf: $(SOURCES) $(HEADERS)
	$(PREFIX)gcc $(CFLAGS) $(SOURCES) -specs=gba.specs -L$(LIBGBA)/lib -lgba -o $@

linktest.gba: linktest.elf
	$(PREFIX)objcopy -O binary $< $@
	$(DEVKITPRO)/tools/bin/gbafix -tLINKTEST -cOAFL -m00 $@

clean:
	rm -f linktest.elf linktest.gba
