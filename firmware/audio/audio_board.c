/* Private RV32IM address space. Display and key events are bridged in hardware. */
#include "audio_app.h"
#include "../mmio.h"

#define SESSION REG32(0x0030000cu)
#define AUDIO_SAMPLE REG32(0x00500000u)
#define AUDIO_READY  REG32(0x00500004u)

static uint8_t board_ready(void) { return (uint8_t)(AUDIO_READY & 1u); }

static void board_write(uint8_t sample)
{
    AUDIO_SAMPLE = (uint32_t)sample;
}

static int board_poll_key(void)
{
    int key;
    if (!(KEY_READY & 1u)) return -1;
    key = (int)(KEY_DATA & 0xffu);
    KEY_POP = 1u;
    return key;
}

static void board_put_cell(unsigned row, unsigned col, char ch, unsigned style)
{
    if (row < 30 && col < 70)
        TEXT_CELLS[(row << 7) + col] = (style << 8) | (uint8_t)ch;
}

static void board_cursor(unsigned row, unsigned col, unsigned visible)
{
    VGA_CURSOR = VGA_ENABLED | (visible ? 0 : VGA_HIDE_CURSOR) | (row << 7) | col;
}

int main(void)
{
    static const AudioPlatform platform = {
        board_ready, board_write, board_poll_key, board_put_cell, board_cursor
    };
    for (;;) {
        while (!SESSION) { }
        audio_app_run(&platform);
        SESSION = 0;
    }
}
