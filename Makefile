# make         hackos.elf (for hackdbg) and hackos.hex (to flash, for hackgui)
# make run     in the emulator window
# make test
# hackcc and hackemu are repositories of their own, expected beside this one.
HACKCC  ?= $(abspath ../hackcc)
HACKEMU ?= $(abspath ../hackemu)
export HACKCC HACKEMU

SOURCES = basic.c bin.c edit.c fs.c io.c proc.c sh.c snake.c
CC_HACK = $(HACKCC)/scripts/hack-cc

all: hackos.elf hackos.hex

hackos.elf: $(SOURCES) os.h $(CC_HACK) $(wildcard $(HACKCC)/toolchain/runtime/*) $(wildcard $(HACKCC)/toolchain/include/*)
	$(CC_HACK) -Os $(SOURCES) -o $@

hackos.hex: hackos.elf
	$(HACKCC)/binutils/hack-objcopy $< $@

run: hackos.elf
	$(HACKEMU)/gui/hackgui hackos.elf

test: all
	python3 tests/test_os.py

clean:
	rm -f hackos.elf hackos.hex

.PHONY: all run test clean
