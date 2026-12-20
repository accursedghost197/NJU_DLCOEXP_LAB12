#include <stdio.h>
#include <assert.h>
#include <string.h>
#include "../../firmware/mmio.h"
#define NET_TEST
#undef MILLIS
#undef KEY_DROPS
static unsigned STATUS=3, RX_LEN, RX_POP, TX_LEN, TX_START, MILLIS, BAD, DROPS, KEY_DROPS;
static unsigned MEDIA_POP;
static uint8_t MEDIA_RX[2048];
static uint8_t RX[2048], TX[2048];
#include "../../firmware/net.c"

void term_print(const char *s,enum text_style style) { (void)s; (void)style; }
void term_unsigned(uint32_t n) { (void)n; }
void term_newline(void) {}
static const byte mac[]={2,0,0,0,0,1};

static void deliver(void) {
    STATUS|=READY;
    RX_POP=0;
    net_poll();
    assert(RX_POP);
    STATUS&=~READY;
}

static void reply(unsigned sid) {
    RX_LEN=TX_LEN;
    memcpy(RX,TX,TX_LEN);
    memcpy(RX,local,6); memcpy(RX+6,mac,6);
    RX[29]=1; RX[33]=2;
    RX[49]=2;
    write32(RX+50,sid);
    write16(RX+40,0);
    unsigned c=checksum(RX+34,RX_LEN-34,pseudo(RX_LEN-34));
    write16(RX+40,c ? c:65535);
}

int main(void) {
    net_poll();
    assert(TX_LEN==42 && TX[21]==1);
    memcpy(RX,TX,42); RX_LEN=60;
    memcpy(RX+6,mac,6); memcpy(RX+22,mac,6);
    RX[31]=1; RX[41]=2;
    deliver();
    assert(TX[21]==2 && !memcmp(TX,mac,6));
    net_poll();
    assert(TX[47]==HELLO);
    reply(42); deliver();
    assert(!net_session() && net_busy() && TX[47]==STATUS_REQ);
    reply(42); deliver();
    assert(session==42);
    net_command("test 1000");
    net_poll();
    for (int i=0;i<1000;i++) {
        assert(TX[47]==ECHO && TX_START);
        TX_START=0;
        reply(42); ++MILLIS; deliver();
    }
    assert(done==1000 && first_ok==1000 && !retried && total==1000 && net_ready());
    net_print();
    net_command("echo hello"); net_poll();
    reply(43); deliver();
    assert(stale==1 && pending==ECHO);
    reply(42); RX[20]|=32; deliver();
    reply(42); --RX_LEN; deliver();
    reply(42); RX[24]^=1; deliver();
    reply(42); RX[66]^=1; deliver();
    assert(malformed==4);
    unsigned lastid=id;
    for (unsigned i=0;i<3;++i) {
        MILLIS+=200; net_poll();
        assert(read32(TX+54)==lastid && pending==ECHO);
    }
    reply(42); deliver(); deliver();
    assert(done==1 && !first_ok && retried==3 && stale==2);
    net_print();
    net_command("echo timeout"); net_poll();
    for (unsigned i=0;i<4;i++) { MILLIS+=200; net_poll(); }
    assert(net_ready() && !session && !pending && !strcmp(message,"Timeout"));
    net_print();
    session=91; known=1;
    assert(!net_begin_test(0) && !net_begin_test(1001));
    assert(net_begin_test(5) && !net_begin_test(1)); net_poll(); reply(91);
    assert(net_cancel()); net_poll();
    assert(TX[47]==CANCEL && read32(TX+66)==id-1);
    deliver();
    assert(!net_ready() && pending==CANCEL);
    reply(91); deliver();
    assert(!strcmp(message,"Cancelled")); net_print();
    id=0xfffffffe;
    assert(net_file_request(48,1)); net_poll();
    net_file_abort();
    assert(net_busy() && !net_file_request(17,1));
    net_command("connect");
    assert(net_cancel()); net_poll();
    assert(TX[47]==CANCEL && read32(TX+66)==0xffffffff && id==1);
    MILLIS+=200; net_poll(); // drop first CANCEL
    assert(TX[47]==CANCEL && retries==1 && id==1);
    reply(91); deliver();
    assert(!net_busy() && net_file_request(17,1)); net_poll();
    assert(TX[47]==17);
    net_file_abort(); net_poll();
    for (unsigned i=0;i<4;i++) { MILLIS+=200; net_poll(); }
    assert(!net_busy() && !session);
    session=91; known=1;
    net_command("echo x"); net_poll(); STATUS=0; net_poll();
    assert(!session && !pending && !strcmp(message,"Link down"));
    assert(!net_begin_test(1000));
    puts("PASS firmware ARP, HELLO, 1000 echoes, checksums, retry, cancel, link loss");
}
