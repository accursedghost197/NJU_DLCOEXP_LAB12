#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "../../firmware/mmio.h"
#include "../../firmware/perf.h"

static union { uint16_t cells[16384]; uint32_t words[8192]; } text;
static uint32_t regs[4][32],snapshot[8];
#undef TEXT_CELLS
#undef TEXT_WORDS
#undef SNAP_A
#undef REG32
#define TEXT_CELLS text.cells
#define TEXT_WORDS text.words
#define SNAP_A snapshot
#define REG32(addr) regs[((addr)>>20)-2][((addr)>>2)&31]
#include "../../firmware/perf.c"

static int overlay,busy,cancelled;
void term_prompt(void) {}
void term_notice(const char *s) { assert(strlen(s)<=26); }
void term_overlay(int open) { overlay=open; }
int net_ready(void) { return 0; }
int net_busy(void) { return busy; }
int net_cancel(void) { ++cancelled; return 1; }
unsigned net_session(void) { return 42; }
int net_begin_test(unsigned count) { assert(count==1000); return busy=1; }
unsigned media_elapsed(void) { return 60000; }

static void expect(unsigned row,unsigned right,const char *s) {
    unsigned pos=(row<<7)+2+right-strlen(s);
    while (*s) assert((text.cells[pos++]&255)==(unsigned)*s++);
}
int main(void) {
    assert(!ratio(1,0,100) && ratio(12500000,10000000,1000)==1250);
    MILLIS=UINT32_MAX-250;
    RX_BYTES=UINT32_MAX-100;
    REG32(0x00500000)=3;
    REG32(0x00500034)=1200;
    perf_open();
    assert(overlay && perf_active());
    // The mock capture store writes 1. Choose a starting value just before wrap.
    previous.cpu.v[CYCLES]=1u-12500000u;
    snapshot[RETIRED]=10000000;
    snapshot[BRANCH]=40; snapshot[TAKEN]=30;
    RX_BYTES+=6000000; TX_BYTES+=5000;
    MILLIS+=499; perf_poll();
    assert(previous.ms!=MILLIS);
    ++MILLIS; perf_poll();
    expect(2,29,"500"); expect(4,29,"12500000"); expect(4,63,"10000000");
    expect(5,29,"1.250"); expect(5,63,"0.800"); expect(9,25,"75.0%");
    expect(18,29,"12000000"); expect(18,63,"10000"); expect(23,63,"20.0");
    perf_key(' '); MILLIS+=200000; perf_poll();
    assert(frozen && previous.ms!=MILLIS);
    perf_key(' '); assert(!frozen && previous.ms==MILLIS);
    perf_key('R'); assert(started==MILLIS);
    perf_key('t'); assert(busy);
    perf_key(ESC); assert(!overlay && !perf_active() && !cancelled);
    perf_open(); perf_key(CTRL|'c'); assert(!overlay && cancelled);
    puts("PASS top: counter rollover, 500 ms cadence, CPI, IPC, throughput, FPS, pause and exit");
}
