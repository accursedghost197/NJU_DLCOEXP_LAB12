#include "perf.h"
#include "mmio.h"
#include "terminal.h"
#include "media.h"
#include "net.h"

#define RX_BYTES REG32(0x0050003c)
#define TX_BYTES REG32(0x00500040)
struct reading {
    struct sample cpu;
    unsigned ms,rx,tx;
};
static struct reading previous;
static unsigned active,frozen,started;
static unsigned dropped,errors,keys;

static void put(unsigned row,unsigned col,unsigned style,char ch) {
    TEXT_CELLS[(row<<7)+1+col]=(style<<8)|ch;
}
static void label(unsigned row,unsigned col,const char *s,unsigned style) {
    while (*s) put(row,col++,style,*s++);
}
static void status(const char *s,unsigned style) {
    for (unsigned i=1;i<67;++i) put(25,i,style,*s ? *s++:' ');
}
static void number(unsigned row,unsigned right,unsigned value,unsigned decimals) {
    for (unsigned i=0;i<10+!!decimals;++i) {
        char ch=' ';
        if (decimals && i==decimals) ch='.';
        else if (value || i<=decimals+!!decimals) {
            ch='0'+value%10;
            value/=10;
        }
        put(row,right-i,RESULT,ch);
    }
}
static void meter(unsigned row,const char *name,unsigned n,unsigned total) {
    label(row,1,name,NORMAL);
    unsigned scaled=ratio(n,total,1000);
    number(row,24,scaled,1);
    put(row,25,NORMAL,'%');
    for (unsigned i=0;i<36;++i)
        put(row,29+i,(i*1000+500<scaled*36) ? (8|PROMPT) : NORMAL,
            i*1000+500<scaled*36 ? ' ':'.');
}
static void sample(struct reading *r) {
    SNAP_A[0]=1;
    for (unsigned i=0;i<COUNTERS;++i) r->cpu.v[i]=SNAP_A[i];
    r->ms=MILLIS;
    r->rx=RX_BYTES;
    r->tx=TX_BYTES;
}
static void update(void) {
    struct reading now;
    sample(&now);
    unsigned dt=now.ms-previous.ms;
    unsigned v[COUNTERS];
    for (unsigned i=0;i<COUNTERS;++i) v[i]=now.cpu.v[i]-previous.cpu.v[i];
    unsigned link=REG32(0x00500000)&3;
    number(2,29,dt,0); number(2,63,(now.ms-started)/100,1);
    number(4,29,v[CYCLES],0); number(4,63,v[RETIRED],0);
    number(5,29,ratio(v[CYCLES],v[RETIRED],1000),3);
    number(5,63,ratio(v[RETIRED],v[CYCLES],1000),3);
    meter(7,"Retire/cycle",v[RETIRED],v[CYCLES]);
    meter(8,"Load stall",v[STALL],v[CYCLES]);
    meter(9,"Taken/branch",v[TAKEN],v[BRANCH]);
    meter(10,"Fwd/instr",v[FORWARD],v[RETIRED]);
    number(12,29,v[STALL],0); number(12,63,v[FLUSH],0);
    number(13,29,v[BRANCH],0); number(13,63,v[TAKEN],0);
    number(14,29,v[FORWARD],0); number(14,63,v[LOAD],0);
    status(net_ready() ? "Network result ready. Esc to read." :
          net_busy() ? "Network test running. Ctrl+C to cancel." :
                       "Rates include polling and display work. Try bench pipe at prompt.",NORMAL);
    label(17,18,link==3?"100M FULL   ":link&1?"UNSUPPORTED ":"DOWN        ",link==3?RESULT:ERROR_TEXT);
    number(17,63,net_session(),0);
    number(18,29,ratio(now.rx-previous.rx,dt,1000),0);
    number(18,63,ratio(now.tx-previous.tx,dt,1000),0);
    number(19,29,REG32(0x00500014)-errors,0);
    number(19,63,REG32(0x00500018)-dropped,0);
    number(22,29,KEY_DROPS-keys,0); number(22,63,TIMER_SECONDS,0);
    unsigned frames=REG32(0x00500034);
    number(23,29,frames,0); number(23,63,ratio(frames,media_elapsed(),10000),1);
    for (unsigned i=0;i<COUNTERS;++i) previous.cpu.v[i]=now.cpu.v[i];
    previous.ms=now.ms;
    previous.rx=now.rx;
    previous.tx=now.tx;
}
static void restart(void) {
    sample(&previous);
    started=previous.ms;
    errors=REG32(0x00500014);
    dropped=REG32(0x00500018);
    keys=KEY_DROPS;
    frozen=0;
    term_notice("Performance    LIVE");
}
void perf_open(void) {
    static const char *const rows[29]={
        [0]=" CPU    RV32I  /  5 stages  /  25 MHz                 500 ms poll",
        [2]=" Window (ms)                       Elapsed (s)",
        [4]=" Cycles                            Instructions",
        [5]=" CPI                               IPC",
        [12]=" Load-use stalls                   Pipeline flushes",
        [13]=" Branches                          Taken",
        [14]=" Forwarded                         Loads",
        [16]=" ETHERNET    /    MAC counters",
        [17]=" Link                              Session",
        [18]=" RX bytes/s                        TX bytes/s",
        [19]=" RX errors                         RX drops",
        [21]=" SYSTEM    /    keyboard and last playback",
        [22]=" Lost keys                         Uptime (s)",
        [23]=" Frames                            Average FPS",
        [27]=" Space  freeze / resume    R  reset    T  net test    Esc  return"
    };
    active=1;
    term_prompt();
    term_overlay(1);
    restart();
    for (unsigned r=0;r<29;++r) {
        for (unsigned i=0;i<35;++i) TEXT_WORDS[(r<<6)+i]=0x00200020;
        if (rows[r]) label(r,0,rows[r],r==0 || r==16 || r==21 || r==27 ? PROMPT:NORMAL);
    }
    update();
    VGA_CURSOR=VGA_ENABLED|VGA_HIDE_CURSOR;
}
int perf_active(void) { return active; }
int perf_key(unsigned key) {
    if (!active) return 0;
    unsigned ch=key&255;
    if (ch==ESC || ((key&CTRL) && (ch|32)=='c')) {
        if (ch!=ESC) net_cancel();
        active=0;
        term_overlay(0);
    } else if (ch==' ') {
        frozen=!frozen;
        if (!frozen) sample(&previous);
        term_notice(frozen?"Performance    PAUSED":"Performance    LIVE");
    } else if ((ch|32)=='r') restart();
    else if ((ch|32)=='t' && !frozen) {
        if (net_begin_test(1000)) status("Network test running. Ctrl+C to cancel.",NORMAL);
        else if (!net_busy()) status("Network test needs a 100 Mbps full duplex link.",ERROR_TEXT);
    }
    return 1;
}
void perf_poll(void) {
    if (active && !frozen && MILLIS-previous.ms>=500) update();
}
