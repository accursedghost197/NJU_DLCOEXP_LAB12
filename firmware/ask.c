#include "ask.h"
#include "editor.h"
#include "fs.h"
#include "net.h"
#include "terminal.h"

// A job owns the shared RPC buffer, but never blocks local command input.
enum { ASK=48, PREVIEW, CONFIRM, POLL, SAVE };
enum { IDLE, REQUEST, REVIEW, DELAY, MORE };
static unsigned phase, request, due, offset;
static unsigned char ticket[4];

static int same(const char *a,const char *b) {
    while (*a && *a==*b) { ++a; ++b; }
    return *a==*b;
}
static void status(void) {
    if (phase==REVIEW) term_notice("Y: send  N: cancel");
    else if (phase==MORE) term_notice("Space: more  Esc: quit");
    else if (request==SAVE) term_notice("Saving...");
    else if (request==PREVIEW) term_notice("Checking file...");
    else term_notice("Thinking... Ctrl+C cancels");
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
    if (!net_file_request(type,type==POLL?6:4)) { finish("Offline"); return; }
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
        else while (arg[n]) { net_data[n]=arg[n]; ++n; }
        if (!n) term_print("Path too long",ERROR_TEXT);
        else if (!net_file_request(type,n)) term_print("Offline",ERROR_TEXT);
        else {
            offset=0;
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
    if (k==ESC || ((event&CTRL) && (k|32)=='c' && edit.pos==edit.anchor)) {
        ask_cancel();
        return 1;
    }
    status();
    if (phase==REVIEW) {
        if (!(event&CTRL) && (k|32)=='y') send_ticket(CONFIRM);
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
    if (phase==DELAY && (int32_t)(MILLIS-due)>=0) send_ticket(POLL);
    if (phase!=REQUEST) return;
    int result=net_file_result();
    if (!result) return;
    if (result<0) {
        const char *error=(const char *)net_data;
        if (same(error,"Link down") || same(error,"Timeout")) error="Offline";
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
    if (net_length==1 && !net_data[0]) {
        due=MILLIS+300;
        phase=DELAY;
        return;
    }
    if (net_length<2 || (net_data[0]!=1 && net_data[0]!=2) ||
        offset+net_length-1>8192 || !printable(1,1)) { finish("Bad answer"); return; }
    // Only draw glyphs. Never send reply bytes to editor_key or execute().
    term_finish(0);
    unsigned col=0;
    for (unsigned i=1;i<net_length;++i) {
        if (net_data[i]=='\n') { term_newline(); col=0; }
        else { term_put(net_data[i],RESULT); if (++col==68) col=0; }
    }
    if (col) term_newline();
    term_prompt();
    offset+=net_length-1;
    if (net_data[0]==2) { phase=MORE; status(); }
    else finish(0);
}
