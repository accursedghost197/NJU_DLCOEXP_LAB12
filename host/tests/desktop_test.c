#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "../../firmware/mmio.h"
static union { uint16_t cells[16384]; uint32_t words[8192]; } display;
static uint32_t cursor,seconds,link_status=3;
#undef TEXT_CELLS
#undef TEXT_WORDS
#undef VGA_CURSOR
#undef TIMER_SECONDS
#undef REG32
#define TEXT_CELLS display.cells
#define TEXT_WORDS display.words
#define VGA_CURSOR cursor
#define TIMER_SECONDS seconds
static uint32_t pad;
#define REG32(a) ((a)==0x00700004 ? pad : link_status)
#include "../../firmware/desktop.c"

unsigned char net_data[1201];
unsigned net_length;
static int result,overlay,aborted,running;
static unsigned op, studio;
void music_open(void) { assert(overlay && !running); ++studio; }
static char opened[256];
int net_file_request(unsigned type,unsigned n) {
    assert(!op && n<=1200);
    if (!link_status) return 0;
    op=type; net_length=n; result=0; return 1;
}
void net_file_abort(void) { ++aborted; op=0; }
int net_file_result(void) { return result; }
int net_busy(void) { return op!=0; }
int net_ready(void) { return 0; }
unsigned net_session(void) { return link_status?42:0; }
const char *fs_cwd(void) { return "/"; }
unsigned fs_request_path(const char *s,unsigned i) { return put(i,s); }
int fs_busy(void) { return running==1; }
int fs_command(const char *cmd,const char *p) {
    assert(!strcmp(cmd,"edit") && !overlay);
    copy(opened,p); running=1; return 1;
}
int media_command(const char *cmd,const char *p) {
    assert(!overlay);
    copy(opened,p); running=!strcmp(cmd,"play")?2:3; return 1;
}
int media_active(void) { return running==2 || running==3; }
int ask_busy(void) { return 0; }
int devices_active(void) { return running==4; }
int perf_active(void) { return running==5; }
int trace_active(void) { return running==6; }
int devices_command(const char *a,const char *b) { (void)a; (void)b; running=4; return 1; }
void perf_open(void) { running=5; }
static const char *error="";
void trace_latest(void) { running=6; }
const char *media_error(void) { return error; }
const char *fs_open_error(void) { return error; }
int perf_key(unsigned e) { (void)e; return 0; }
int trace_key(unsigned e) { (void)e; return 0; }
int devices_key(unsigned e) { (void)e; return 0; }
int media_key(unsigned e) { (void)e; return 0; }
int fs_key(unsigned e) { (void)e; return 0; }
void term_print(const char *s,enum text_style style) { (void)s; (void)style; }
void term_newline(void) {}
void term_prompt(void) {}
void term_overlay(int open) { assert(overlay!=open); overlay=open; }

static void key(unsigned e) { assert(desktop_key(e)); }
static void type(const char *s) { while (*s) key(*s++); }
static void reply(unsigned code,const char *bytes,unsigned size) {
    assert(op==code);
    op=0; result=1; net_length=size;
    memcpy(net_data,bytes,size); net_data[size]=0;
    desktop_poll();
}
static void listing(void) {
    const char page[]="\0\0\0\4/\nnotes/\na b.txt\nx.JPG\nz.gif";
    reply(DIRECTORY,page,sizeof page-1);
    assert(count==4 && types[0]==FOLDER && types[2]==IMAGE && types[3]==VIDEO);
}
static void check(unsigned code,const char *s,unsigned n) {
    assert(op==code && net_length==n && !memcmp(net_data,s,n));
}
int main(void) {
    link_status=0;
    desktop_open(0,"");
    key('w'); assert(cursor&VGA_PAUSE_BG);
    key('g'); assert((cursor&(VGA_PAUSE_BG|VGA_REACTION))==(VGA_PAUSE_BG|VGA_REACTION));
    key('w'); assert(!(cursor&(VGA_PAUSE_BG|VGA_REACTION)));
    key(CTRL|'g'); assert(!(cursor&VGA_REACTION));
    key('a'); assert(studio==1);
    key(SHIFT|'\t'); assert(app==7);
    key('\r'); assert(screen==GARDEN && overlay && !(cursor&VGA_MASCOT));
    memset(tiles,0,sizeof tiles);
    tiles[0]=tiles[1]=tiles[2]=tiles[3]=1;
    assert(slide(8) && score==8 && tiles[0]==2 && tiles[1]==2 && !tiles[2] && !tiles[3]);
    assert(slide(16) && score==16 && tiles[3]==3);
    assert(!slide(2) && slide(4) && tiles[15]==3 && slide(2) && tiles[3]==3);
    unsigned before=seed;
    pad=16; desktop_poll(); assert(seed==before);
    pad=0; desktop_poll(); pad=8; desktop_poll();
    assert(seed!=before && tiles[0]==3);
    before=seed; desktop_poll(); assert(seed==before);
    for (int i=0;i<16;++i) tiles[i]=1+((i+i/4)&1);
    assert(blocked()); tiles[0]=tiles[1]; assert(!blocked());
    // Last space fills with 2 or 4. Neither can merge with its neighbours.
    for (int i=0;i<16;++i) tiles[i]=3+((i+i/4)&1);
    tiles[0]=tiles[1]=1; tiles[2]=5; tiles[3]=6;
    pad=0; desktop_poll(); pad=8; desktop_poll();
    assert(ended && blocked() && peak<11);
    key('r'); assert(!ended && !score);
    memset(tiles,0,sizeof tiles); tiles[0]=tiles[3]=10;
    pad=0; desktop_poll(); pad=8; desktop_poll();
    assert(ended && peak==11 && tiles[0]==11);
    pad=0; desktop_poll(); pad=1; desktop_poll();
    assert(!ended && score==0 && peak<=2);
    pad=0; desktop_poll(); key(ESC); assert(app==7 && (cursor&VGA_MASCOT));
    key(UP); assert(app==6);
    key('\r'); assert(studio==2 && overlay);
    key('\t'); assert(app==7);
    key('\t'); assert(app==0);
    key('8'); assert(screen==GARDEN); key('r'); key(ESC);
    key(RIGHT); assert(app==2);
    puts("PASS Tile Garden: 4 directions, single merges, score, hold, end, restart and desktop");
    key('7'); assert(studio==3);
    key(CTRL|'f'); assert(screen==HOME_SCREEN);
    key(CTRL|'t');
    assert(screen==HOME_SCREEN && overlay && (cursor&VGA_MASCOT));
    key('f'); assert(!op && screen==FILES);
    key(ESC);
    for (int i=3;i<=6;++i) {
        key('0'+i); assert(!overlay && running);
        running=0; desktop_poll(); assert(overlay);
    }
    link_status=3; key('f');
    check(DIRECTORY,"\0\0\0\0/",5); listing();
    key(CTRL|'n'); key(CTRL|'d'); key(CTRL|'f');
    assert(!op && !dialog);
    key(DOWN); key(CTRL|'c'); key(CTRL|'v'); key(CTRL|'a'); type("dup.txt\r");
    check(COPY,"/a b.txt\0/dup.txt",17);
    key(ESC); assert(op==COPY);
    reply(COPY,"OK",2); listing();
    key('r'); key(CTRL|'a'); type("b.txt\r");
    check(MOVE,"/a b.txt\0/b.txt",15);
    reply(MOVE,"OK",2); listing();
    assert(!clip[0]);
    key(DOWN); key(CTRL|'c'); key(UP);
    key(DELETE_KEY); check(REMOVE,"/a b.txt",8);
    reply(REMOVE,"abcd/a b.txt",12); key('n'); assert(!op && aborted==1);
    key(DELETE_KEY); reply(REMOVE,"abcd/a b.txt",12); key('y');
    check(DELETE_FILE,"abcd",4); reply(DELETE_FILE,"OK",2); listing();
    assert(!strcmp(clip,"/x.JPG"));
    key('d'); type("work\r"); check(MKDIR,"/work",5); reply(MKDIR,"/work",5); listing();
    key('n'); type("new.txt\r"); assert(running==1 && !strcmp(opened,"/new.txt"));
    running=0; desktop_poll(); listing();
    key(DOWN); key('\r'); assert(running==3 && !strcmp(opened,"/x.JPG"));
    running=0; desktop_poll(); listing();
    key(END); key('\r'); assert(running==2 && !strcmp(opened,"/z.gif"));
    running=0; desktop_poll(); listing();
    key(CTRL|'x'); key(HOME); key('\r'); check(DIRECTORY,"\0\0\0\0/notes",10);
    reply(DIRECTORY,"\0\0\0\0/notes\n",11);
    assert(!count && !strcmp(dir,"/notes"));
    key(CTRL|'v'); key('\r'); check(MOVE,"/z.gif\0/notes/z.gif",19);
    reply(MOVE,"OK",2);
    assert(!clip[0]);
    reply(DIRECTORY,"bad",3); assert(!count && !strcmp(dir,"/notes"));
    key(ESC); key(ESC); assert(!desktop_active() && !overlay);
    desktop_open(1,"/notes");
    const char many[]="\0\0\0\17/notes\na\nb\nc\nd\ne\nf\ng\nh\ni\nj\nk\nl\nm\nn";
    reply(DIRECTORY,many,sizeof many-1);
    key(KEY_PAGE_DOWN); check(DIRECTORY,"\0\0\0\16/notes",10);
    reply(DIRECTORY,"\0\0\0\17/notes\nz",12);
    assert(start==14 && !strcmp(names[0],"z") && !(cursor&VGA_MASCOT));
    key(UP); reply(DIRECTORY,many,sizeof many-1);
    assert(start==0 && selected==13 && !strcmp(names[selected],"n"));
    key('3'); reply(DIRECTORY,"\0\0\0\2/media\nx.png\ny.jpg",22);
    assert(selected==0 && !strcmp(dir,"/media"));
    key('\r'); assert(running==3);
    running=0; error="Decode timeout"; desktop_poll();
    assert(overlay && !op && (TEXT_CELLS[22*128+4]&255)=='D');
    key('e'); assert(running==1);
    running=0; error="ASCII text only"; desktop_poll();
    assert(overlay && !op && (TEXT_CELLS[22*128+4]&255)=='A');
    key(ESC); assert(!overlay);
    desktop_open(0,"");
    key('3'); assert(running==5 && !overlay);
    running=0; op=2; desktop_poll();
    assert(!desktop_active() && !overlay); // allow shell cancellation during a network test
    puts("PASS M13 desktop launcher, paged files, editor, media, clipboard and delete confirmation");
}
