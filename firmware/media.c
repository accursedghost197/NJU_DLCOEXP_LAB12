#include "media.h"
#include "fs.h"
#include "net.h"
#include "terminal.h"
#include "mmio.h"

#ifndef MEDIA_TEST
#define LINK_STATUS REG32(0x00500000)
#define CONTROL REG32(0x00500024)
#define SESSION REG32(0x00500028)
#define ARM REG32(0x0050002c)
#define STATE REG32(0x00500030)
#define SHOWN REG32(0x00500034)
#define REJECTED REG32(0x00500038)
#endif

enum { START=32, READY=33, HOLD=34, SENT=1, END_STREAM=2 };
enum { OFF, BARS, STILL, VIDEO };
static unsigned mode, waiting, token, frame, due, heartbeat, sent_at;
static unsigned skipped, lost, retries, started, elapsed, pause_time;
static unsigned progress,quality;
enum { DDR=8, FULL=16, WALL=32, CLIP=128 };
#ifndef MEDIA_TEST
#define RECEIVED(i) REG32(0x00500080u+4*(i))
#else
static unsigned received[15];
#define RECEIVED(i) received[i]
#endif
static int receiving, paused, host_paused, requested_pause, timed;

static int same(const char *a,const char *b) {
    while (*a && *a==*b) { ++a; ++b; }
    return *a==*b;
}
static unsigned get32(const unsigned char *b) {
    return ((unsigned)b[0]<<24)|((unsigned)b[1]<<16)|(b[2]<<8)|b[3];
}
static void put32(unsigned char *b,unsigned v) {
    b[0]=v>>24; b[1]=v>>16; b[2]=v>>8; b[3]=v;
}

static char last_error[63];
const char *media_error(void) { return last_error; }
static void stop(const char *why) {
    unsigned i=0;
    while (i+1<sizeof last_error && why[i]) { last_error[i]=why[i]; ++i; }
    last_error[i]=0;
    CONTROL=0;
    if (mode!=BARS) {
        if (timed) elapsed=(paused ? pause_time:MILLIS)-started;
        net_file_abort();
    }
    waiting=mode=0;
    term_notice(why);
}

int media_active(void) { return mode!=OFF; }
int media_command(const char *cmd,const char *arg) {
    unsigned fps;
    if (same(cmd,"bars")) {
        if (fs_busy()) { term_print("Busy",ERROR_TEXT); term_newline(); return 1; }
        mode=BARS;
        CONTROL=2;
        return 1;
    }
    unsigned hw=CONTROL;
    if (same(cmd,"ddr")) {
        term_print(hw>>31 ? ((hw>>30)&1 ? "DDR2 fault" : "DDR2 ready") : "DDR2 unavailable",RESULT);
        if ((hw>>6)&511) { term_print("  Animation frames ",RESULT); term_unsigned((hw>>6)&511); }
        if (hw&(1u<<29)) term_print("  Wallpaper loaded",RESULT);
        term_newline();
        return 1;
    }
    quality=(hw>>31) ? DDR : 0;
    if (same(cmd,"anim")) {
        if (same(arg,"off")) { CONTROL=512; return 1; }
        if (!quality) { term_print("DDR2 not ready",ERROR_TEXT); term_newline(); return 1; }
        quality|=CLIP;
        fps=10;
    } else if (same(cmd,"wall")) {
        if (same(arg,"off")) { CONTROL=64; return 1; }
        if (!quality) { term_print("DDR2 not ready",ERROR_TEXT); term_newline(); return 1; }
        quality|=WALL|FULL;
        fps=0;
    } else if (same(cmd,"view")) {
        fps=0;
        if (quality) quality|=FULL;
    }
    else if (same(cmd,"play")) {
        fps=20;
        if (arg[0]=='h' && arg[1]=='d' && arg[2]==' ') {
            if (quality) quality|=FULL;
            fps=10; arg+=3;
        }
        if (*arg>='1' && *arg<='3' && arg[1]=='0' && arg[2]==' ') {
            fps=*arg=='1' ? 10:*arg=='3' ? 30:20;
            arg+=3;
        }
    } else return 0;
    if (fs_busy()) { term_print("Busy",ERROR_TEXT); term_newline(); return 1; }
    unsigned n=fs_request_path(arg,1);
    if (!n) {
        term_print(quality&CLIP ? "Usage: anim file.gif" : fps ? "Usage: play [10|20|30] file":"Usage: view file",ERROR_TEXT);
        term_newline();
        return 1;
    }
    net_data[0]=fps|(quality&CLIP ? 192 : quality&FULL ? 128 : quality ? 64 : 0);
    if (!net_file_request(START,n)) {
        term_print("Offline or busy",ERROR_TEXT);
        term_newline();
        return 1;
    }
    last_error[0]=0;
    mode=fps ? VIDEO:STILL;
    waiting=START;
    token=receiving=paused=host_paused=timed=0;
    term_notice(quality&CLIP ? "Caching animation... Esc cancels" : "Loading... Esc cancels");
    return 1;
}

int media_key(unsigned event) {
    if (!mode) return 0;
    unsigned k=event&255;
    if (k==ESC || ((event&CTRL) && (k|32)=='c')) stop("");
    else if (mode==VIDEO && k==' ' && token) {
        unsigned now=MILLIS;
        paused=!paused;
        if (paused) pause_time=now;
        else {
            unsigned duration=now-pause_time;
            if (timed) started+=duration;
            progress+=duration;
            due+=duration;
            sent_at+=duration;
        }
        CONTROL=quality|(paused ? 5:1);
        term_notice(paused ? "Paused":"");
    }
    return 1;
}

static void rpc(unsigned kind,unsigned size) {
    if (net_file_request(kind,size)) waiting=kind;
    else stop("Media offline");
}
static void pull(unsigned missing) {
    put32(net_data,token);
    put32(net_data+4,frame);
    if (quality && receiving) {
        unsigned n=quality&FULL ? 15 : 4;
        for (unsigned i=0;i<n;++i) put32(net_data+8+4*i,~RECEIVED(i));
        rpc(READY,8+4*n);
        return;
    }
    net_data[8]=missing>>8;
    net_data[9]=missing;
    rpc(READY,10);
}
static void arm(unsigned now) {
    ARM=frame;
    progress=now;
    due=now;
    retries=receiving=0;
}
static void response(unsigned now) {
    int result=net_file_result();
    if (!result) return;
    unsigned kind=waiting;
    waiting=0;
    if (result<0) { stop((const char *)net_data); return; }
    if (kind==START) {
        if (net_length!=4 || !(token=get32(net_data))) { stop("Bad stream"); return; }
        SESSION=net_session();
        CONTROL=quality|1;
        frame=token;
        skipped=lost=elapsed=0;
        heartbeat=now;
        arm(now);
    } else if (kind==HOLD) {
        host_paused=requested_pause;
        heartbeat=now;
    } else {
        if (net_length!=8) { stop("Bad media reply"); return; }
        if (net_data[0]==END_STREAM) {
            if (quality&CLIP) {
                CONTROL=256;
                stop("Animation ready. Desktop: G");
            } else stop("");
            return;
        }
        if (net_data[0]==SENT) {
            progress=now;
            skipped+=get32(net_data+4);
            if (!timed) { timed=1; started=paused ? pause_time:now; }
            sent_at=paused ? pause_time:now;
            receiving=1;
        } else if (!net_data[0]) {
            // WAIT byte 1 distinguishes scheduled GIF holds from decoder stalls.
            if (net_data[1]==1) progress=paused ? pause_time:now;
            unsigned delay=(net_data[2]<<8)|net_data[3];
            due=(paused ? pause_time:now)+(delay>200 ? 200:delay);
        } else {
            stop("Bad media reply");
        }
    }
}

void media_poll(void) {
    if (mode==OFF || mode==BARS) return;
    if ((LINK_STATUS&3)!=3) { stop("Link down"); return; }
    unsigned now=MILLIS;
    if (quality && (!(CONTROL>>31) || (receiving && (CONTROL&(1u<<30))))) {
        stop("DDR2 fault"); return;
    }
    if (waiting) { response(now); return; }
    unsigned state=STATE;
    int displayed=!!(state&65536);
    if (paused!=host_paused || ((paused || (mode==STILL && displayed)) && now-heartbeat>=1000)) {
        put32(net_data,token);
        net_data[4]=requested_pause=paused;
        rpc(HOLD,5);
        return;
    }
    if (paused) return;
    if (displayed) {
        if (quality&WALL) { stop("Wallpaper set. Open desktop"); return; }
        if (mode==STILL) return;
        ++frame;
        arm(now);
        return;
    }
    if (!receiving) {
        if (now-progress>=15000) { stop("Decode timeout"); return; }
        if ((int32_t)(now-due)>=0) pull(65535);
        return;
    }
    // An intact frame is owned by scanout until its vertical-blank ACK.
    unsigned missing=(~state)&65535;
    if (!missing || (state&(1u<<18))) return;
    if (quality) {
        unsigned wait=retries ? 40 : (quality&FULL ? 150 : 44);
        if (now-sent_at<wait) return;
        if (retries<(mode==STILL || (quality&CLIP) ? 6u:2u)) { ++retries; pull(0); return; }
        if (quality&CLIP) { stop("Animation timed out"); return; }
    } else if (now-sent_at < (mode==STILL ? 100u:26u)) return;
    if (mode==STILL) {
        if (++retries>5) stop("Image timed out");
        else pull(missing);
    } else {
        ++lost;
        ++frame;
        arm(now);
    }
}

unsigned media_elapsed(void) { return elapsed; }
void media_stats(void) {
    unsigned shown=SHOWN;
    term_newline();
    term_print("Frames ",RESULT); term_unsigned(shown);
    term_print("  dropped ",RESULT); term_unsigned(lost+skipped);
    term_print("  skipped by host ",RESULT); term_unsigned(skipped);
    term_newline();
    term_print("Rejected ",RESULT); term_unsigned(REJECTED);
    term_print("  active ms ",RESULT); term_unsigned(elapsed);
    // RV32I has no hardware integer divide. Show one decimal digit.
    if (elapsed && shown && shown<400000) {
        unsigned scaled=(shown<<13)+(shown<<10)+(shown<<9)+(shown<<8)+(shown<<4);
        unsigned whole=0, tenth=0;
        while (scaled>=elapsed && whole<1000) {
            scaled-=elapsed;
            if (++tenth==10) { tenth=0; ++whole; }
        }
        term_print("  fps ",RESULT); term_unsigned(whole);
        term_put('.',RESULT); term_unsigned(tenth);
    }
}
