#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "../../firmware/mmio.h"

static union { uint16_t cell[16384]; uint32_t word[8192]; } text;
static unsigned first_screen, cursor_reg;
#undef TEXT_CELLS
#undef TEXT_WORDS
#undef VGA_CURSOR
#undef VGA_FIRST_ROW
#define TEXT_CELLS text.cell
#define TEXT_WORDS text.word
#define VGA_CURSOR cursor_reg
#define VGA_FIRST_ROW first_screen
#include "../../firmware/terminal.c"
#define WIDTH EDIT_WIDTH
#include "../../firmware/fs.c"
#undef WIDTH

unsigned char net_data[1201];
unsigned net_length;
static int outcome;
static unsigned kind;
int net_file_request(unsigned type, unsigned len) {
    assert(len<=1200);
    net_length=len;
    outcome=0;
    kind=type;
    return 1;
}
int net_file_result(void) { return outcome; }
void net_file_abort(void) { kind=0; }
static void response(const void *b,unsigned size,int status) {
    memcpy(net_data,b,size);
    net_data[size]=0;
    outcome=status;
    net_length=size;
    kind=0;
    fs_poll();
}
static void key(unsigned event) { assert(fs_key(event)); }
static void check_title(const char *s) {
    for (int i=0;s[i];i++) assert((text.cell[127*128+43+i]&255)==(unsigned)s[i]);
}
int main(void) {
    terminal_init();
    for (int i=0;i<132;i++) { term_print("history",RESULT); term_newline(); }
    term_prompt();
    assert(fs_command("cd","notes"));
    assert(kind==CD && net_length==6 && !memcmp(net_data,"/notes",6));
    response("/notes",6,1);
    assert(fs_command("new","lab-9") && kind==NEW_APP && net_length==5);
    response("Created /src/lab-9.cpp",22,1);
    assert(fs_command("src","lab-9") && kind==OPEN && net_length==14);
    assert(!memcmp(net_data,"/src/lab-9.cpp",14));
    byte starter[24]={0};
    response(starter,24,1);
    assert(editing);
    for (unsigned y=0;y<29;y++) text.cell[y*128]=text.cell[y*128+69]=0xffff;
    key('x');
    for (unsigned y=0;y<29;y++)
        assert(text.cell[y*128]==' ' && text.cell[y*128+69]==' ');
    key(CTRL|'s');
    assert(kind==BEGIN && !memcmp(net_data+22,"/src/lab-9.cpp",14));
    key(ESC); key(ESC); key(ESC);
    assert(!fs_busy());
    assert(fs_command("mkdir","more"));
    assert(kind==MKDIR && !memcmp(net_data,"/notes/more",11));
    response("/notes/more",11,1);
    assert(fs_command("ls","") && kind==LIST);
    byte page[1176]={0};
    page[3]=5; page[7]=2; page[24]='a'; page[25]='\n';
    response(page,26,1);
    assert(paused);
    key(' ');
    assert(kind==FETCH && net_length==8 && !memcmp(net_data,page,8));
    page[7]=0;
    response(page,26,1);
    assert(!paused);
    assert(fs_command("cat","file") && kind==READ);
    page[7]=1;
    response(page,26,1);
    key(ESC);
    assert(!waiting && !paused);
    unsigned saved[127][35];
    for (int i=0;i<127;i++) memcpy(saved[i],text.word+64*i,140);
    assert(fs_command("edit","x") && kind==OPEN && !memcmp(net_data,"/notes/x",8));
    memset(page,0,24);
    response(page,24,1);
    key('h'); key('i'); key('\r'); key('x');
    key(CTRL|'z'); assert(!strcmp(doc,"hi\n"));
    key(CTRL|'z'); assert(!strcmp(doc,"hi"));
    key(CTRL|'y'); key(CTRL|'y'); assert(!strcmp(doc,"hi\nx"));
    key(SHIFT|HOME); key(CTRL|'x');
    assert(!strcmp(clipboard,"x") && !strcmp(doc,"hi\n"));
    key(CTRL|'v'); key(UP); key(END); key('!');
    assert(!strcmp(doc,"hi!\nx"));
    key(CTRL|'s');
    assert(kind==BEGIN && net_data[17]==5);
    response("CONFLICT",8,-1);
    check_title("CONFLICT");
    assert(editing && dirty && !strcmp(doc,"hi!\nx"));
    key(ESC); check_title("Esc again to discard");
    key(ESC);
    assert(!editing);
    for (int i=0;i<127;i++) assert(!memcmp(saved[i],text.word+64*i,140));

    assert(fs_command("edit","x"));
    page[6]=4; page[7]=128;
    memset(page+24,'q',1152);
    response(page,1176,1);
    assert(kind==FETCH);
    page[6]=page[7]=0;
    response(page,920,1);
    key(CTRL|END); key('w'); check_title("Limit: 2048 bytes");
    assert(length==2048 && pos==2048);
    unsigned earlier=row_start(pos);
    for (unsigned i=0;i<HEIGHT && earlier;i++) earlier=row_start(earlier-1);
    key(KEY_PAGE_UP); assert(row_start(pos)==earlier);
    key(CTRL|END);
    key(CTRL|'a'); key(CTRL|'x');
    assert(length==2048);
    key(ESC); key('\b'); key('p'); key(CTRL|'s');
    assert(kind==BEGIN);
    response("abcd",4,1);
    assert(kind==DATA && net_length==1030 && net_data[4]==0);
    response("abcd",4,1);
    assert(kind==DATA && net_data[4]==4 && net_data[1029]=='p');
    response("abcd",4,1);
    assert(kind==COMMIT);
    response("1234567812345678",16,1);
    assert(!dirty && editing);
    check_title("Saved");
    key(CTRL|'z'); assert(dirty && length==2047);
    key(CTRL|'y'); assert(!dirty && length==2048);
    key(ESC);
    assert(!editing);
    fs_complete("f",0);
    assert(kind==COMPLETE && !memcmp(net_data+1,"/notes/f",8));
    response("ile\n",4,1);
    assert(!strcmp(edit.text,"ile"));
    assert(fs_command("rm","x") && kind==REMOVE);
    response("abcd/notes/x",12,1);
    key('n'); assert(!fs_busy());
    assert(fs_command("rm","x") && kind==REMOVE);
    response("abcd/notes/x",12,1);
    key('y'); assert(kind==DELETE_FILE && net_length==4);
    response("Removed",7,1);
    assert(fs_command("edit","x"));
    response("DENIED",6,-1);
    assert(!strcmp(fs_open_error(),"DENIED"));
    assert(fs_command("edit","y") && !*fs_open_error());
    key(ESC);
    puts("PASS filesystem client: editor, undo, save, completion and delete confirmation");
}
