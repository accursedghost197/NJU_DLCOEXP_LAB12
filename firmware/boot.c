#include "boot.h"
#include "program.h"
#include "ask.h"
#include "fs.h"
#include "mmio.h"
#include "net.h"
#include "terminal.h"

#ifndef BOOT_TEST
#define MODE REG32(0x00600000)
#define RESULT_CODE REG32(0x00600008)
#define OUTPUT_COUNT REG32(0x0060000c)
#define TEXT_SIZE REG32(0x00600010)
#define OUTPUT(i) REG32(0x00601000+4*(i))
#define CODE ((volatile unsigned *)0x00610000)
#define DATA ((volatile unsigned *)0x00110000)
#define COMMAND(n) (MODE=(n))
#endif

enum { BUILD=64, CHECK, MANIFEST, CHUNK, BOOT };
enum { IDLE, WAIT_LINK, POLLING, REQUEST };
enum { BUILD_MS=25000, LOAD_MS=10000 };
static unsigned state, operation, pending, deadline, next_poll, ticket;
static unsigned size[2], sum[2], version, section, offset;
static char target[32];
volatile unsigned boot_resume;

static int equal_name(const char *a,const char *b) {
    while (*a && *a==*b) { ++a; ++b; }
    return *a==*b;
}
static unsigned be(unsigned i) {
    unsigned char *p=net_data+i;
    return (unsigned)p[0]<<24 | (unsigned)p[1]<<16 | p[2]<<8 | p[3];
}
static void put(unsigned i,unsigned n) {
    net_data[i]=n>>24; net_data[i+1]=n>>16; net_data[i+2]=n>>8; net_data[i+3]=n;
}
static unsigned crc_byte(unsigned crc,unsigned byte) {
    crc^=byte&255;
    for (int i=0;i<8;++i) crc=(crc>>1)^((crc&1)?0xedb88320u:0);
    return crc;
}
static int manifest(void) {
    if (net_length!=44 || be(0)!=0x4c313241 || be(4)!=0x01010000 ||
        !be(8) || be(12)!=0x10000) return 0;
    unsigned crc=~0u;
    for (unsigned i=0;i<40;++i) crc=crc_byte(crc,net_data[i]);
    if (~crc!=be(40)) return 0;
    unsigned text=be(16), data=be(20), bss=be(28);
    if (!text || text>32768 || !data || data>28672 || bss>28672-data ||
        be(24)!=data || ((text|data|bss)&3)) return 0;
    version=be(8);
    size[0]=text; size[1]=data;
    sum[0]=be(32); sum[1]=be(36);
    return 1;
}
static void report(const char *message,int error) {
    if (error) { COMMAND(0); version=0; }
    state=IDLE;
    term_notice("");
    term_finish(0);
    term_print(message,error ? ERROR_TEXT:RESULT);
    if (!error) { term_print("  image ",RESULT); term_unsigned(version); }
    term_newline();
    term_prompt();
}
static void send(unsigned type,unsigned length) {
    if (!net_file_request(type,length)) { report("Boot offline",1); return; }
    pending=type;
    state=REQUEST;
}
static int begin(void) {
    unsigned n=0;
    while (target[n]) { net_data[n]=target[n]; ++n; }
    if (!net_file_request(operation,n)) return 0;
    deadline=MILLIS+(operation==MANIFEST ? LOAD_MS:BUILD_MS);
    term_notice(operation==MANIFEST ? "Loading... Esc cancels":"Building... Esc cancels");
    pending=operation;
    state=REQUEST;
    return 1;
}
static void start(void) {
    // netboot has an asynchronous loading prompt. Synchronous run already
    // advanced to the empty output row when Enter committed the command.
    if (state!=IDLE) { term_notice(""); term_finish(0); }
    state=IDLE;
    version=0;
    boot_resume=1;
    COMMAND(3);
}
static void fetch(void) {
    put(0,version); put(4,section); put(8,offset);
    send(CHUNK,12);
}
// Read back the actual BRAM, including byte order, before enabling fetch.
static int accept_chunk(void) {
    unsigned n=size[section]-offset;
    if (n>1024) n=1024;
    if (net_length!=n+12 || be(0)!=version || be(4)!=section || be(8)!=offset) return 0;
    volatile unsigned *dest=section ? DATA:CODE;
    for (unsigned i=12;i<n+12;i+=4) {
        const unsigned char *b=net_data+i;
        dest[offset>>2]=b[0] | b[1]<<8 | (unsigned)b[2]<<16 | (unsigned)b[3]<<24;
        offset+=4;
    }
    if (offset<size[section]) { fetch(); return 1; }
    unsigned crc=~0u;
    for (unsigned i=0;i<offset;i+=4) {
        unsigned w=dest[i>>2];
        for (int j=0;j<4;++j) { crc=crc_byte(crc,w); w>>=8; }
    }
    if (~crc!=sum[section]) return 0;
    if (!section) { section=1; offset=0; fetch(); return 1; }
    COMMAND(2);
    if (!(MODE&2)) return 0;
    if (operation==BOOT) start();
    else report("Loaded, CRC OK",0);
    return 1;
}
void boot_poll(void) {
    if (!state) return;
    unsigned now=MILLIS;
    if ((int32_t)(now-deadline)>=0) {
        if (state!=WAIT_LINK) net_file_abort();
        report("Boot timeout",1);
        return;
    }
    if (state==WAIT_LINK) {
        if (net_session() && !begin()) report("Boot offline",1);
        return;
    }
    if (state==POLLING) {
        if ((int32_t)(now-next_poll)>=0) { put(0,ticket); send(CHECK,4); }
        return;
    }
    int result=net_file_result();
    if (!result) return;
    if (result<0) { report((const char *)net_data,1); return; }
    if (pending==BUILD || pending==BOOT) {
        if (net_length!=4) { report("Bad build ticket",1); return; }
        ticket=be(0);
        send(CHECK,4);
    } else if (pending==CHECK && net_length==1 && !net_data[0]) {
        state=POLLING;
        next_poll=now+150;
    } else if (pending==CHUNK) {
        if (!accept_chunk()) report("Image offset or CRC error",1);
    } else if (!manifest()) report("Bad RV32I image",1);
    else if (operation==BUILD) report("Built",0);
    else {
        // BOOT may have spent most of its first deadline compiling in WSL.
        if (operation==BOOT) deadline=now+LOAD_MS;
        COMMAND(1);
        TEXT_SIZE=size[0];
        for (unsigned i=0;i<8192;++i) DATA[i]=0;
        section=offset=0;
        term_notice("Loading... Esc cancels");
        fetch();
    }
}
int boot_key(unsigned event) {
    if (!state) return 0;
    unsigned k=event&255;
    if (k==ESC || ((event&CTRL) && (k|32)=='c')) {
        if (state!=WAIT_LINK) net_file_abort();
        report("Boot cancelled",1);
    }
    return 1;
}
const char *boot_loaded(void) {
    return (MODE&2) && version ? target:0;
}
int boot_command(const char *cmd,const char *arg) {
    unsigned type;
    if (equal_name(cmd,"build")) type=BUILD;
    else if (equal_name(cmd,"load")) type=MANIFEST;
    else if (equal_name(cmd,"netboot")) type=BOOT;
    else if (equal_name(cmd,"run")) type=0;
    else return 0;
    unsigned n=program_name(arg);
    if (state || ask_busy() || fs_busy() || net_busy()) term_print("Busy",ERROR_TEXT);
    else if (!n) term_print("Invalid target name",ERROR_TEXT);
    else if (!type) {
        if ((MODE&2) && version && equal_name(arg,target)) { start(); return 1; }
        term_print("Load this target first",ERROR_TEXT);
    } else {
        COMMAND(0);
        version=0;
        for (unsigned i=0;i<=n;++i) target[i]=arg[i];
        operation=type;
        if (begin()) return 1;
        term_print("Boot offline",ERROR_TEXT);
    }
    term_newline();
    return 1;
}
void boot_init(void) {
    unsigned status=MODE, reason=(status>>4)&15;
    boot_resume=0;
    COMMAND(0); // consume the cold-boot request exactly once
    if (reason) {
        unsigned n=OUTPUT_COUNT;
        for (unsigned i=0;i<(n&2047);++i) {
            unsigned c=OUTPUT(i);
            if (c=='\n') term_newline();
            else if (c>=32 && c<=126) term_put(c,RESULT);
        }
        if ((n&2047) && OUTPUT((n&2047)-1)!='\n') term_newline();
        if (n>>31) { term_print("[Output truncated]",ERROR_TEXT); term_newline(); }
        if (reason==1) {
            unsigned code=RESULT_CODE;
            term_print("Exit ",RESULT);
            if (code>>31) { term_put('-',RESULT); code=0-code; }
            term_unsigned(code);
        } else term_print(reason==2 ? "App watchdog" : reason==3 ?
                          "App fetch fault":"App memory fault",ERROR_TEXT);
        term_newline();
    } else if (status&8) {
        target[0]='d'; target[1]='e'; target[2]='m'; target[3]='o'; target[4]=0;
        state=WAIT_LINK;
        operation=BOOT;
        deadline=MILLIS+5000;
        term_notice("Netboot... Esc cancels");
    }
}
