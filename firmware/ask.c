#include "ask.h"
#include "editor.h"
#include "fs.h"
#include "net.h"
#include "terminal.h"

// A job owns the shared RPC buffer, but never blocks local command input.
enum { ASK=48, PREVIEW, CONFIRM, POLL, SAVE, APPLY };
enum { IDLE, REQUEST, REVIEW, DELAY, MORE, CHANGES };
static unsigned phase, request, due, offset;
static unsigned started, last_tick;
static unsigned char ticket[4];

static int same(const char *a,const char *b) {
    while (*a && *a==*b) { ++a; ++b; }
    return *a==*b;
}
static void elapsed(int done) {
    char s[27];
    const char *label=done ? "Done " : offset ? "Receiving " : "Thinking... ";
    unsigned i=0, ms=MILLIS-started, tens=0, ones=0, tenth=0;
    if (ms>99999) ms=99999;
    while (ms>=10000) { ms-=10000; ++tens; }
    while (ms>=1000) { ms-=1000; ++ones; }
    while (ms>=100) { ms-=100; ++tenth; }
    while (*label) s[i++]=*label++;
    if (tens) s[i++]='0'+tens;
    s[i++]='0'+ones; s[i++]='.'; s[i++]='0'+tenth; s[i++]='s';
    if (!done) { label="  ^C stop"; while (*label) s[i++]=*label++; }
    s[i]=0;
    term_notice(s);
    last_tick=MILLIS;
}
static void status(void) {
    if (phase==REVIEW) term_notice("Y: send  N: cancel");
    else if (phase==CHANGES) term_notice("Y: apply  N: discard");
    else if (request==APPLY) term_notice("Applying changes...");
    else if (phase==MORE) term_notice("Space: more  Esc: quit");
    else if (request==SAVE) term_notice("Saving...");
    else if (request==PREVIEW) term_notice("Checking file...");
    else elapsed(0);
}
int ask_busy(void) { return phase!=IDLE; }
void ask_cancel(void) {
    net_file_abort();
    phase=IDLE;
    term_notice("Cancelled");
}

static void finish(const char *error) {
    phase=IDLE;
    term_notice("");
    if (error) {
        term_finish(0);
        term_print(error,ERROR_TEXT);
        term_newline();
        term_prompt();
    }
}
static void send_ticket(unsigned type) {
    for (unsigned i=0;i<4;++i) net_data[i]=ticket[i];
    net_data[4]=offset>>8;
    net_data[5]=offset;
    net_data[6]=3; // bit 0: streaming, bit 1: explicit approval of staged changes
    if (!net_file_request(type,type==POLL?7:4)) { finish("Offline"); return; }
    request=type;
    phase=REQUEST;
    status();
}

int ask_command(const char *cmd,const char *arg) {
    unsigned type;
    if (same(cmd,"ask")) type=ASK;
    else if (same(cmd,"askfile")) type=PREVIEW;
    else if (same(cmd,"asksave")) type=SAVE;
    else return 0;
    if (phase || fs_busy() || net_busy()) term_print("Busy",ERROR_TEXT);
    else if (!*arg) term_print(type==ASK ? "Usage: ask QUESTION" :
        type==SAVE ? "Usage: asksave NAME.txt":"Usage: askfile FILE",ERROR_TEXT);
    else {
        unsigned n=0;
        if (type==PREVIEW) n=fs_request_path(arg,0);
        else {
            // Include pwd on every question, even after a host restart.
            if (type==ASK) {
                const char *dir=fs_cwd();
                while (*dir) net_data[n++]=*dir++;
                net_data[n++]=0;
            }
            while (*arg) net_data[n++]=*arg++;
        }
        if (!n) term_print("Path too long",ERROR_TEXT);
        else if (!net_file_request(type,n)) term_print("Offline",ERROR_TEXT);
        else {
            offset=0;
            started=MILLIS;
            request=type;
            phase=REQUEST;
            status();
            return 1;
        }
    }
    term_newline();
    return 1;
}

int ask_key(unsigned event) {
    if (!phase) return 0;
    unsigned k=event&255;
    if (request==APPLY) { status(); return 1; }
    if (k==ESC || ((event&CTRL) && (k|32)=='c' && (phase==CHANGES || edit.pos==edit.anchor))) {
        ask_cancel();
        return 1;
    }
    status();
    if (phase==CHANGES) {
        if (!(event&CTRL) && (k|32)=='y') send_ticket(APPLY);
        else if ((k|32)=='n') ask_cancel();
        return 1;
    }
    if (phase==REVIEW) {
        if (!(event&CTRL) && (k|32)=='y') { started=MILLIS; send_ticket(CONFIRM); }
        else if ((k|32)=='n') ask_cancel();
        return 1;
    }
    if (phase==MORE && k==' ') { send_ticket(POLL); return 1; }
    return phase==MORE || request==PREVIEW;
}

static int printable(unsigned from,int lines) {
    for (unsigned i=from;i<net_length;++i) {
        unsigned ch=net_data[i];
        if ((ch<32 || ch>126) && !(lines && ch=='\n')) return 0;
    }
    return 1;
}
void ask_poll(void) {
    if (!phase || term_paused()) return;
    if ((phase==REQUEST || phase==DELAY) && request!=PREVIEW && request!=SAVE && request!=APPLY &&
        MILLIS-last_tick>=200) elapsed(0);
    if (phase==DELAY && (int32_t)(MILLIS-due)>=0) send_ticket(POLL);
    if (phase!=REQUEST) return;
    int result=net_file_result();
    if (!result) return;
    if (result<0) {
        const char *error=(const char *)net_data;
        if (same(error,"Link down") || same(error,"Timeout"))
            error=request==APPLY ? "Check files before retry":"Offline";
        else if (!net_length || !printable(0,0)) error="Bad reply";
        finish(error);
        return;
    }
    if (request==PREVIEW || request==ASK || request==CONFIRM) {
        if (request==PREVIEW ? (net_length<7 || !printable(6,0)) : net_length!=4) {
            finish("Bad ticket");
            return;
        }
        for (unsigned i=0;i<4;++i) ticket[i]=net_data[i];
        if (request==PREVIEW) {
            term_finish(0);
            term_print("Send to Codex: ",RESULT);
            term_print((const char *)net_data+6,RESULT);
            term_print(" (",RESULT);
            term_unsigned((net_data[4]<<8)|net_data[5]);
            term_print(" bytes)?",RESULT);
            term_newline();
            term_prompt();
            phase=REVIEW;
            status();
        } else send_ticket(POLL);
        return;
    }
    if (request==SAVE) { finish(0); term_notice("Saved to notes/"); return; }
    if (request==APPLY) {
        if (net_length!=1 || net_data[0]!=1) finish("Check files before retry");
        else { finish(0); term_notice("Changes saved"); }
        return;
    }
    if (net_length==1 && !net_data[0]) {
        due=MILLIS+100;
        phase=DELAY;
        return;
    }
    if (!net_length || net_data[0]<1 || net_data[0]>4 ||
        (net_length==1 && (net_data[0]!=1 || !offset)) ||
        offset+net_length-1>18432 || !printable(1,1)) { finish("Bad answer"); return; }
    // Only draw glyphs. Never send reply bytes to editor_key or execute().
    term_answer(net_data+1,net_length-1,net_data[0]==3);
    offset+=net_length-1;
    if (net_data[0]==4) { phase=CHANGES; status(); }
    else if (net_data[0]==3) { phase=DELAY; due=MILLIS+80; status(); }
    else if (net_data[0]==2) { phase=MORE; status(); }
    else { finish(0); elapsed(1); }
}
