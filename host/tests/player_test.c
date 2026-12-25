#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "../../firmware/mmio.h"
#include "../../firmware/terminal.h"

#define MEDIA_TEST
#undef MILLIS
static unsigned MILLIS, CONTROL, SESSION, ARM, STATE, SHOWN, REJECTED, LINK_STATUS=3;
#include "../../firmware/media.c"

static int result;
static unsigned command, cancelled;
static char notice[64];
unsigned char net_data[1201];
unsigned net_length;
unsigned net_session(void) { return 42; }
int net_file_request(unsigned type,unsigned len) {
    command=type;
    result=0;
    net_length=len;
    return 1;
}
int net_file_result(void) { return result; }
void net_file_abort(void) { ++cancelled; }
int fs_busy(void) { return 0; }
unsigned fs_request_path(const char *s,unsigned start) {
    assert(start==1);
    strcpy((char *)net_data+1,s);
    return 1+strlen(s);
}
void term_notice(const char *s) { snprintf(notice,sizeof notice,"%s",s); }
void term_print(const char *s, enum text_style style) { (void)s; (void)style; }
void term_unsigned(uint32_t n) { (void)n; }
void term_put(char c, enum text_style style) { (void)c; (void)style; }
void term_newline(void) {}
static void reply(unsigned state) {
    result=1;
    net_length=8;
    put32(net_data,state<<24);
    put32(net_data+4,0);
    media_poll();
}
static void launch(const char *cmd,const char *arg,unsigned rate) {
    STATE=SHOWN=0;
    assert(media_command(cmd,arg) && command==START && net_data[0]==rate);
    put32(net_data,101);
    net_length=4;
    result=1;
    media_poll();
    assert(CONTROL==1 && SESSION==42 && ARM==101);
    media_poll();
    assert(command==READY && get32(net_data+4)==101 && net_data[8]==255);
    reply(SENT);
}
int main(void) {
    assert(media_command("bars","") && CONTROL==2);
    assert(media_key(ESC) && !CONTROL);
    launch("play","30 clip.mp4",30);
    MILLIS+=10;
    media_key(' ');
    media_poll();
    assert(command==HOLD && net_data[4]==1 && CONTROL==5);
    reply(0);
    MILLIS+=500;
    media_poll();
    assert(ARM==101 && !lost);
    media_key(' ');
    media_poll();
    assert(command==HOLD && !net_data[4] && CONTROL==1);
    reply(0);
    STATE=0xffbf;
    MILLIS+=17;
    media_poll();
    assert(ARM==102 && lost==1);
    media_poll();
    reply(SENT);
    STATE=65535;
    MILLIS+=40;
    media_poll();
    assert(ARM==102); // all packets received but no vblank yet
    STATE|=65536;
    SHOWN=1;
    media_poll();
    assert(ARM==103);
    STATE=0;
    media_poll();
    reply(END_STREAM);
    assert(!mode && !CONTROL && elapsed==67);
    launch("view","pic.png",0);
    STATE=0xffbf;
    MILLIS+=101; media_poll();
    assert(command==READY && !net_data[8] && net_data[9]==64 && ARM==101);
    reply(SENT);
    STATE=0x1ffff;
    MILLIS+=1100; media_poll();
    assert(command==HOLD);
    reply(0);
    assert(media_key(CTRL|'c') && !CONTROL && cancelled==2);
    launch("play","movie.gif",20);
    LINK_STATUS=0; media_poll();
    assert(!mode && !CONTROL && !strcmp(notice,"Link down"));
    LINK_STATUS=3; MILLIS=0xfffff000;
    launch("play","movie.gif",20);
    STATE=65536; media_poll(); STATE=0;
    for (int i=0;i<100;++i) {
        media_poll(); assert(waiting==READY);
        result=1; net_length=8; put32(net_data,0x000100c8); media_poll();
        MILLIS+=200;
    }
    assert(mode==VIDEO);
    media_key(' '); media_poll(); reply(0);
    MILLIS+=20000;
    media_key(' '); media_poll(); reply(0);
    media_poll(); assert(waiting==READY);
    reply(0); MILLIS+=15000; media_poll();
    assert(!mode && !CONTROL && !strcmp(notice,"Decode timeout"));
    assert(!strcmp(media_error(),"Decode timeout"));
    CONTROL=1u<<31; STATE=0;
    assert(media_command("wall","campus.jpg") && net_data[0]==128);
    put32(net_data,101); net_length=4; result=1; media_poll();
    assert(CONTROL==57); CONTROL|=1u<<31;
    media_poll(); assert(command==READY && net_length==10);
    reply(SENT);
    for (int i=0;i<15;i++) received[i]=~0u;
    received[14]&=~(1u<<31);
    MILLIS+=151; media_poll();
    assert(command==READY && net_length==68 && net_data[64]==128 && get32(net_data+8)==0);
    reply(SENT); STATE=0x1ffff; media_poll();
    assert(!mode && !strcmp(notice,"Wallpaper set. Open desktop"));
    assert(media_command("wall","off") && CONTROL==64);
    CONTROL=1u<<31;
    assert(media_command("play","hd clip.mp4") && net_data[0]==138);
    media_key(ESC); CONTROL=1u<<31;
    assert(media_command("play","clip.mp4") && net_data[0]==84);
    media_key(ESC);
    puts("PASS DDR client: quality, selective repair, wall, native video");
    puts("PASS media client: pause, resume, timeout, vblank ACK, EOF, missing mask, heartbeat, Ctrl+C and disconnect");
}
