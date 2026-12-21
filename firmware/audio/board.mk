AUDIO_CFLAGS = -DAUDIO_CORE -march=rv32im -mabi=ilp32 -O2 -flto -ffreestanding -fno-builtin -fno-pic \
         -msmall-data-limit=0 -Wall -Wextra -Wshadow -Werror
AUDIO_LDFLAGS = -nostdlib -nostartfiles -Wl,--no-relax,-T,audio/sections.ld,--build-id=none

DEC = audio/audio-decoder/src
ASY = audio/synth/src
DAW = audio/simple-daw/src
DEC_SRC = $(wildcard $(DEC)/dsp/*.c) $(DEC)/config/timbres.c $(DEC)/config/score_brainiac.c
ASY_SRC = $(wildcard $(ASY)/dsp/*.c) $(ASY)/config/timbres.c $(ASY)/config/score_melody.c \
          $(ASY)/config/tonebank.c
DAW_SRC = $(wildcard $(DAW)/*.c)
# 只链接两套引擎的纯计算/资源与一个平台 libc；各项目的 main/hal/board_libc
# 不进入最终固件。控制层只通过 decoder 的 synth_* 与 synth 的 asy_* 访问它们。
AUDIO_SRC = startup.S audio/audio_app.c audio/audio_board.c \
      $(DEC)/board_libc.c $(DEC_SRC) $(ASY_SRC) $(DAW_SRC)
AUDIO_HDR = mmio.h audio/audio_app.h $(wildcard $(DEC)/dsp/*.h) \
      $(wildcard $(DEC)/config/*.h) $(ASY)/asy.h $(wildcard $(ASY)/dsp/*.h) \
      $(wildcard $(ASY)/config/*.h) $(wildcard $(DAW)/*.h)


audio.elf: $(AUDIO_SRC) $(AUDIO_HDR) audio/sections.ld audio/board.mk
	$(CC) $(AUDIO_CFLAGS) $(AUDIO_LDFLAGS) $(AUDIO_SRC) -o $@

.INTERMEDIATE: audio_program.bin audio_data.bin
audio_program.bin: audio.elf
	$(OBJCOPY) -O binary --only-section=.text $< $@
audio_data.bin: audio.elf
	$(OBJCOPY) -O binary --only-section=.rodata --only-section=.data $< $@
