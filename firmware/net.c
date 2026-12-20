// One outstanding L12N request. The MAC owns the packet slots between
// START and TX idle, and until RX_READY. Only POP hands RX back.
#include "mmio.h"
#include "net.h"
#include "terminal.h"

#ifndef NET_TEST
#define STATUS REG32(0x00500000)
#define MEDIA_RX ((volatile const uint8_t *)0x00503000)
#define MEDIA_POP REG32(0x00500020)
#define RX_LEN REG32(0x00500004)
#define RX_POP REG32(0x00500008)
#define TX_LEN REG32(0x0050000c)
#define TX_START REG32(0x00500010)
#define BAD REG32(0x00500014)
#define DROPS REG32(0x00500018)
#define RX ((volatile const uint8_t *)0x00501000)
#define TX ((volatile uint8_t *)0x00502000)
#endif

enum { LINK=1, FULL100=2, READY=4, BUSY=8, PORT=4012,
       HELLO=1, ECHO=2, STATUS_REQ=3, CANCEL=4, TEST=5 };
typedef uint8_t byte;
static const byte local[] = {2,18,0,0,0,2}, broadcast[] = {255,255,255,255,255,255};
static const byte ips[] = {192,168,77,2,192,168,77,1};
static byte peer[6], frame[14+20+8+24+1200];
static char payload[128];
unsigned char net_data[1201];
unsigned net_length;
static int file_result;
enum { FILE_RPC=16 };
static unsigned known, reply_arp, session, id, pending, sent, retries, since;
static unsigned candidate, cancel_id;
static unsigned media_seen;
static unsigned task, bytes, malformed, stale, was_up, next_hello;
static unsigned target, requested, done, first_ok, retried, minimum, maximum, total;
static const char *message;
static unsigned report;

static void write16(byte *p, unsigned v) { p[0]=v>>8; p[1]=v; }
static unsigned read16(const byte *p) { return (p[0]<<8)|p[1]; }
static void write32(byte *p, unsigned v) { write16(p,v>>16); write16(p+2,v); }
static unsigned read32(const byte *p) { return (read16(p)<<16)|read16(p+2); }

static void copy(byte *out, const byte *in, unsigned n) {
    while (n--) *out++=*in++;
}
static int same(const byte *a, const byte *b, unsigned n) {
    while (n--) if (*a++!=*b++) return 0;
    return 1;
}
static unsigned checksum(const byte *p, unsigned length, unsigned sum) {
    while (length>=2) { sum+=read16(p); p+=2; length-=2; }
    if (length) sum+=*p<<8;
    while (sum>>16) sum=(sum&65535)+(sum>>16);
    return ~sum & 65535;
}
static unsigned pseudo(unsigned length) {
    return 17+length+read16(ips)+read16(ips+2)+read16(ips+4)+read16(ips+6);
}
static void send_frame(unsigned n) {
    for (unsigned i=0;i<n;++i) TX[i]=frame[i];
    TX_LEN=n;
    TX_START=1;
}
static void ethernet(const byte *dst, unsigned type) {
    copy(frame,dst,6);
    copy(frame+6,local,6);
    write16(frame+12,type);
}
static void arp(int answer) {
    ethernet(answer ? peer:broadcast,0x806);
    write32(frame+14,0x00010800);
    write32(frame+18,answer ? 0x06040002:0x06040001);
    copy(frame+22,local,6);
    copy(frame+28,ips,4);
    for (unsigned i=0;i<6;++i) frame[32+i]=answer ? peer[i]:0;
    copy(frame+38,ips+4,4);
    send_frame(42);
}
static void transmit(void) {
    byte *ip=frame+14, *udp=ip+20, *h=udp+8;
    unsigned n=pending>=FILE_RPC ? net_length : pending==ECHO ? bytes : pending==CANCEL ? 4:0;
    unsigned ulen=n+32;
    ethernet(peer,0x800);
    write16(ip,0x4500); write16(ip+2,20+ulen);
    write16(ip+4,id); write16(ip+6,0x4000);
    write32(ip+8,0x40110000);
    copy(ip+12,ips,8);
    write16(ip+10,checksum(ip,20,0));
    write16(udp,PORT); write16(udp+2,PORT);
    write16(udp+4,ulen); write16(udp+6,0);
    write32(h,0x4c31324e);
    h[4]=1; h[5]=pending;
    write16(h+6,1); write32(h+8,candidate ? candidate:session); write32(h+12,id);
    write32(h+16,1); write16(h+20,n); write16(h+22,0);
    if (pending==CANCEL) write32(h+24,cancel_id);
    else copy(h+24,pending>=FILE_RPC ? net_data:(const byte *)payload,n);
    unsigned c=checksum(udp,ulen,pseudo(ulen));
    write16(udp+6,c ? c:65535);
    send_frame(34+ulen);
}

static void request(unsigned kind) {
    if (kind==CANCEL) cancel_id=id;
    if (!++id) ++id;
    pending=kind;
    sent=retries=0;
}
static void finish(const char *s) {
    if (task>=FILE_RPC) {
        unsigned i=0;
        while (s[i] && i<1200) { net_data[i]=(byte)s[i]; ++i; }
        net_data[i]=0;
        net_length=i;
        file_result=-1;
        task=pending=0;
        return;
    }
    message=s;
    report=task;
    task=pending=0;
}
static void result(int success) {
    unsigned elapsed=MILLIS-since;
    if (success) {
        if (!retries) ++first_ok;
        if (elapsed<minimum) minimum=elapsed;
        if (elapsed>maximum) maximum=elapsed;
        total+=elapsed;
        ++done;
    }
    if (task==TEST && --target) request(ECHO);
    else finish(task==TEST ? "Echo test" : success ? "Echo: ":"Timeout");
}

static void receive(unsigned n) {
    if (n<42) { ++malformed; return; }
    // Control responses fit in frame[]. Media is routed by the MAC.
    for (unsigned i=0;i<n && i<sizeof frame;++i) frame[i]=RX[i];
    unsigned type=read16(frame+12);
    int unicast=same(frame,local,6);
    if (type==0x806 && (unicast || same(frame,broadcast,6))) {
        unsigned op=read16(frame+20);
        if (read32(frame+14)!=0x00010800 || read16(frame+18)!=0x0604 ||
            !same(frame+6,frame+22,6) || !same(frame+28,ips+4,4) ||
            !same(frame+38,ips,4) || (frame[6]&1) ||
            (op!=1 && !(op==2 && unicast && same(frame+32,local,6)))) return;
        copy(peer,frame+6,6);
        if (!known && pending==HELLO) sent=retries=0;
        known=1;
        if (op==1) reply_arp=1;
        return;
    }
    if (!unicast || type!=0x800 || !known || !same(peer,frame+6,6)) return;
    byte *ip=frame+14, *udp=ip+20, *h=udp+8;
    unsigned ulen=read16(udp+4);
    if (ip[9]!=17 || read16(udp+2)!=PORT) return;
    if (n<66 || n>sizeof frame || ip[0]!=0x45 || !ip[8] ||
        (read16(ip+6)&0xbfff) || !same(ip+12,ips+4,4) || !same(ip+16,ips,4) ||
        read16(ip+2)!=n-14 || ulen!=n-34 || read16(udp)!=PORT ||
        checksum(ip,20,0) || !read16(udp+6) || checksum(udp,ulen,pseudo(ulen)) ||
        read32(h)!=0x4c31324e || h[4]!=1 || (read16(h+6)!=2 && read16(h+6)!=6) ||
        read32(h+16)!=1 || read16(h+20)!=n-66 || read16(h+22)) {
        ++malformed; return;
    }
    unsigned sid=read32(h+8);
    if (!pending || !sent || read32(h+12)!=id || h[5]!=pending ||
        !sid || (pending!=HELLO && sid!=(candidate ? candidate:session))) { ++stale; return; }
    if (pending>=FILE_RPC) {
        net_length=n-66;
        copy(net_data,h+24,net_length);
        net_data[net_length]=0;
        file_result=(h[7]&4) ? -1:1;
        pending=task=0;
        return;
    }
    if (pending==CANCEL && !task) { pending=0; return; }
    if (h[7]&4) { finish("Host error"); candidate=session=0; return; }
    if (pending==HELLO) {
        // Echo the host's challenge before publishing the new session.
        candidate=sid;
        request(STATUS_REQ);
    } else if (candidate) {
        pending=0;
        candidate=0;
        session=sid;
        if (task==HELLO) finish("Connected");
        else if (task) request(task==TEST ? ECHO:task);
    } else if (pending==ECHO) {
        if (n!=66+bytes || !same(h+24,(byte *)payload,bytes)) { ++malformed; return; }
        result(1);
    } else finish(pending==CANCEL ? "Cancelled":"Host online");
}

void net_poll(void) {
    unsigned status=STATUS, now=MILLIS;
    if (status&16) {
        // Legacy diagnostic slot. Streaming packets go directly to frame_rx.
        unsigned sid=0;
        for (unsigned i=50; i<54; ++i) sid=(sid<<8)|MEDIA_RX[i];
        if (session && sid==session) ++media_seen;
        else ++stale;
        MEDIA_POP=1;
    }
    if ((status&3)!=3) {
        if (status&READY) RX_POP=1;
        if (task) finish("Link down");
        was_up=known=reply_arp=session=candidate=pending=0;
        return;
    }
    if (!was_up) { was_up=1; if (!id) id=now<<12; next_hello=now; }
    if (status&READY) { receive(RX_LEN); RX_POP=1; }
    if (status&BUSY) return;
    if (reply_arp) { reply_arp=0; arp(1); return; }
    if (!pending && !session && (int32_t)(now-next_hello)>=0) request(HELLO);
    if (!pending) return;
    // READY and HOLD are memory-only control messages.
    // Windows may need to inspect attributes on several path components.
    if (sent && now-since<((pending==33 || pending==34) ? 120u : pending>=FILE_RPC ? 1500u:200u)) return;
    if (sent && retries==3) {
        if (pending==ECHO) result(0);
        else if (task) finish("Timeout");
        else pending=0;
        if (!pending) { session=candidate=known=0; next_hello=now+1000; }
        return;
    }
    if (sent) {
        ++retries;
        if (pending==ECHO) ++retried;
    }
    if (!known) arp(0);
    else transmit();
    sent=1;
    since=now;
}

static int is(const char *s,const char *name) {
    while (*name && *s==*name) { ++s; ++name; }
    return !*name && (!*s || *s==' ');
}
static void stat(const char *name,unsigned n) {
    term_print(name,RESULT);
    term_unsigned(n);
}
int net_file_request(unsigned type, unsigned len) {
    if (net_busy() || type<FILE_RPC || len>1200) return 0;
    file_result=0;
    if ((STATUS&3)!=3) return 0;
    net_length=len;
    task=type;
    request(session ? type:HELLO);
    return 1;
}
unsigned net_session(void) { return session; }
int net_file_result(void) { return file_result; }
void net_file_abort(void) {
    if (pending==CANCEL) return;
    task=pending=candidate=0;
    file_result=0;
    if (session) request(CANCEL);
}
int net_cancel(void) {
    if (pending==CANCEL) return 1;
    if (task>=FILE_RPC) { net_file_abort(); file_result=-1; net_data[0]=0; return 1; }
    if (!task) return 0;
    if (session) { task=CANCEL; request(CANCEL); }
    else { candidate=0; finish("Cancelled"); }
    return 1;
}
static void echo_payload(const char *s) {
    bytes=0;
    while (*s && bytes<sizeof(payload)-1) payload[bytes++]=*s++;
    payload[bytes]=0;
    done=first_ok=retried=total=maximum=0;
    minimum=~0u;
}
int net_begin_test(unsigned count) {
    if (net_busy() || (STATUS&3)!=3 || !count || count>1000) return 0;
    task=TEST;
    target=requested=count;
    echo_payload("L12N");
    request(session ? ECHO:HELLO);
    return 1;
}
void net_command(const char *arg) {
    unsigned status=STATUS;
    if (is(arg,"status") || is(arg,"stats")) {
        term_print(!(status&LINK) ? "Link down" : !(status&FULL100) ?
                   "unsupported link" : "100 Mbps full duplex",RESULT);
        stat("  session ",session);
        stat("  errors ",BAD+malformed);
        term_newline();
        stat("RX drops ",DROPS); stat("  stale ",stale); stat("  keys lost ",KEY_DROPS);
        term_newline(); stat("Media ",media_seen);
        if (net_busy()) term_print("  busy",RESULT);
        return;
    }
    if (is(arg,"cancel")) {
        int ok=net_cancel();
        term_print(ok ? "Cancelling":"Idle",RESULT);
        return;
    }
    if (net_busy()) { term_print("Busy",ERROR_TEXT); return; }
    if ((status&3)!=3) {
        term_print(status&LINK ? "unsupported link":"Link down",ERROR_TEXT);
        return;
    }
    const char *a=arg;
    while (*a && *a!=' ') ++a;
    while (*a==' ') ++a;
    if (is(arg,"connect")) { session=known=0; task=HELLO; }
    else if (is(arg,"probe")) task=STATUS_REQ;
    else if (is(arg,"test")) {
        unsigned count=*a ? 0:1000;
        while (*a>='0' && *a<='9' && count<=1000)
            count=(count<<3)+(count<<1)+(*a++-'0');
        if (*a || !count || count>1000) term_print("Usage: net test [1..1000]",ERROR_TEXT);
        else if (net_begin_test(count)) term_print("Pending (Ctrl+C cancels)",RESULT);
        else term_print("Link changed or busy",ERROR_TEXT);
        return;
    } else if (is(arg,"echo")) {
        task=ECHO;
        requested=1;
        echo_payload(*a ? a:"hello");
    } else { term_print("net status|probe|connect|echo TEXT|test [N]|cancel",ERROR_TEXT); return; }
    request(session ? task : HELLO);
    term_print("Pending (Ctrl+C cancels)",RESULT);
}
int net_busy(void) { return task || message || candidate || pending==CANCEL; }
int net_ready(void) { return message!=0; }
void net_print(void) {
    term_print(message,RESULT);
    if (report==ECHO && done) term_print(payload,RESULT);
    if (report==TEST || (report==ECHO && done)) {
        term_newline();
        stat("OK ",done); stat("  first ",first_ok); stat("  retries ",retried); stat("  sent ",requested);
        term_newline();
        stat("RTT ms min ",done ? minimum:0); stat("  max ",maximum); stat("  sum ",total);
    }
    message=0;
}
