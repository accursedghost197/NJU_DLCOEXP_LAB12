/* Exercise the CPU-side mailbox and ensure audio leaves scrollback untouched. */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "../../mmio.h"
static union { uint16_t cell[16384]; uint32_t word[8192]; } host_frame, host_original;
static unsigned screen_row, cursor_reg, status_reg, sent, ticks, keys, data, pop;
#undef TEXT_CELLS
#undef TEXT_WORDS
#undef VGA_CURSOR
#undef VGA_FIRST_ROW
#undef KEY_READY
#undef KEY_DATA
#undef KEY_POP
#define TEXT_CELLS host_frame.cell
#define TEXT_WORDS host_frame.word
#define VGA_CURSOR cursor_reg
#define VGA_FIRST_ROW screen_row
#define KEY_READY keys
#define KEY_DATA data
#define KEY_POP pop
#include "../../terminal.c"
#undef REG32
#define REG32(a) (*((a)==0x00900000u ? &status_reg : &sent))
#include "../../music.c"

void net_poll(void) {
    assert(status_reg&1);
    if (ticks==0) {
        assert(sent==0x82 && pop==1);
        data=CTRL|'c'; pop=0; status_reg=3;
    } else if (ticks==1) {
        assert(!pop && sent==0x82);
        status_reg=1;
    } else {
        assert(pop && sent==3);
        keys=0; status_reg=0;
    }
    ++ticks;
}

int main(void) {
    terminal_init();
    for (int i=0;i<130;++i) { term_print("test",RESULT); term_newline(); }
    term_prompt();
    host_original=host_frame;
    unsigned old_row=screen_row, old_cursor=cursor_reg;
    assert(translate(DOWN)==0x83 && translate(ESC)==27);
    assert(!translate(LEFT) && !translate(RIGHT) && translate(CTRL|'C')==3);
    assert(translate(SHIFT|'A')=='A' && translate('\r')=='\r');
    keys=1; data=UP;
    music_open();
    assert(ticks==3 && !memcmp(&host_frame,&host_original,sizeof host_frame));
    assert(screen_row==old_row && cursor_reg==old_cursor);
    assert(term_navigate(KEY_PAGE_UP) && term_paused());
    assert(term_navigate(KEY_PAGE_DOWN) && !term_paused());
    puts("PASS audio mailbox, key translation, backpressure and scrollback restore");
    return 0;
}
