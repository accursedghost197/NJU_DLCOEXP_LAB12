#include "fs.h"
#include "program.h"
#include "editor.h"
#include "net.h"
#include "terminal.h"

// One file transaction at a time. A request may be retried with the same
// L12N id by net.c. Only a validated response advances the state machine.
enum { CD=16, LIST, READ, OPEN, MKDIR, BEGIN, DATA, COMMIT, FETCH,
       COMPLETE, SEARCH, COPY_FILE, MOVE_FILE, REMOVE, DELETE_FILE, CLOCK_SYNC, APPS=69, NEW_APP, APP_COMPLETE };
enum { WIDTH=68, HEIGHT=28, MAX_FILE=2048, PATH_SIZE=256 };
typedef unsigned char byte;
static char cwd[PATH_SIZE], path[PATH_SIZE], doc[MAX_FILE+1];
static byte more[8], version[16], ticket[4];
static unsigned length, pos, anchor, first_row, offset;
static unsigned waiting, original;
static int paused, editing, dirty, confirm;
static int removing;
static struct snapshot {
    char text[MAX_FILE+1];
    unsigned len, pos, anchor;
    int dirty;
} undo[4];
static unsigned past, future;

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
int fs_busy(void) { return waiting || editing || paused || removing; }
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

// Retain open errors across the return from a child editor to Files.
static char open_error[63];
const char *fs_open_error(void) { return open_error; }
static void failed(const char *error) {
    if (!editing && original==OPEN) {
        unsigned i=0;
        while (i+1<sizeof open_error && error[i]) { open_error[i]=error[i]; ++i; }
        open_error[i]=0;
    }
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

void fs_program_complete(const char *arg) {
    unsigned n=0;
    while (arg[n]) { net_data[n]=arg[n]; ++n; }
    term_notice("Completing...");
    send(APP_COMPLETE,n);
}
void fs_complete(const char *arg,int dirs) {
    if (!make_path(arg)) { term_notice("Path too long"); return; }
    unsigned n=add_path(1);
    if (!*arg && net_data[n-1]!='/') net_data[n++]='/';
    net_data[0]=dirs;
    term_notice("Completing...");
    send(COMPLETE,n);
}

static unsigned pair_request(unsigned kind,const char *arg) {
    char left[LINE_SIZE];
    unsigned i=0;
    while (*arg && *arg!=' ' && i<LINE_SIZE-1) left[i++]=*arg++;
    left[i]=0;
    while (*arg==' ') ++arg;
    if (!i || !*arg) return 0;
    unsigned n;
    if (kind==SEARCH) { copy(net_data,left,i); n=i; }
    else n=fs_request_path(left,0);
    if (!n) return 0;
    net_data[n++]=0;
    return fs_request_path(arg,n);
}

int fs_command(const char *cmd,const char *arg) {
    unsigned kind=0;
    if (same(cmd,"pwd")) {
        term_print(*arg ? "Usage: pwd" : cwd[0] ? cwd:"/",*arg ? ERROR_TEXT:RESULT);
        term_newline();
        return 1;
    }
    char source[42];
    if (same(cmd,"src")) {
        unsigned n=program_name(arg);
        if (!n) { term_print("Usage: src NAME",ERROR_TEXT); term_newline(); return 1; }
        copy(source,"/src/",5);
        copy(source+5,arg,n);
        copy(source+5+n,".cpp",5);
        arg=source;
        kind=OPEN;
    }
    else if (same(cmd,"apps")) kind=APPS;
    else if (same(cmd,"new")) kind=NEW_APP;
    else if (same(cmd,"ls")) kind=LIST;
    else if (same(cmd,"cd")) kind=CD;
    else if (same(cmd,"cat")) kind=READ;
    else if (same(cmd,"mkdir")) kind=MKDIR;
    else if (same(cmd,"edit")) kind=OPEN;
    else if (same(cmd,"time") && same(arg,"sync")) kind=CLOCK_SYNC;
    else if (same(cmd,"cp")) kind=COPY_FILE;
    else if (same(cmd,"mv")) kind=MOVE_FILE;
    else if (same(cmd,"grep")) kind=SEARCH;
    else if (same(cmd,"rm")) kind=REMOVE;
    else return 0;
    if (fs_busy()) term_print("Busy",ERROR_TEXT);
    else if (kind==APPS || kind==NEW_APP) {
        unsigned n=program_name(arg);
        if (kind==APPS && *arg) term_print("Usage: apps",ERROR_TEXT);
        else if (kind==NEW_APP && !n) term_print("Usage: new NAME",ERROR_TEXT);
        else {
            copy(net_data,arg,n);
            if (net_file_request(kind,n)) { original=waiting=kind; return 1; }
            term_print("Offline or busy",ERROR_TEXT);
        }
    }
    else if (kind==CLOCK_SYNC) {
        if (net_file_request(kind,0)) { waiting=kind; return 1; }
        term_print("Offline or busy",ERROR_TEXT);
    }
    else if (kind==COPY_FILE || kind==MOVE_FILE || kind==SEARCH) {
        unsigned n=pair_request(kind,arg);
        if (n && net_file_request(kind,n)) { original=waiting=kind; return 1; }
        term_print(n ? "Offline or busy":"Expected two arguments",ERROR_TEXT);
    }
    else if (!*arg && kind!=LIST && kind!=CD) term_print("Path required",ERROR_TEXT);
    else if (!make_path(!*arg && kind==CD ? "/":arg)) term_print("Path too long",ERROR_TEXT);
    else {
        original=kind;
        if (kind==OPEN) { length=0; open_error[0]=0; }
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
    unsigned next;
    while ((next=next_row(r))<=pos) {
        r=next;
        if (++cursor_row>=HEIGHT) top=next_row(top);
    }
    if (r<first_row || row_start(first_row)!=first_row) first_row=r;
    if (first_row<top) first_row=top;
    unsigned at=first_row;
    unsigned lo=pos<anchor ? pos:anchor, hi=pos>anchor ? pos:anchor;
    for (unsigned y=0;y<HEIGHT;++y) {
        unsigned base=y<<7, i=0;
        TEXT_CELLS[base]=TEXT_CELLS[base+WIDTH+1]=' ';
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
    TEXT_CELLS[28<<7]=TEXT_CELLS[(28<<7)+WIDTH+1]=32;
    for (unsigned i=0;i<WIDTH;++i) {
        char ch=*label ? *label++ : path[ix] ? path[ix++]:' ';
        TEXT_CELLS[(28<<7)+1+i]=(PROMPT<<8)|ch;
    }
}
static void remember(struct snapshot *s) {
    s->len=length; s->pos=pos; s->anchor=anchor; s->dirty=dirty;
    copy(s->text,doc,length+1);
}
static void restore_edit(int redo) {
    if (!(redo ? future:past)) { term_notice(redo?"Nothing to redo":"Nothing to undo"); return; }
    unsigned slot=redo ? past++ : --past;
    future=redo ? future-1:future+1;
    struct snapshot *s=&undo[slot];
    unsigned n=s->len, p=s->pos, a=s->anchor;
    int d=s->dirty;
    for (unsigned i=0;i<=length || i<=n;++i) {
        char c=doc[i]; doc[i]=s->text[i]; s->text[i]=c;
    }
    s->len=length; s->pos=pos; s->anchor=anchor; s->dirty=dirty;
    length=n; pos=p; anchor=a; dirty=d; first_row=0;
    render();
}
static void change(unsigned lo,unsigned hi,const char *s) {
    unsigned n=0;
    while (s[n]) ++n;
    if (length-hi+lo+n>MAX_FILE) { term_notice("Limit: 2048 bytes"); return; }
    if (past==4) {
        copy(undo,undo+1,3*sizeof *undo);
        --past;
    }
    remember(&undo[past++]);
    future=0;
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
            case 'z': case 'y': restore_edit((k|32)=='y'); return;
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
        // Keep one page of line starts. Page Up scans the prefix once.
        unsigned rows[HEIGHT+1], line=0, r=0, next;
        rows[0]=0;
        while ((next=next_row(r))<=p) {
            r=next;
            rows[++line%(HEIGHT+1)]=r;
        }
        unsigned col=p-r;
        unsigned count=k==UP || k==DOWN ? 1:HEIGHT;
        while (count--) {
            if (k==UP || k==KEY_PAGE_UP) {
                if (!r) break;
                r=rows[--line%(HEIGHT+1)];
            } else {
                next=next_row(r);
                if (next>length) break;
                r=next;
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
    if (!fs_busy()) return 0;
    unsigned k=event&255;
    if (removing) {
        if (!(event&CTRL) && (k|32)=='y') {
            removing=0;
            copy(net_data,ticket,4);
            term_notice("Removing...");
            send(DELETE_FILE,4);
        } else if ((k|32)=='n' || k==ESC || ((event&CTRL) && (k|32)=='c')) {
            removing=0; net_file_abort(); term_notice("Cancelled");
        }
        return 1;
    }
    if (waiting || paused) {
        if (k==ESC || ((event&CTRL) && (k|32)=='c')) {
            if (waiting==COMMIT || waiting==NEW_APP || waiting==DELETE_FILE || waiting==COPY_FILE || waiting==MOVE_FILE) {
                term_notice("Waiting for commit"); return 1;
            }
            net_file_abort();
            waiting=paused=0;
            term_notice("Cancelled");
        } else if (paused && k==' ') {
            paused=0;
            term_notice("Loading...");
            fetch();
        } else if (!editing && !paused && waiting!=COMPLETE && waiting!=APP_COMPLETE && waiting!=REMOVE) return 0;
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
    if (kind==COMPLETE || kind==APP_COMPLETE) {
        unsigned n=0;
        while (n<net_length && net_data[n]>=32 && net_data[n]<=126) ++n;
        if (n==net_length || net_data[n]!='\n') { failed("Bad completion"); return; }
        if (n+edit.len>=LINE_SIZE) { term_notice("Input limit: 127 bytes"); return; }
        for (unsigned i=0;i<n;++i) editor_key(net_data[i]);
        if (n+1<net_length) output((char *)net_data+n+1,0);
        else term_render(0);
        return;
    }
    if (kind==REMOVE) {
        if (net_length<=4 || net_data[4]!='/') { failed("Bad delete ticket"); return; }
        copy(ticket,net_data,4);
        term_finish(0); term_print("Remove ",ERROR_TEXT);
        term_print((char *)net_data+4,RESULT); term_put('?',ERROR_TEXT);
        term_newline(); term_prompt(); removing=1;
        term_notice("Y: delete  N: cancel");
        return;
    }
    if (kind==COPY_FILE || kind==MOVE_FILE || kind==DELETE_FILE || kind==NEW_APP || kind==CLOCK_SYNC) {
        output((const char *)net_data,0); return;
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
        for (unsigned i=0;i<past+future;++i) undo[i].dirty=1;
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
        past=future=0;
        editing=1;
        term_overlay(1);
        render();
    } else {
        output((const char *)net_data+24,0);
        paused=again;
        if (paused) term_notice("Space: more  Esc: quit");
    }
}
