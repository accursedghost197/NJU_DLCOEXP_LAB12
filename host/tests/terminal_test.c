#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "../../firmware/mmio.h"

static union { uint16_t cell[16384]; uint32_t word[8192]; } text;
static unsigned screen_row, cursor_reg;
#undef TEXT_CELLS
#undef TEXT_WORDS
#undef VGA_CURSOR
#undef VGA_FIRST_ROW
#define TEXT_CELLS text.cell
#define TEXT_WORDS text.word
#define VGA_CURSOR cursor_reg
#define VGA_FIRST_ROW screen_row
#include "../../firmware/terminal.c"

static void navigate(unsigned event) { assert(term_navigate(event)); }

int main(void) {
    terminal_init();
    for (int i=0; i<126; ++i) term_newline();
    for (int i=0; i<68; ++i) term_put('a', RESULT);
    term_print("bc", RESULT);
    term_newline();
    editor_key('x'); editor_key('y'); editor_key(SHIFT|LEFT);
    term_prompt();
    assert(physical(last)==1 && (get(last,3)&0x800));
    navigate(CTRL|SHIFT|UP);
    navigate(UP); navigate(SHIFT|DOWN); navigate(SHIFT|END);
    assert(physical(mark.row)==126 && physical(focus.row)==0);
    assert((get(mark.row,0)&0x800) && (get(focus.row,1)&0x800));
    navigate(CTRL|'c');
    assert(strlen(clipboard)==70 && !strcmp(clipboard+68,"bc"));
    navigate(ESC);
    assert((get(last-2,0)>>8)==RESULT && (get(last-1,1)>>8)==RESULT);
    assert(edit.anchor==2 && edit.pos==1 && !strcmp(edit.text,"xy"));
    term_finish(0);
    term_print("Async reply",RESULT); term_newline(); term_prompt();
    assert(get(last,2)=='x' && get(last,3)==('y'|0x800));
    assert((cursor_reg&127)==4);
    navigate(KEY_PAGE_UP);
    assert(term_paused());
    navigate(KEY_PAGE_DOWN);
    assert(!term_paused());
    for (int i=0; i<160; ++i) term_newline();
    assert(!browsing && top==98);
    puts("PASS ring 126->0 soft wrap copy, attributes, view and async draft");
}
