#include "shell.h"
#include "terminal.h"
#include "editor.h"
#include "fs.h"
#include "net.h"
#include "ask.h"
#include "perf.h"
#include "trace.h"
#include "desktop.h"
#include "boot.h"

static const struct command { const char *name,*usage; } commands[]={
    {"help","help [COMMAND]       List commands or show usage"},
    {"keys","keys                 Editing and scrollback shortcuts"},
    {"hello","hello                Print a greeting"},
    {"time","time [sync]          Uptime or sample laptop local time"},
    {"fib","fib N                Fibonacci, 0..47"},
    {"calc","calc EXPR            Signed integers, + - * / % ( )"},
    {"history","history              Last eight submitted commands"},
    {"clear","clear                Clear display and scrollback (Ctrl+L)"},
    {"sysinfo","sysinfo              Hardware, memory, link and uptime"},
    {"theme","theme dark|amber|green"},
    {"io","io [watch]           Inspect board, M mirror, C clear, Esc exit"},
    {"sw","sw                   Read all switches (SW0 reset, SW1 auto)"},
    {"btn","btn [clear]          Held and sticky keys, bits 0..4 C U D L R"},
    {"led","led [HEX|on|off]     Read or set 16 LEDs"},
    {"seg","seg [HEX [DP]|off]   Eight hex digits, optional dot mask"},
    {"desktop","desktop              Open the graphical launcher"},
    {"files","files [DIR]          Browse the shared folder"},
    {"trace","trace [demo|first|last|clear]  Replay pipeline cycles"},
    {"top","top                  Space pause, R reset, T test, Esc exit"},
    {"bench","bench [fib|sort|matrix|crc|copy|pipe]    Run CPU tests"},
    {"net","net status|stats|connect|probe|echo [TEXT]|test [1..1000]|cancel"},
    {"ping","ping host            UDP echo and round-trip time"},
    {"pwd","pwd                  Print working directory"},
    {"ls","ls [PATH]            List a directory"},
    {"cd","cd [PATH]            Change directory, default /"},
    {"mkdir","mkdir PATH           Create one directory"},
    {"cat","cat FILE             Space next page, Esc close"},
    {"edit","edit FILE            Ctrl+S save, Ctrl+Z/Y undo/redo, Esc close"},
    {"grep","grep WORD FILE       Find lines in ASCII text"},
    {"cp","cp SRC DEST          Copy file to a new name"},
    {"mv","mv SRC DEST          Move file to a new name"},
    {"rm","rm FILE              Review and confirm with Y or N"},
    {"audio","audio                Music studio, SW15 sound, Ctrl+C exits"},
    {"bars","bars                 Offline VGA test, Esc close"},
    {"ddr","ddr                  DDR2 calibration and wallpaper"},
    {"wall","wall FILE | off      Set or clear desktop background"},
    {"view","view FILE            View image, Esc close"},
    {"play","play [hd|10|20|30] FILE   GIF or video, Space pause, Esc exit"},
    {"ask","ask QUESTION | ask + FOLLOWUP | ask /new   Y/N review edits"},
    {"askfile","askfile FILE         Y/N confirm sending text"},
    {"asksave","asksave NAME.txt     Save completed answer in /notes"},
    {"apps","apps                 List C++ programs in /src and samples"},
    {"new","new NAME             Create /src/NAME.cpp from a starter"},
    {"src","src NAME             Edit /src/NAME.cpp, Ctrl+S saves"},
    {"build","build NAME           Recompile /src/NAME.cpp"},
    {"load","load NAME            Download and verify image"},
    {"run","run NAME             Run a loaded image offline"},
    {"netboot","netboot NAME         Build if changed, load and run"}
};
#define COUNT(a) (sizeof(a)/sizeof((a)[0]))
static int eq(const char *a,const char *b) {
    while (*a && *a==*b) { ++a; ++b; }
    return *a==*b;
}
static int prefix(const char *s,const char *p,unsigned n) {
    while (n--) if (!*s || *s++!=*p++) return 0;
    return 1;
}
static void line(const char *s,enum text_style color) {
    term_print(s,color);
    term_newline();
}
static void help(const char *arg) {
    if (*arg) {
        for (unsigned i=0;i<COUNT(commands);++i)
            if (eq(arg,commands[i].name)) { line(commands[i].usage,RESULT); return; }
        line("Usage: help [COMMAND]",ERROR_TEXT);
        return;
    }
    static const char *const menu[]={
        "TERMINAL    Tab complete    help COMMAND    keys shortcuts",
        "  hello      Greet              time [sync]     Clock",
        "  fib N      Fibonacci          calc EXPR       Integer math",
        "  history    Recall with Up     clear           Clear screen",
        "  theme      dark amber green   sysinfo         Board status",
        "PERF        top    bench [fib|sort|matrix|crc|copy|pipe]",
        "  trace [demo|first|last|clear]     Replay pipeline cycles",
        "BOARD       io [watch]    sw    btn [clear]    led HEX    seg HEX",
        "NETWORK     net status | stats | connect | probe | cancel",
        "  net echo TEXT    net test [N]    ping host",
        "FILES       pwd    ls    cd    mkdir    cat    edit",
        "  cp SRC DEST    mv SRC DEST    rm FILE    grep WORD FILE",
        "MEDIA     ddr  wall FILE  bars  view FILE  play [hd] FILE  audio",
        "  Space pause / resume     Esc exit     desktop    files [DIR]",
        "CODEX       ask QUESTION       ask + MORE         ask /new",
        "  askfile FILE    asksave NAME.txt    Y/N review changes",
        "RV32I       build NAME    load NAME    run NAME    netboot NAME",
        "  apps      new NAME    src NAME    Tab completes program names"
    };
    for (unsigned i=0;i<COUNT(menu);++i) line(menu[i],menu[i][0]==' ' ? NORMAL:PROMPT);
}
static void system_info(void) {
    line("SYSTEM     Nexys A7-100T    RV32I    5 stages    25 MHz",PROMPT);
    line("Terminal   64 KiB ROM       64 KiB RAM",RESULT);
    line("Audio      RV32IM 50 MHz    64/128 KiB        22050 Hz   SW15",RESULT);
    line("Apps       32 KiB code      32 KiB data       5 s watchdog",RESULT);
    line("Video      640x480 VGA      68x29 text        ddr for status",RESULT);
    term_print("Uptime     ",RESULT); term_unsigned(TIMER_SECONDS);
    term_print(" s   cwd ",RESULT); line(fs_cwd(),NORMAL);
    net_command("status"); term_newline();
}
int shell_command(const char *cmd,const char *arg) {
    if (eq(cmd,"help")) help(arg);
    else if (eq(cmd,"desktop") || eq(cmd,"files")) desktop_open(eq(cmd,"files"),arg);
    else if (eq(cmd,"trace")) trace_command(arg);
    else if (eq(cmd,"calc")) {
        int32_t value;
        const char *error=calculate(arg,&value);
        if (error) line(error,ERROR_TEXT);
        else {
            if (value<0) term_put('-',RESULT);
            term_unsigned(value<0 ? 0u-(unsigned)value:(unsigned)value);
            term_newline();
        }
    } else if (eq(cmd,"clear") && !*arg) term_clear();
    else if (eq(cmd,"history") && !*arg) {
        unsigned index=1;
        for (int i=7;i>=0;--i) {
            const char *s=editor_history(i);
            if (s) { term_unsigned(index++); term_print("  ",PROMPT); line(s,NORMAL); }
        }
    } else if (eq(cmd,"sysinfo") && !*arg) system_info();
    else if (eq(cmd,"theme")) {
        if (eq(arg,"dark")) VGA_THEME=0;
        else if (eq(arg,"amber")) VGA_THEME=1;
        else if (eq(arg,"green")) VGA_THEME=2;
        else { line("Usage: theme dark|amber|green",ERROR_TEXT); return 1; }
        term_print("Theme ",RESULT); line(arg,RESULT);
    } else if (eq(cmd,"bench") || eq(cmd,"top")) {
        if (ask_busy() || fs_busy() || net_busy()) line("Busy",ERROR_TEXT);
        else if (eq(cmd,"bench")) bench(arg);
        else if (*arg) line("Usage: top",ERROR_TEXT);
        else perf_open();
    } else if (eq(cmd,"ping")) {
        if (!eq(arg,"host")) line("Usage: ping host",ERROR_TEXT);
        else if (ask_busy() || fs_busy()) line("Busy",ERROR_TEXT);
        else { net_command("echo ping"); term_newline(); }
    } else return 0;
    return 1;
}

// A unique match completes the token. With ambiguity, extend only the
// shared prefix and show the choices without submitting the draft.
static void complete(unsigned start,const char *const *list,unsigned size) {
    unsigned n=edit.pos-start, common=0, matches=0;
    const char *best=0;
    for (unsigned i=0;i<size;++i) {
        const char *s=list ? list[i]:commands[i].name;
        if (!prefix(s,edit.text+start,n)) continue;
        if (!matches++) { best=s; while (s[common]) ++common; }
        else { unsigned k=n; while (k<common && best[k]==s[k]) ++k; common=k; }
    }
    if (!matches) { term_notice("No match"); return; }
    if (matches>1) {
        term_finish(0);
        for (unsigned i=0;i<size;++i) {
            const char *s=list ? list[i]:commands[i].name;
            if (prefix(s,edit.text+start,n)) { term_print(s,RESULT); term_print("  ",NORMAL); }
        }
        term_newline(); term_prompt();
    }
    while (n<common) editor_key(best[n++]);
    if (!list && matches==1) editor_key(' ');
    term_render(0);
}
void shell_tab(void) {
    static const char *const net[]={"status","stats","connect","probe","echo","test","cancel"};
    static const char *const themes[]={"dark","green","amber"};
    static const char *const kernels[]={"fib","sort","matrix","crc","copy","pipe"};
    static const char *const apps[]={"demo","ok","loop","panel"};
    static const char *const traces[]={"demo","first","last","clear"};
    static const char *const watch[]={"watch"}, *const leds[]={"on","off"};
    static const char *const clear[]={"clear"};
    if (edit.pos!=edit.len || edit.anchor!=edit.pos) { term_notice("Tab at end of line"); return; }
    unsigned start=0;
    while (edit.text[start]==' ') ++start;
    unsigned end=start;
    while (edit.text[end] && edit.text[end]!=' ') ++end;
    if (!edit.text[end]) { complete(start,0,COUNT(commands)); return; }
    char cmd[LINE_SIZE];
    for (unsigned i=start;i<end;++i) cmd[i-start]=edit.text[i];
    cmd[end-start]=0;
    while (edit.text[end]==' ') ++end;
    if (eq(cmd,"help")) complete(end,0,COUNT(commands));
    else if (eq(cmd,"trace")) complete(end,traces,COUNT(traces));
    else if (eq(cmd,"io")) complete(end,watch,1);
    else if (eq(cmd,"btn")) complete(end,clear,1);
    else if (eq(cmd,"led")) complete(end,leds,2);
    else if (eq(cmd,"seg")) complete(end,leds+1,1);
    else if (eq(cmd,"net")) complete(end,net,COUNT(net));
    else if (eq(cmd,"bench")) complete(end,kernels,COUNT(kernels));
    else if (eq(cmd,"theme")) complete(end,themes,COUNT(themes));
    else if (eq(cmd,"run") && boot_loaded()) {
        const char *loaded=boot_loaded();
        complete(end,&loaded,1);
    } else if (eq(cmd,"src") || eq(cmd,"build") || eq(cmd,"load") || eq(cmd,"run") || eq(cmd,"netboot")) {
        if (ask_busy() || fs_busy() || net_busy()) term_notice("Busy");
        else if (net_session()) fs_program_complete(edit.text+end);
        else complete(end,apps,COUNT(apps));
    } else {
        char *arg=edit.text+end;
        int pair=eq(cmd,"cp") || eq(cmd,"mv") || eq(cmd,"grep");
        if (pair) {
            char *second=arg;
            while (*second && *second!=' ') ++second;
            if (*second) { while (*second==' ') ++second; arg=second; }
            else if (eq(cmd,"grep")) return;
        }
        if (eq(cmd,"play") && arg[0]=='h' && arg[1]=='d' && arg[2]==' ') arg+=3;
        if (eq(cmd,"play") && *arg>='1' && *arg<='3' && arg[1]=='0' && arg[2]==' ') arg+=3;
        if (pair || eq(cmd,"files") || eq(cmd,"cd") || eq(cmd,"ls") || eq(cmd,"cat") || eq(cmd,"edit") ||
            eq(cmd,"mkdir") || eq(cmd,"rm") || eq(cmd,"wall") || eq(cmd,"view") || eq(cmd,"play") || eq(cmd,"askfile")) {
            if (ask_busy() || fs_busy() || net_busy()) term_notice("Busy");
            else fs_complete(arg,eq(cmd,"cd") || eq(cmd,"files"));
        } else term_notice("No completion here");
    }
}
