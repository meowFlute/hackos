# make         hackos.elf (for hackdbg), hackos.hex (to flash, for hackgui), and hackos.hack
#              and hackos.asm for the nand2tetris web IDE
# make run     in the emulator window
# make test
# hackcc and hackemu are repositories of their own, expected beside this one.
HACKCC  ?= $(abspath ../hackcc)
HACKEMU ?= $(abspath ../hackemu)
export HACKCC HACKEMU

SOURCES = basic.c bc.c bin.c edit.c fs.c io.c less.c proc.c sh.c snake.c
# a package of hackcc has its programs in one directory: make HACKCC=/usr/lib/hackcc
PACKAGE = $(wildcard $(HACKCC)/bin/hack-cc)
CC_HACK = $(or $(PACKAGE),$(HACKCC)/scripts/hack-cc)
OBJCOPY = $(if $(PACKAGE),$(HACKCC)/bin,$(HACKCC)/binutils)/hack-objcopy
RUNTIME = $(wildcard $(HACKCC)/toolchain/runtime/*) $(wildcard $(HACKCC)/toolchain/include/*) $(CC_HACK)

all: hackos.elf hackos.hex hackos.hack hackos.asm

# hack-cc writes the format that the suffix tells; .asm cannot be converted from .elf
hackos.elf hackos.asm: $(SOURCES) os.h $(RUNTIME)
	$(CC_HACK) -Os $(SOURCES) -o $@

hackos.hex hackos.hack: hackos.elf
	$(OBJCOPY) $< $@

run: hackos.elf
	$(HACKEMU)/gui/hackgui hackos.elf

test: all
	python3 tests/test_os.py

clean:
	rm -f hackos.elf hackos.hex hackos.hack hackos.asm

.PHONY: all run test clean
