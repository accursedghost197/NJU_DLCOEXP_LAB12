#ifndef LAB12_MMIO_H
#define LAB12_MMIO_H
#include <stdint.h>

#define REG32(addr) (*(volatile uint32_t *)(addr))
#define TEXT_CELLS ((volatile uint16_t *)0x00200000u)
#define TEXT_WORDS ((volatile uint32_t *)0x00200000u)
#define VGA_FIRST_ROW REG32(0x00208000u)
#define VGA_CURSOR    REG32(0x00208004u)
#define VGA_THEME REG32(0x00208008)
#define VGA_REACTION  (1u << 18)  // write pulse, toggle once at the next frame
#define VGA_PAUSE_BG  (1u << 17)
#define VGA_MASCOT    (1u << 16)
#define VGA_ENABLED   (1u << 15)
#define VGA_HIDE_CURSOR (1u << 14)
#define KEY_PAGE_UP   0x80u
#define KEY_PAGE_DOWN 0x81u
enum { LEFT=0x82, RIGHT, UP, DOWN, HOME, END, DELETE_KEY, ESC, SHIFT=256, CTRL=512 };
#define KEY_DROPS REG32(0x0030000cu)
#define MILLIS REG32(0x00400004u)
#define KEY_READY     REG32(0x00300000u)
#define KEY_DATA      REG32(0x00300004u)
#define KEY_POP       REG32(0x00300008u)
#define TIMER_SECONDS REG32(0x00400000u)
#endif
