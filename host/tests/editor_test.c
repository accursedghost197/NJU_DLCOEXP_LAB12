#include <assert.h>
#include <string.h>
#include <stdio.h>
#include "../../firmware/editor.h"

static void type(const char *s) { while (*s) assert(editor_key(*s++) == REDRAW); }

int main(void) {
    type("fib 12");
    editor_key(SHIFT|LEFT);
    editor_key(SHIFT|LEFT);
    editor_key(CTRL|'x');
    assert(!strcmp(edit.text,"fib ") && !strcmp(clipboard,"12"));
    editor_key(CTRL|'v');
    assert(!strcmp(edit.text,"fib 12"));
    editor_commit();
    type("draft");
    editor_key(LEFT); editor_key(UP);
    assert(!strcmp(edit.text,"fib 12"));
    editor_key(DOWN);
    assert(!strcmp(edit.text,"draft") && edit.pos==4);
    editor_key(HOME); editor_key(SHIFT|END); editor_key(CTRL|'C');
    assert(!strcmp(clipboard,"draft"));
    strcpy(clipboard,"hello\nthere\1");
    editor_key(CTRL|'v');
    assert(!strcmp(edit.text,"hello there"));
    editor_key(CTRL|LEFT);
    assert(edit.pos==6);
    editor_key(DELETE_KEY); editor_key('w');
    assert(!strcmp(edit.text,"hello where"));
    editor_key(CTRL|RIGHT); assert(edit.pos==11);
    editor_key(CTRL|'a'); editor_key(DELETE_KEY);
    for (int i=0;i<127;i++) type("x");
    assert(editor_key('y')==TOO_LONG);
    editor_key(SHIFT|LEFT);
    assert(editor_key(CTRL|'v')==TOO_LONG && edit.len==127 && edit.pos==126);
    editor_key(HOME);
    editor_key(DOWN); assert(edit.pos==68);
    editor_key(UP); assert(edit.pos==0);
    editor_key(END); editor_key(SHIFT|UP); editor_key(CTRL|'x');
    assert(edit.len==59 && strlen(clipboard)==68);
    editor_commit();
    for (int i=0;i<10;i++) { editor_key('0'+i); editor_commit(); }
    for (int i=0;i<10;i++) editor_key(UP);
    assert(!strcmp(edit.text,"2"));
    puts("PASS editor");
}
