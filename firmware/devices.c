#include "devices.h"
#include "mmio.h"
#include "terminal.h"
#include "ask.h"
#include "fs.h"
#include "net.h"

#define SWITCHES REG32(0x00700000)
#define BUTTONS  REG32(0x00700004)
#define LEDS     REG32(0x00700008)
#define DIGITS   REG32(0x0070000c)
#define MASK     REG32(0x00700010)
#define PRESSED  REG32(0x00700014)
static const char hex[]="0123456789ABCDEF";
static unsigned watching,mirror;
static unsigned old_sw,old_btn,old_pressed;

static int same(const char *a,const char *b) {
    while (*a && *a==*b) { ++a; ++b; }
    return *a==*b;
}
static int parse(const char **input,unsigned width,unsigned *value) {
    const char *s=*input;
    if (s[0]=='0' && (s[1]|32)=='x') s+=2;
    unsigned n=0,v=0;
    while (*s && *s!=' ') {
        unsigned c=*s++;
        if (c>='0' && c<='9') c-='0';
        else if ((c|32)>='a' && (c|32)<='f') c=(c|32)-'a'+10;
        else return 0;
        if (++n>width) return 0;
        v=(v<<4)|c;
    }
    while (*s==' ') ++s;
    *input=s;
    *value=v;
    return n!=0;
}
static void field(const char *name,unsigned v,unsigned width) {
    term_print(name,PROMPT);
    while (width) term_put(hex[(v>>(4*--width))&15],RESULT);
}
static void error(const char *s) { term_print(s,ERROR_TEXT); term_newline(); }
static void label(unsigned row,unsigned col,const char *s,unsigned style) {
    while (*s) TEXT_CELLS[(row<<7)+1+col++]=(style<<8)|*s++;
}
static void show_bits(unsigned row,unsigned bits) {
    for (unsigned i=0;i<16;++i) {
        unsigned x=15-i,on=(bits>>x)&1;
        label(row,2+4*i,on?" 1 ":" 0 ",on?(8|PROMPT):NORMAL);
    }
}
static void draw(void) {
    old_sw=SWITCHES; old_btn=BUTTONS; old_pressed=PRESSED;
    if (mirror) {
        LEDS=old_sw;
        DIGITS=(old_pressed<<24)|(old_btn<<16)|old_sw;
        MASK=255;
    }
    show_bits(4,old_sw); show_bits(9,LEDS);
    static const char *const names[]={" CENTER ","   UP   ","  DOWN  ","  LEFT  "," RIGHT  "};
    for (unsigned i=0;i<5;++i) {
        label(13,2+13*i,names[i],(old_btn>>i)&1 ? (8|PROMPT):NORMAL);
        label(15,2+13*i,(old_pressed>>i)&1?"  HIT   ":"   -    ",RESULT);
    }
    unsigned value=DIGITS, mask=MASK;
    for (unsigned i=0;i<8;++i) {
        unsigned x=7-i;
        char num[]={' ',(mask>>x)&1 ? hex[(value>>(4*x))&15]:'-',
                   (mask>>(x+8))&1 ? '.':' ',0};
        label(20,3+8*i,num,(mask>>x)&1 ? (8|RESULT):NORMAL);
    }
    label(23,2,mirror?"MIRROR ON    LEDs = SW     Display = hits | buttons | SW":"MIRROR OFF   Outputs hold the last values               ",PROMPT);
}
static void watch(void) {
    watching=1; mirror=0;
    term_prompt(); term_overlay(1);
    for (unsigned r=0;r<29;++r)
        for (unsigned i=0;i<35;++i) TEXT_WORDS[(r<<6)+i]=0x00200020;
    term_notice("Board I/O    LIVE");
    label(1,2,"SWITCHES    SW0 reset   SW1 auto boot",PROMPT);
    const char *bits="15  14  13  12  11  10  09  08  07  06  05  04  03  02  01  00";
    label(3,2,bits,NORMAL); label(8,2,bits,NORMAL);
    label(6,2,"LEDS",PROMPT);
    label(11,2,"BUTTONS     Held now and press history",PROMPT);
    label(18,2,"SEVEN SEGMENT    HEX     left to right",PROMPT);
    label(26,2,"M  mirror on/off      C  clear hits      Esc  return",PROMPT);
    draw();
    VGA_CURSOR=VGA_ENABLED|VGA_HIDE_CURSOR;
}
int devices_active(void) { return watching; }
void devices_poll(void) {
    if (watching && (old_sw!=SWITCHES || old_btn!=BUTTONS || old_pressed!=PRESSED)) draw();
}
int devices_key(unsigned key) {
    if (!watching) return 0;
    unsigned c=key&255;
    if (c==ESC || ((key&CTRL) && (c|32)=='c')) {
        watching=0; term_overlay(0);
    } else if ((c|32)=='m') { mirror^=1; draw(); }
    else if ((c|32)=='c') { PRESSED=31; draw(); }
    return 1;
}
int devices_command(const char *cmd,const char *arg) {
    unsigned v,dp=0;
    int all=same(cmd,"io");
    if (all && same(arg,"watch")) {
        if (ask_busy() || fs_busy() || net_busy()) error("Busy");
        else watch();
        return 1;
    }
    if (all && *arg) { error("Usage: io [watch]"); return 1; }
    if (all || same(cmd,"sw")) {
        if (*arg) { error("Usage: sw"); return 1; }
        field("SW ",SWITCHES,4);
    } else if (!same(cmd,"btn") && !same(cmd,"led") && !same(cmd,"seg")) return 0;
    if (all || same(cmd,"btn")) {
        if (same(arg,"clear")) PRESSED=31;
        else if (*arg) { error("Usage: btn [clear]"); return 1; }
        field(all?"  BTN ":"BTN ",BUTTONS,2); field("  HIT ",PRESSED,2);
    }
    if (all || same(cmd,"led")) {
        if (same(arg,"off")) LEDS=0;
        else if (same(arg,"on")) LEDS=65535;
        else if (*arg) {
            if (!parse(&arg,4,&v) || *arg) { error("Usage: led [HEX|on|off]"); return 1; }
            LEDS=v;
        }
        field(all?"  LED ":"LED ",LEDS,4);
    }
    if (all || same(cmd,"seg")) {
        if (same(arg,"off")) MASK=0;
        else if (*arg) {
            if (!parse(&arg,8,&v) || (*arg && !parse(&arg,2,&dp)) || *arg) {
                error("Usage: seg [HEX [DP]|off]"); return 1;
            }
            DIGITS=v; MASK=255|(dp<<8);
        }
        field(all?"  SEG ":"SEG ",DIGITS,8);
        field("  EN ",MASK&255,2); field("  DP ",MASK>>8,2);
    }
    term_newline();
    return 1;
}
