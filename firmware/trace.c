#include "trace.h"
#include "mmio.h"
#include "terminal.h"
#include "net.h"
#include "fs.h"
#include "ask.h"

#define CONTROL REG32(0x00800000u)
#define CYCLES REG32(0x00800004u)
#define ROWS ((volatile const uint32_t *)0x00802000u)
enum { STALL=1, FLUSH=2, FWD=60, LOAD=64, STORE=128, WRITE=256, LINES=14 };
static unsigned count,oldest,selected,first,playing,active,last_ms;
static unsigned stalls,flushes,forwards,base;
static int eq(const char *a,const char *b) {
    while (*a && *a==*b) { ++a; ++b; }
    return *a==*b;
}
static unsigned word(unsigned i,unsigned j) {
    return ROWS[(((oldest+i)&255)<<3)+j];
}
static void text(unsigned y,unsigned x,const char *s,unsigned style) {
    while (*s) TEXT_CELLS[(y<<7)+1+x++]=(style<<8)|*s++;
}
static void number(unsigned y,unsigned right,unsigned v,unsigned width,unsigned style) {
    static const char digits[]="0123456789ABCDEF";
    while (width--) {
        TEXT_CELLS[(y<<7)+1+right--]=(style<<8)|digits[v&15];
        v>>=4;
    }
}
static void decimal(unsigned y,unsigned right,unsigned v,unsigned width,unsigned style) {
    for (unsigned i=0;i<width;++i) {
        unsigned ch=(!i || v) ? '0'+v%10:' ';
        TEXT_CELLS[(y<<7)+1+right--]=(style<<8)|ch;
        v/=10;
    }
}
static const char *op(unsigned ins) {
    static const char *const alu[]={"ADD","SLL","SLT","SLTU","XOR","SRL","OR","AND"};
    static const char *const imm[]={"ADDI","SLLI","SLTI","SLTIU","XORI","SRLI","ORI","ANDI"};
    static const char *const branch[]={"BEQ","BNE","?","?","BLT","BGE","BLTU","BGEU"};
    static const char *const loads[]={"LB","LH","LW","?","LBU","LHU","?","?"};
    static const char *const stores[]={"SB","SH","SW","?","?","?","?","?"};
    unsigned f=(ins>>12)&7,alt=ins>>30&1;
    switch (ins&127) {
    case 0x33: return !f && alt ? "SUB":f==5 && alt ? "SRA":alu[f];
    case 0x13: return f==5 && alt ? "SRAI":imm[f];
    case 0x03: return loads[f];
    case 0x23: return stores[f];
    case 0x63: return branch[f];
    case 0x37: return "LUI";
    case 0x17: return "AUIPC";
    case 0x6f: return "JAL";
    case 0x67: return "JALR";
    default: return "--";
    }
}
static void clear_row(unsigned y) {
    for (unsigned i=0;i<35;++i) TEXT_WORDS[(y<<6)+i]=0x00200020;
}
static void draw(void) {
    if (selected<first) first=selected;
    if (selected>=first+LINES) first=selected-LINES+1;
    decimal(0,29,selected+1,3,RESULT);
    decimal(0,53,base+selected,9,RESULT);
    text(0,59,playing?" PLAY ":" HOLD ",playing?9:10);
    for (unsigned i=0;i<LINES && first+i<count;++i) {
        unsigned n=first+i,y=i+4,cur=n==selected;
        unsigned flags=word(n,2)>>16;
        clear_row(y);
        if (cur) text(y,0,">",PROMPT);
        decimal(y,4,n,3,cur?9:NORMAL);
        for (unsigned j=0;j<5;++j) {
            unsigned slot=(word(n,j>>1)>>((j&1)*16))&65535;
            unsigned x=7+7*j;
            unsigned color=j==2?PROMPT:(j<2 && (flags&FLUSH))?ERROR_TEXT:NORMAL;
            if (j==0 && slot==0x7fff) text(y,x,"INVAL",ERROR_TEXT);
            else if (!(slot&0x8000)) text(y,x,"-----",NORMAL);
            else number(y,x+4,(slot&32767)<<2,5,color|(cur?8:0));
        }
        text(y,42,op(word(n,3)),cur?9:RESULT);
        if (flags&STALL) text(y,49,"STALL",ERROR_TEXT);
        if (flags&FLUSH) text(y,49,"FLUSH",ERROR_TEXT);
        if (flags&FWD) text(y,55,"FWD",PROMPT);
        if (flags&(LOAD|STORE)) text(y,59,flags&LOAD?"LD":"ST",RESULT);
        if (flags&WRITE) text(y,63,"WB",RESULT);
    }
    unsigned f=word(selected,2)>>16;
    for (unsigned i=19;i<=23;++i) clear_row(i);
    text(19,1,"EX    instruction",PROMPT);
    number(19,26,word(selected,3),8,RESULT);
    text(19,30,op(word(selected,3)),RESULT);
    if ((word(selected,1)&0x8000) && !(f&STALL)) {
        text(19,40,"ALU",NORMAL); number(19,52,word(selected,7),8,RESULT);
    }
    text(20,1,"Forward     A",NORMAL);
    text(20,16,(f&4)?"MEM":(f&8)?"WB":"--",RESULT);
    text(20,25,"B",NORMAL);
    text(20,28,(f&16)?"MEM":(f&32)?"WB":"--",RESULT);
    if (f&STALL) text(20,35,"Load-use: hold IF / ID / EX",ERROR_TEXT);
    if (f&FLUSH) text(20,35,(f&32768)?"Jump: discard IF / ID":"Taken: discard IF / ID",ERROR_TEXT);
    text(21,1,"MEM",PROMPT);
    if (f&(LOAD|STORE)) {
        text(21,7,f&LOAD?"load ":"store",NORMAL);
        number(21,21,word(selected,5),8,RESULT);
        if (f&STORE) { text(21,25,"rs2",NORMAL); number(21,37,word(selected,6),8,RESULT); }
    } else text(21,7,"--",NORMAL);
    if ((word(selected,0)&65535)==0x7fff)
        text(23,1,"IF address outside image or unaligned (may be speculative)",ERROR_TEXT);
    text(22,1,"WB",PROMPT);
    if (f&WRITE) {
        text(22,7,"x",NORMAL); decimal(22,9,(f>>9)&31,2,RESULT);
        text(22,11,"<--",NORMAL); number(22,22,word(selected,4),8,RESULT);
    } else text(22,7,"--",NORMAL);
}
// Write a known pattern through real RV32I instructions. Preserve the
// two adjacent load/add instructions, and flush a wrong-path addi.
static void demo(void) {
    volatile unsigned value=7;
    __asm__ volatile (
        "li t0,1\nli t1,2\nsw t0,0(%0)\n"
        "addi t2,zero,3\nadd t3,t2,t2\n"
        "lw t4,0(%1)\nadd t5,t4,t3\n"
        "beq t5,t5,1f\naddi t5,zero,-1\n"
        "1: sw t5,0(%1)\nlw t3,0(%1)\n"
        "addi t2,t2,1\nadd t4,t3,t2\n"
        "nop\nnop\nsw t1,0(%0)\n"
        :: "r"(&CONTROL),"r"(&value) : "t0","t1","t2","t3","t4","t5","memory");
}
static void line(const char *s,unsigned color) { term_print(s,color); term_newline(); }
void trace_command(const char *arg) {
    if (net_busy() || fs_busy() || ask_busy()) { line("Busy",ERROR_TEXT); return; }
    if (eq(arg,"clear")) { CONTROL=0; line("Trace cleared",RESULT); return; }
    if (eq(arg,"first") || eq(arg,"last")) {
        unsigned front=eq(arg,"first");
        CONTROL=front?3:4;
        line(front?"App trace: first 256 cycles":"App trace: last 256 cycles",RESULT);
        return;
    }
    if (eq(arg,"demo")) demo();
    else if (*arg) { line("Usage: trace [demo|first|last|clear]",ERROR_TEXT); return; }
    unsigned status=CONTROL;
    count=status&511;
    if (!count || count>256) { line("No trace. Try trace demo",ERROR_TEXT); return; }
    oldest=(status>>9)&255;
    base=CYCLES-count;
    active=1;
    first=selected=playing=stalls=flushes=forwards=0;
    for (unsigned i=0;i<count;++i) {
        unsigned f=word(i,2)>>16;
        if (f&STALL) { if (!stalls) selected=i; ++stalls; }
        if (f&FLUSH) ++flushes;
        if (f&FWD) ++forwards;
    }
    first=selected>5?selected-5:0;
    if (count>LINES && first>count-LINES) first=count-LINES;
    term_prompt(); term_overlay(1);
    for (unsigned i=0;i<29;++i) clear_row(i);
    term_notice("Pipeline    REPLAY");
    text(0,1,!(status&(1<<17))?"ROM DEMO":status&(1<<18)?"APP FIRST":"APP LAST",PROMPT);
    text(0,17,"Sample        /",NORMAL); decimal(0,34,count,3,RESULT);
    text(0,39,"Cycle",NORMAL);
    text(1,1,"Window     stalls        flushes        forwarded",NORMAL);
    decimal(1,21,stalls,3,ERROR_TEXT); decimal(1,35,flushes,3,ERROR_TEXT);
    decimal(1,53,forwards,3,RESULT);
    text(3,1," IDX   IF     ID     EX     MEM    WB     OP     EVENT",PROMPT);
    text(24,1,"PC in hex    ----- bubble    FWD bypass    WB register write",NORMAL);
    text(26,1,"Arrows step    PgUp/Dn page    Home/End    N/P stall or flush",PROMPT);
    text(27,1,"Space play / pause     Esc return",PROMPT);
    draw();
    VGA_CURSOR=VGA_ENABLED|VGA_HIDE_CURSOR;
}
void trace_latest(void) {
    trace_command((CONTROL&511) ? "":"demo");
}
int trace_active(void) { return active; }
int trace_key(unsigned event) {
    if (!active) return 0;
    unsigned k=event&255;
    if (k==ESC || ((event&CTRL) && (k|32)=='c')) {
        active=playing=0; term_overlay(0); return 1;
    }
    if (k==' ') {
        playing=count>1 && !playing;
        if (playing && selected==count-1) selected=0;
        last_ms=MILLIS;
    } else {
        if (k==HOME) selected=0;
        else if (k==END) selected=count-1;
        else if (k==LEFT || k==UP || k==KEY_PAGE_UP) {
            unsigned d=k==KEY_PAGE_UP?LINES:1;
            selected=selected>d?selected-d:0;
        } else if (k==RIGHT || k==DOWN || k==KEY_PAGE_DOWN) {
            selected+=k==KEY_PAGE_DOWN?LINES:1;
            if (selected>=count) selected=count-1;
        } else if ((k|32)=='n' || (k|32)=='p') {
            unsigned n=selected;
            for (unsigned i=0;i<count;++i) {
                if ((k|32)=='n') n=n+1==count?0:n+1;
                else n=n?n-1:count-1;
                if ((word(n,2)>>16)&(STALL|FLUSH)) { selected=n; break; }
            }
        } else return 1;
        playing=0;
    }
    draw();
    return 1;
}
void trace_poll(void) {
    if (playing && MILLIS-last_ms>=300) {
        last_ms=MILLIS;
        if (selected+1<count) ++selected;
        if (selected+1>=count) playing=0;
        draw();
    }
}
