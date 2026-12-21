CROSS ?= riscv64-unknown-elf-
CC = $(CROSS)gcc
OBJCOPY = $(CROSS)objcopy
CFLAGS = -march=rv32i -mabi=ilp32 -Os -ffreestanding -fno-builtin -fno-pic -msmall-data-limit=0 -Wall -Wextra -Werror
LDFLAGS = -nostdlib -nostartfiles -Wl,--no-relax,-T,sections.ld,--build-id=none

.PHONY: all sizes
all: program.mem data.mem audio_program.mem audio_data.mem
include audio/board.mk

sizes: terminal.elf audio.elf
	$(CROSS)size -A $^

SOURCES = startup.S main.c terminal.c editor.c net.c fs.c media.c ask.c boot.c shell.c calc.c perf.c bench.c devices.c trace.c desktop.c music.c
terminal.elf: $(SOURCES) $(wildcard *.h) sections.ld Makefile
	$(CC) $(CFLAGS) $(LDFLAGS) $(SOURCES) -lgcc -o $@

.INTERMEDIATE: program.bin data.bin
%.mem: %.bin make_mem.py
	python3 make_mem.py $< $@

program.bin: terminal.elf
	$(OBJCOPY) -O binary --only-section=.text $< $@

data.bin: terminal.elf
	$(OBJCOPY) -O binary --only-section=.rodata --only-section=.data $< $@
