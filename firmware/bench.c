#include "perf.h"
#include "terminal.h"

static volatile unsigned input=40;
static unsigned fib(void) {
    unsigned n=input,a=0,b=1;
    while (n--) { unsigned next=a+b; a=b; b=next; }
    return a;
}
static unsigned sort(void) {
    volatile unsigned a[32];
    for (unsigned i=0;i<32;++i) a[i]=31-i;
    for (unsigned n=31;n;--n)
        for (unsigned i=0;i<n;++i) {
            unsigned x=a[i],y=a[i+1];
            if (x>y) { a[i]=y; a[i+1]=x; }
        }
    for (unsigned i=0;i<32;++i) if (a[i]!=i) return 0;
    return 1;
}
static unsigned matrix(void) {
    volatile unsigned a[4][4],b[4][4],c[4][4];
    for (unsigned i=0;i<4;++i)
        for (unsigned j=0;j<4;++j) { a[i][j]=4*i+j+1; b[i][j]=4*j+i+1; }
    for (unsigned i=0;i<4;++i)
        for (unsigned j=0;j<4;++j) {
            unsigned s=0;
            for (unsigned k=0;k<4;++k) s+=a[i][k]*b[k][j];
            c[i][j]=s;
        }
    static const unsigned expected[4][4]={
        {30,70,110,150},{70,174,278,382},{110,278,446,614},{150,382,614,846}
    };
    for (unsigned i=0;i<4;++i)
        for (unsigned j=0;j<4;++j) if (c[i][j]!=expected[i][j]) return 0;
    return 1;
}
static unsigned crc(void) {
    static const volatile char data[]="123456789";
    unsigned c=~0u;
    for (unsigned i=0;i<9;++i) {
        c^=data[i];
        for (unsigned j=0;j<8;++j) c=(c>>1)^((0u-(c&1))&0xedb88320u);
    }
    return ~c;
}
static unsigned copy(void) {
    volatile unsigned src[256],dst[256];
    for (unsigned i=0;i<256;++i) src[i]=i^0x55aa;
    for (unsigned i=0;i<256;++i) dst[i]=src[i];
    for (unsigned i=0;i<256;++i) if (dst[i]!=(i^0x55aa)) return 0;
    return 1;
}

// Identical instruction mix. Only the position of the independent ADDI
// differs. The early-clobber constraints keep the address live throughout.
#define PIPE_KERNEL(name, sequence) \
static unsigned name(void) { \
    unsigned sum=0,i=0; \
    __asm__ volatile (".rept 32\n\tlw t0,0(%2)\n\t" sequence ".endr\n" \
        : "+&r"(sum), "+&r"(i) : "r"(&input) : "t0","memory"); \
    return sum+i; \
}
#define USE "add %0,%0,t0\n\t"
#define STEP "addi %1,%1,1\n\t"
PIPE_KERNEL(dependent,USE STEP)
PIPE_KERNEL(scheduled,STEP USE)

static const struct kernel {
    const char *name;
    unsigned (*run)(void);
    unsigned expected;
} tests[]={
    {"fib",fib,102334155},{"sort",sort,1},{"matrix",matrix,1},
    {"crc",crc,0xcbf43926},{"copy",copy,1},
    {"load-use",dependent,1312},{"scheduled",scheduled,1312}
};
static int same(const char *a,const char *b) {
    while (*a && *a==*b) { ++a; ++b; }
    return *a==*b;
}
static void field(uint32_t v,unsigned width) {
    for (unsigned t=v;t>=10 && width>1;t/=10) --width;
    while (width>1) { term_put(' ',NORMAL); --width; }
    term_unsigned(v);
}
static void fixed(unsigned n) {
    term_unsigned(n/100); term_put('.',RESULT);
    term_put('0'+n/10%10,RESULT); term_put('0'+n%10,RESULT);
}
static unsigned measure(const struct kernel *k,struct sample *s) {
    unsigned (*run)(void)=k->run;
    __asm__ volatile ("" : "+r"(run) :: "memory");
    SNAP_A[0]=1;
    unsigned result=run();
    __asm__ volatile ("" : "+r"(result) :: "memory");
    SNAP_B[0]=1;
    for (unsigned i=0;i<COUNTERS;++i) s->v[i]=SNAP_B[i]-SNAP_A[i];
    return result==k->expected && s->v[RETIRED] && s->v[CYCLES]>=s->v[RETIRED];
}
void bench(const char *arg) {
    unsigned ran=0,previous=0,previous_stall=0;
    for (unsigned i=0;i<sizeof tests/sizeof *tests;++i) {
        const struct kernel *k=&tests[i];
        if (*arg && !same(arg,i<5 ? k->name:"pipe")) continue;
        if (!ran++) {
            term_print("KERNEL         CYCLES     INSTR    CPI    STALL    FLUSH    CHECK",PROMPT);
            term_newline();
        }
        struct sample s;
        unsigned pass=measure(k,&s);
        const uint32_t *v=s.v;
        if (i==6) pass=pass && previous_stall==v[STALL]+32 && previous==v[CYCLES]+32;
        unsigned n=0;
        while (k->name[n]) term_put(k->name[n++],NORMAL);
        while (n++<11) term_put(' ',NORMAL);
        field(v[CYCLES],10); field(v[RETIRED],10);
        term_print("   ",NORMAL); fixed(ratio(v[CYCLES],v[RETIRED],100));
        field(v[STALL],9); field(v[FLUSH],9);
        term_print(pass?"    PASS":"    FAIL",pass?RESULT:ERROR_TEXT);
        term_newline();
        if (i==6) {
            term_print("Scheduling saved ",PROMPT);
            term_unsigned(previous>v[CYCLES] ? previous-v[CYCLES] : 0);
            term_print(" cycles for 32 loads",PROMPT);
            term_newline();
        }
        previous=v[CYCLES];
        previous_stall=v[STALL];
    }
    if (!ran) { term_print("Usage: bench [fib|sort|matrix|crc|copy|pipe]",ERROR_TEXT); term_newline(); }
}
