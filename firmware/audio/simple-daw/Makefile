# Host tests and RV32IM cycle-model bench for simple-daw.
#   mingw32-make -C firmware/audio/simple-daw test
#   mingw32-make -C firmware/audio/simple-daw bench TONE=16 DENSE=1 SAMPLES=300000
ifeq ($(origin CC),default)
CC := gcc
endif
CROSS   ?= riscv-none-elf-
RCC     := $(CROSS)gcc
HOSTCC  ?= gcc
PYTHON  ?= python

SRC     := src/daw.c src/daw_tables.c src/daw_timbres.c src/daw_ui.c
HDR     := src/daw.h src/daw_timbres.h src/daw_ui.h
BUILD   := build
TONE    ?= 16
DENSE   ?= 1
SAMPLES ?= 300000
BOARD   := ../synth/board
DEC     := ../audio-decoder/src
ASY     := ../synth/src
DEC_SRC := $(wildcard $(DEC)/dsp/*.c) $(DEC)/config/timbres.c \
           $(DEC)/config/score_brainiac.c
ASY_SRC := $(wildcard $(ASY)/dsp/*.c) $(ASY)/config/timbres.c \
           $(ASY)/config/score_melody.c $(ASY)/config/tonebank.c
BENCH   := $(BUILD)/daw_bench.elf
APPBENCH:= $(BUILD)/daw_app_bench.elf
RVSIM   := $(BUILD)/rvsim$(if $(findstring Windows_NT,$(OS)),.exe,)

CFLAGS  := -std=c99 -O2 -Wall -Wextra -Wshadow -Wstrict-prototypes -Werror
RCFLAGS := -march=rv32im -mabi=ilp32 -O2 -flto -ffreestanding -fno-builtin \
           -fno-pic -msmall-data-limit=0 -Wall -Wextra -Wshadow -Werror \
           -DDAW_BENCH_TONE=$(TONE) -DDAW_BENCH_DENSE=$(DENSE)

.PHONY: all test bench clean
all: test

$(BUILD):
	@$(PYTHON) -c "import pathlib; pathlib.Path(r'$(BUILD)').mkdir(parents=True, exist_ok=True)"

$(BUILD)/test_daw.exe: tests/test_daw.c $(SRC) $(HDR) | $(BUILD)
	$(CC) $(CFLAGS) -Isrc -o $@ tests/test_daw.c $(SRC)

test: $(BUILD)/test_daw.exe
	$(BUILD)/test_daw.exe

$(BENCH): tests/daw_bench_board.c $(SRC) $(HDR) $(BOARD)/startup.S $(BOARD)/sections.ld ../synth/src/board_libc.c | $(BUILD)
	$(RCC) $(RCFLAGS) -Isrc -nostdlib -nostartfiles \
		-Wl,--no-relax,-T,$(BOARD)/sections.ld,--build-id=none \
		$(BOARD)/startup.S ../synth/src/board_libc.c tests/daw_bench_board.c $(SRC) -o $@

$(RVSIM): ../synth/tools/rvsim.c | $(BUILD)
	$(HOSTCC) -std=c99 -O2 -D__USE_MINGW_ANSI_STDIO=1 -Wall -Wextra -o $@ $<

bench: $(BENCH) $(RVSIM)
	$(RVSIM) $(BENCH) --max-samples $(SAMPLES)

$(APPBENCH): tests/daw_app_bench_board.c ../audio_app.c ../audio_app.h \
             $(DEC_SRC) $(ASY_SRC) $(SRC) $(HDR) $(BOARD)/startup.S \
             $(BOARD)/sections.ld $(ASY)/board_libc.c | $(BUILD)
	$(RCC) $(RCFLAGS) -I.. -Isrc -nostdlib -nostartfiles \
		-Wl,--no-relax,-T,$(BOARD)/sections.ld,--build-id=none \
		$(BOARD)/startup.S $(ASY)/board_libc.c \
		tests/daw_app_bench_board.c ../audio_app.c \
		$(DEC_SRC) $(ASY_SRC) $(SRC) -o $@

bench-app: $(APPBENCH) $(RVSIM)
	$(RVSIM) $(APPBENCH) --max-samples $(SAMPLES)

clean:
	@$(PYTHON) -c "import shutil; shutil.rmtree(r'$(BUILD)', ignore_errors=True)"
