#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "../../firmware/mmio.h"

static union { uint16_t cell[16384]; uint32_t word[8192]; } text;
static unsigned first_screen, cursor_reg, now;
#undef TEXT_CELLS
#undef TEXT_WORDS
#undef VGA_CURSOR
#undef VGA_FIRST_ROW
#undef MILLIS
#define TEXT_CELLS text.cell
#define TEXT_WORDS text.word
#define VGA_CURSOR cursor_reg
#define VGA_FIRST_ROW first_screen
#define MILLIS now
#include "../../firmware/terminal.c"
#include "../../firmware/ask.c"

unsigned char net_data[1201];
unsigned net_length;
static int outcome, aborted, kind, occupied;
int fs_busy(void) { return 0; }
const char *fs_cwd(void) { return "/notes"; }
int net_busy(void) { return occupied; }
unsigned fs_request_path(const char *s,unsigned start) {
    assert(!start);
    net_data[0]='/';
    strcpy((char *)net_data+1,s);
    return 1+strlen(s);
}
int net_file_request(unsigned t,unsigned len) {
    kind=t; net_length=len; outcome=0;
    return 1;
}
int net_file_result(void) { return outcome; }
void net_file_abort(void) { ++aborted; kind=0; outcome=0; }
static void response(const char *data,unsigned n,int result) {
    memcpy(net_data,data,n);
    net_data[n]=0;
    net_length=n;
    outcome=result;
    kind=0;
    ask_poll();
}
static void start(const char *cmd,const char *arg) {
    term_finish(1);
    assert(ask_command(cmd,arg));
    term_prompt();
}
static void check(unsigned row,const char *s) {
    for (unsigned i=0;s[i];++i) assert((get(row,i)&255)==(unsigned)s[i]);
}
int main(void) {
    terminal_init();
    term_prompt();
    start("ask","why");
    assert(kind==ASK && net_length==10 && !memcmp(net_data,"/notes\0why",10));
    response("1234",4,1);
    assert(kind==POLL && net_length==7 && !memcmp(net_data,"1234\0\0\3",7));
    response("\0",1,1);
    assert(!kind && ask_busy());
    now=99; ask_poll(); assert(!kind);
    now=100; ask_poll(); assert(kind==POLL);
    strcpy(edit.text,"draft");
    edit.len=5; edit.pos=4; edit.anchor=1;
    term_render(0);
    unsigned row=prompt;
    response("\3AA",3,1);
    check(row,"AA");
    check(prompt,"> draft");
    now+=80; ask_poll(); assert(kind==POLL && net_data[5]==2);
    char answer[71];
    answer[0]=2;
    memset(answer+1,'A',68);
    response(answer,67,1);
    assert(prompt==row+1 && ask_busy());
    assert(ask_key(' ') && kind==POLL && net_data[5]==68);
    assert(term_navigate(CTRL|SHIFT|UP));
    response("\1fib 12",7,1);
    assert(prompt==row+1); // incoming text waits until the user leaves browse mode
    term_navigate(ESC);
    ask_poll();
    assert(!ask_busy() && prompt==row+2);
    check(row+1,"fib 12");
    check(prompt,"> draft");
    assert(edit.len==5 && edit.pos==4 && edit.anchor==1 && (get(prompt,3)&0x800));
    term_navigate(CTRL|SHIFT|UP);
    for (int i=0;i<6;i++) term_navigate(SHIFT|RIGHT);
    term_navigate(CTRL|'c');
    assert(!strcmp(clipboard,"fib 12"));
    term_navigate(ESC);
    edit.len=edit.pos=edit.anchor=0;
    start("ask","stream");
    response("abcd",4,1);
    row=prompt;
    response("\3Who ",5,1);
    now+=80; ask_poll();
    response("\3are you?",9,1);
    check(row,"Who are you?");
    assert(prompt==row+1);
    now+=80; ask_poll();
    response("\1",1,1);
    assert(!ask_busy() && prompt==row+1);
    start("ask","interleave");
    response("abcd",4,1);
    row=prompt;
    response("\3Hi",3,1);
    term_finish(1); term_print("55",RESULT); term_newline(); term_prompt();
    now+=80; ask_poll();
    response("\1there",6,1);
    check(row,"Hi"); check(row+2,"55"); check(row+3,"there");
    start("askfile","x");
    assert(kind==PREVIEW && net_length==2 && !memcmp(net_data,"/x",2));
    response("file\0\2/x",8,1);
    check(prompt-1,"Send to Codex: /x (2 bytes)?");
    assert(!kind && ask_key('n') && !ask_busy() && aborted==1);
    start("askfile","x");
    response("file\0\2/x",8,1);
    assert(ask_key('Y') && kind==CONFIRM && !memcmp(net_data,"file",4));
    response("job1",4,1);
    assert(ask_key(CTRL|'c') && !ask_busy() && aborted==2);
    row=prompt;
    response("\1late",5,1);
    assert(prompt==row);
    start("ask","offline");
    response("Link down",9,-1);
    check(prompt-1,"Offline");
    start("ask","controls");
    response("job2",4,1);
    response("\1bad\033",5,1);
    check(prompt-1,"Bad answer");
    start("asksave","fib.txt");
    assert(kind==SAVE && net_length==7);
    response("Saved",5,1);
    assert(!ask_busy());
    start("ask","change");
    response("plan",4,1);
    response("\4Edit x",7,1);
    assert(ask_busy() && ask_key(' ') && !kind);
    assert(ask_key('n') && !ask_busy() && aborted==3);
    start("ask","write");
    response("plan",4,1);
    response("\4Edit x",7,1);
    assert(ask_key('Y') && kind==APPLY && net_length==4 && !memcmp(net_data,"plan",4));
    assert(ask_key(ESC) && ask_busy() && aborted==3);
    response("\1",1,1);
    assert(!ask_busy());
    occupied=1;
    start("ask","busy");
    check(prompt-1,"Busy");
    puts("PASS M5 client: polling, draft selection, answer copy, page offset, file consent, cancellation, offline and filtering");
}
