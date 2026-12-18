#include "fs.h"
#include "editor.h"
#include "net.h"
#include "terminal.h"

// One file transaction at a time. A request may be retried with the same
// L12N id by net.c. Only a validated response advances the state machine.
enum { CD=16, LIST, READ, OPEN, MKDIR, BEGIN, DATA, COMMIT, FETCH };
enum { WIDTH=68, HEIGHT=28, MAX_FILE=2048, PATH_SIZE=256 };
typedef unsigned char byte;
static char cwd[PATH_SIZE], path[PATH_SIZE], doc[MAX_FILE+1];
static byte more[8], version[16], ticket[4];
static unsigned length, pos, anchor, first_row, offset;
static unsigned waiting, original;
static int paused, editing, dirty, confirm;

static void copy(void *dst,const void *src,unsigned n) {
    byte *d=dst;
    const byte *s=src;
    while (n--) *d++=*s++;
}
static int same(const char *a,const char *b) {
    while (*a && *a==*b) { ++a; ++b; }
    return *a==*b;
}
static void be16(byte *p,unsigned n) { p[0]=n>>8; p[1]=n; }
static unsigned crc32(void) {
    unsigned c=~0u;
    for (unsigned i=0;i<length;++i) {
        c^=(byte)doc[i];
        for (unsigned j=0;j<8;++j) c=(c>>1)^((c&1) ? 0xedb88320u:0);
    }
    return ~c;
}

static int make_path(const char *arg) {
    unsigned n=0;
    if (*arg!='/') {
        if (cwd[0]) while (cwd[n]) { path[n]=cwd[n]; ++n; }
        if (n==0 || (*arg && path[n-1]!='/')) {
            if (n>=PATH_SIZE-1) return 0;
            path[n++]='/';
        }
    }
    while (*arg) {
        if (n>=PATH_SIZE-1) return 0;
        path[n++]=*arg++;
    }
    path[n]=0;
    return 1;
}
static unsigned add_path(unsigned start) {
    for (unsigned i=0;path[i];++i) net_data[start++]=path[i];
    return start;
}
int fs_busy(void) { return waiting || editing || paused; }
const char *fs_cwd(void) { return cwd[0] ? cwd : "/"; }
unsigned fs_request_path(const char *arg,unsigned start) {
    return *arg && make_path(arg) ? add_path(start):0;
}
static void output(const char *s,int error) {
    term_finish(0);
    int newline=0;
    while (*s) {
        newline=*s=='\n';
        if (newline) term_newline();
        else if (*s>=' ' && *s<='~') term_put(*s,error ? ERROR_TEXT:RESULT);
        ++s;
    }
    if (!newline) term_newline();
    term_prompt();
}

static void failed(const char *error) {
    waiting=paused=0;
    if (editing) term_notice(error);
    else {
        term_notice("");
        output(error,1);
    }
}

static void send(unsigned kind,unsigned size) {
    if (net_file_request(kind,size)) waiting=kind;
    else failed("Offline or busy");
}

int fs_command(const char *cmd,const char *arg) {
    unsigned kind=0;
    if (same(cmd,"pwd")) {
        term_print(*arg ? "Usage: pwd" : cwd[0] ? cwd:"/",*arg ? ERROR_TEXT:RESULT);
        term_newline();
        return 1;
    }
    if (same(cmd,"ls")) kind=LIST;
    else if (same(cmd,"cd")) kind=CD;
    else if (same(cmd,"cat")) kind=READ;
    else if (same(cmd,"mkdir")) kind=MKDIR;
    else if (same(cmd,"edit")) kind=OPEN;
    else return 0;
    if (waiting || editing || paused) term_print("Busy",ERROR_TEXT);
    else if (!*arg && kind!=LIST && kind!=CD) term_print("Path required",ERROR_TEXT);
    else if (!make_path(!*arg && kind==CD ? "/":arg)) term_print("Path too long",ERROR_TEXT);
    else {
        original=kind;
        if (kind==OPEN) length=0;
        if (net_file_request(kind,add_path(0))) {
            waiting=kind;
            term_notice("Loading... Esc cancels");
            return 1;
        }
        term_print("Offline or busy",ERROR_TEXT);
    }
    term_newline();
    return 1;
}

// The overlay occupies physical rows 0..28. Row 28 is a persistent
// shortcut strip. Soft wraps consume exactly 68 display cells.
static unsigned next_row(unsigned start) {
    unsigned i=start;
    while (i<length && i-start<WIDTH && doc[i]!='\n') ++i;
    if (i-start==WIDTH) return i;
    return i+1; // including virtual newline at EOF
}
static unsigned row_start(unsigned at) {
    unsigned r=0;
    for (;;) {
        unsigned next=next_row(r);
        if (next>at) break;
        r=next;
    }
    return r;
}
static unsigned row_end(unsigned r) {
    unsigned end=next_row(r)-1;
    return end>length ? length:end;
}
static void render(void) {
    unsigned r=0, cursor_row=0, top=0;
    while (next_row(r)<=pos) {
        r=next_row(r);
        if (++cursor_row>=HEIGHT) top=next_row(top);
    }
    if (r<first_row || row_start(first_row)!=first_row) first_row=r;
    if (first_row<top) first_row=top;
    unsigned at=first_row;
    unsigned lo=pos<anchor ? pos:anchor, hi=pos>anchor ? pos:anchor;
    for (unsigned y=0;y<HEIGHT;++y) {
        unsigned base=y<<7, i=0;
        if (at==r) VGA_CURSOR=VGA_ENABLED|base|(1+pos-r);
        while (at+i<length && i<WIDTH && doc[at+i]!='\n') {
            unsigned c=doc[at+i]=='\t' ? ' ':(byte)doc[at+i];
            TEXT_CELLS[base+i+1]=c | ((at+i>=lo && at+i<hi) ? 0x800:0);
            ++i;
        }
        if (i<WIDTH && at+i<length && doc[at+i]=='\n' && at+i>=lo && at+i<hi)
            TEXT_CELLS[base+1+i++]=0x820;
        while (i<WIDTH) TEXT_CELLS[base+1+i++]=' ';
        at=next_row(at);
    }
    const char *label=dirty ? "* Ctrl+S save  Esc close   ":"  Ctrl+S save  Esc close   ";
    unsigned ix=0;
    for (unsigned i=0;i<WIDTH;++i) {
        char ch=*label ? *label++ : path[ix] ? path[ix++]:' ';
        TEXT_CELLS[(28<<7)+1+i]=(PROMPT<<8)|ch;
    }
}
static void change(unsigned lo,unsigned hi,const char *s) {
    if (edit_range(doc,&length,lo,hi,s,MAX_FILE,&pos)==TOO_LONG) {
        term_notice("Limit: 2048 bytes");
        return;
    }
    anchor=pos;
    dirty=1;
    render();
}

static void save(void) {
    unsigned crc=crc32();
    copy(net_data,version,16);
    be16(net_data+16,length);
    be16(net_data+18,crc>>16);
    be16(net_data+20,crc);
    term_notice("Saving...");
    send(BEGIN,add_path(22));
}
static void send_data(void) {
    copy(net_data,ticket,4);
    if (offset==length) { send(COMMIT,4); return; }
    unsigned n=length-offset;
    if (n>1024) n=1024;
    be16(net_data+4,offset);
    copy(net_data+6,doc+offset,n);
    offset+=n;
    send(DATA,n+6);
}

static void file_key(unsigned event) {
    unsigned k=event&255, p=pos, lo=pos<anchor ? pos:anchor, hi=pos>anchor ? pos:anchor;
    int discard=confirm;
    confirm=0;
    term_notice("");
    if (k==ESC) {
        if (pos!=anchor) { anchor=pos; render(); return; }
        if (dirty && !discard) { confirm=1; term_notice("Esc again to discard"); return; }
        term_overlay(0);
        editing=0;
        return;
    }
    if ((event&CTRL) && k<128) {
        switch (k|32) {
        case 's': save(); return;
        case 'a': anchor=0; pos=length; render(); return;
        case 'c': case 'x':
            if (lo==hi) return;
            if (!copy_range(doc,lo,hi)) { term_notice("Select up to 511 bytes"); return; }
            if ((k|32)=='x') change(lo,hi,"");
            else term_notice("Copied");
            return;
        case 'v': if (*clipboard) change(lo,hi,clipboard); return;
        default: return;
        }
    }
    switch (k) {
    case '\b': case DELETE_KEY:
        if (lo==hi) {
            if (k=='\b' && lo) --lo;
            else if (k==DELETE_KEY && hi<length) ++hi;
            else return;
        }
        change(lo,hi,""); return;
    case LEFT: if (p) --p; break;
    case RIGHT: if (p<length) ++p; break;
    case HOME: p=(event&CTRL) ? 0:row_start(pos); break;
    case END: p=(event&CTRL) ? length:row_end(row_start(pos)); break;
    case UP: case DOWN: case KEY_PAGE_UP: case KEY_PAGE_DOWN: {
        unsigned r=row_start(p), col=p-r;
        unsigned count=k==UP || k==DOWN ? 1:HEIGHT;
        while (count--) {
            if (k==UP || k==KEY_PAGE_UP) {
                if (!r) break;
                r=row_start(r-1);
            } else {
                if (next_row(r)>length) break;
                r=next_row(r);
            }
        }
        p=r+col;
        if (p>row_end(r)) p=row_end(r);
        break;
    }
    default:
        if ((k>=' ' && k<='~') || k=='\r') {
            const char s[2]={k=='\r' ? '\n':(char)k,0};
            change(lo,hi,s);
        }
        return;
    }
    pos=p;
    if (!(event&SHIFT)) anchor=p;
    render();
}

static void fetch(void) {
    copy(net_data,more,8);
    send(FETCH,8);
}
int fs_key(unsigned event) {
    if (!editing && !paused && !waiting) return 0;
    unsigned k=event&255;
    if (waiting || paused) {
        if (k==ESC || ((event&CTRL) && (k|32)=='c')) {
            if (waiting==COMMIT) { term_notice("Waiting for commit"); return 1; }
            net_file_abort();
            waiting=paused=0;
            term_notice("Cancelled");
        } else if (paused && k==' ') {
            paused=0;
            term_notice("Loading...");
            fetch();
        } else if (!editing && !paused) return 0;
    } else file_key(event);
    return 1;
}

void fs_poll(void) {
    if (!waiting || term_paused()) return;
    int status=net_file_result();
    if (!status) return;
    unsigned kind=waiting;
    waiting=0;
    term_notice("");
    if (status<0) {
        if (kind==COMMIT && (same((char *)net_data,"Timeout") || same((char *)net_data,"Link down")))
            failed("Check file before retry");
        else failed((const char *)net_data);
        return;
    }
    if (kind==CD || kind==MKDIR) {
        if (!net_length || net_length>=PATH_SIZE || net_data[0]!='/') { failed("Bad path"); return; }
        if (kind==CD) copy(cwd,net_data,net_length+1);
        output((const char *)net_data,0);
        return;
    }
    if (kind==BEGIN || kind==DATA) {
        if (net_length!=4) { failed("Bad ticket"); return; }
        if (kind==BEGIN) { copy(ticket,net_data,4); offset=0; }
        else for (unsigned i=0;i<4;++i)
            if (net_data[i]!=ticket[i]) { failed("Stale save"); return; }
        term_notice("Saving...");
        send_data();
        return;
    }
    if (kind==COMMIT) {
        if (net_length!=16) { failed("Bad version"); return; }
        copy(version,net_data,16);
        dirty=0;
        render();
        term_notice("Saved");
        return;
    }
    if (net_length<24) { failed("Bad page"); return; }
    copy(more,net_data,8);
    int again=more[4]|more[5]|more[6]|more[7];
    if (original==OPEN) {
        if (kind==OPEN) copy(version,net_data+8,16);
        if (length+net_length-24>MAX_FILE) { failed("Limit: 2048 bytes"); return; }
        for (unsigned i=24;i<net_length;++i) {
            byte c=net_data[i];
            if ((c<32 && c!='\n' && c!='\t') || c>126) { failed("ASCII text only"); return; }
            doc[length++]=c;
        }
        if (again) { fetch(); return; }
        doc[length]=0;
        pos=anchor=first_row=dirty=confirm=0;
        editing=1;
        term_overlay(1);
        render();
    } else {
        output((const char *)net_data+24,0);
        paused=again;
        if (paused) term_notice("Space: more  Esc: quit");
    }
}
