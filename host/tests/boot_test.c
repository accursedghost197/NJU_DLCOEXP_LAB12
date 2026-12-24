#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "../../firmware/mmio.h"
#define BOOT_TEST
#undef MILLIS
static unsigned MILLIS, MODE, RESULT_CODE, OUTPUT_COUNT, TEXT_SIZE;
static unsigned CODE[8192], DATA[8192], out[1024];
#define OUTPUT(i) out[i]
static void command(unsigned n) {
    if (n==2) assert(MODE==1 && TEXT_SIZE);
    if (n==3) assert(MODE==2);
    MODE=n;
}
#define COMMAND(n) command(n)
#include "../../firmware/boot.c"

unsigned char net_data[1201];
unsigned net_length;
static unsigned session, kind, cancelled;
static int result;
static char response[256];
int net_busy(void) { return 0; }
int fs_busy(void) { return 0; }
int ask_busy(void) { return 0; }
unsigned net_session(void) { return session; }
int net_file_request(unsigned n,unsigned length) {
    net_length=length;
    result=0;
    kind=n;
    return session!=0;
}
int net_file_result(void) { return result; }
void net_file_abort(void) { kind=0; ++cancelled; }
void term_notice(const char *s) { (void)s; }
void term_finish(int keep) { (void)keep; response[0]=0; }
void term_prompt(void) {}
void term_put(char c,enum text_style s) { (void)s; strncat(response,&c,1); }
void term_newline(void) { term_put('\n',NORMAL); }
void term_print(const char *s,enum text_style style) { (void)style; strcat(response,s); }
void term_unsigned(uint32_t n) { sprintf(response+strlen(response),"%u",n); }

static unsigned crc(const unsigned char *b,unsigned n) {
    unsigned c=~0u;
    for (unsigned i=0;i<n;++i) c=crc_byte(c,b[i]);
    return ~c;
}
static unsigned char bytes[1028];
static void header(void) {
    net_length=44;
    put(0,0x4c313241); put(4,0x01010000); put(8,77); put(12,0x10000);
    put(16,sizeof bytes); put(20,4); put(24,4); put(28,100);
    put(32,crc(bytes,sizeof bytes)); put(36,crc(bytes,4));
    put(40,crc(net_data,40));
}
static void reply(unsigned length) {
    net_length=length;
    result=1;
    boot_poll();
}
static void load(void) {
    assert(boot_command("load","demo"));
    assert(kind==MANIFEST && !MODE);
    header();
    reply(44);
    assert(kind==CHUNK && MODE==1 && TEXT_SIZE==1028);
}
int main(void) {
    assert(crc((const unsigned char *)"123456789",9)==0xcbf43926);
    for (unsigned i=0;i<sizeof bytes;++i) bytes[i]=i;
    unsigned bad[][2]={{0,0},{4,0x01020000},{8,0},{12,0x10004},{16,32772},
        {16,1027},{20,28676},{24,0},{28,0xfffffffc},{28,28672}};
    for (unsigned i=0;i<sizeof bad/sizeof *bad;i++) {
        header();
        put(bad[i][0],bad[i][1]);
        put(40,crc(net_data,40));
        assert(!manifest());
    }
    header(); net_data[40]^=1; assert(!manifest());
    MODE=8;
    MILLIS=0xffffff00;
    boot_init();
    MILLIS+=4999; boot_poll(); assert(state==WAIT_LINK);
    ++MILLIS; boot_poll(); assert(!state && !MODE && strstr(response,"timeout"));
    session=42;
    load();
    put(8,0xfffffffc); reply(1036);
    assert(!MODE && !state);
    load();
    put(0,78); reply(1036);
    assert(!MODE && !state);
    load();
    assert(boot_key(CTRL|'c') && !state && !MODE && cancelled==1);
    load();
    MILLIS+=10000; boot_poll();
    assert(!state && !MODE && cancelled==2);
    load();
    memcpy(net_data+12,bytes,1024); reply(1036);
    assert(be(8)==1024);
    CODE[0]^=1; // introduce a BRAM readback mismatch
    memcpy(net_data+12,bytes+1024,4); reply(16);
    assert(!MODE && !state);
    load();
    memcpy(net_data+12,bytes,1024); reply(1036);
    memcpy(net_data+12,bytes+1024,4); reply(16);
    assert(be(4)==1 && !be(8));
    memcpy(net_data+12,bytes,4); reply(16);
    assert(!state && MODE==2 && !memcmp(CODE,bytes,sizeof bytes));
    assert(DATA[0]==0x03020100 && DATA[8191]==0);
    session=0;
    assert(!strcmp(boot_loaded(),"demo"));
    assert(boot_command("load","../bad") && MODE==2);
    assert(!program_name("x.cpp") && !program_name("123"));
    assert(program_name("x-Y_9")==5 && !program_name("12345678901234567890123456789012"));
    assert(boot_command("run","loop") && MODE==2);
    assert(boot_command("run","demo") && MODE==3);
    assert(boot_resume && !state && !version);
    MODE=0x10;
    RESULT_CODE=0xffffffffu;
    out[0]='O'; out[1]='K'; OUTPUT_COUNT=2;
    response[0]=0;
    boot_init();
    assert(!boot_resume && !state && !version);
    assert(!strcmp(response,"OK\nExit -1\n"));
    session=42;
    assert(boot_command("netboot","demo"));
    put(0,7); reply(4);
    net_data[0]=0; reply(1);
    MILLIS+=19000; boot_poll();
    assert(state==REQUEST && kind==CHECK);
    header(); reply(44);
    assert(kind==CHUNK && deadline==MILLIS+10000);
    MILLIS+=9999; boot_poll(); assert(state==REQUEST);
    ++MILLIS; boot_poll(); assert(!state && !MODE);
    assert(boot_command("netboot","demo"));
    MILLIS+=25000; boot_poll();
    assert(!state && strstr(response,"timeout"));
    puts("PASS M6 manifest bounds, CRC32, offsets, readback, cancel, timeouts, offline run and signed exit");
}
