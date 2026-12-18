#include "ask.h"
#include "boot.h"
#include "editor.h"
#include "fs.h"
#include "media.h"
#include "net.h"
#include "terminal.h"

static int equal(const char *a, const char *b) {
    while (*a && *a == *b) { ++a; ++b; }
    return *a == *b;
}

static char *skip_spaces(char *s) {
    while (*s == ' ') ++s;
    return s;
}

static void fib(const char *arg) {
    unsigned n = 0;
    const char *p = arg;
    while (*p >= '0' && *p <= '9') {
        n = (n << 3) + (n << 1) + (unsigned)(*p++ - '0');
        if (n > 47) break;
    }
    if (arg == p || *p || n > 47) {
        term_print("Usage: fib n (0..47)", ERROR_TEXT);
        return;
    }
    uint32_t a = 0, b = 1;
    for (unsigned i = 0; i < n; ++i) {
        uint32_t next = a + b;
        a = b;
        b = next;
    }
    term_unsigned(a);
}

static void execute(char *line) {
    char *cmd = skip_spaces(line);
    char *end = cmd;
    while (*end) ++end;
    while (end > cmd && end[-1] == ' ') *--end = 0;
    if (!*cmd) return;

    char *arg = cmd;
    while (*arg && *arg != ' ') ++arg;
    if (*arg) *arg++ = 0;
    arg = skip_spaces(arg);
    if (equal(cmd, "help")) {
        if (*arg) {
            term_print("Usage: help", ERROR_TEXT);
        } else {
            static const char *const lines[] = {
                "Available commands:",
                "  help     Show this command list",
                "  hello    Print a greeting",
                "  time     Show uptime in seconds",
                "  fib N    Print Fibonacci number N (0..47)",
                "  net      status|stats|echo TEXT|test [N]|connect|probe|cancel",
                "  keys     Editing and scrollback shortcuts",
                "  pwd      ls [path] | cd path | cat file | mkdir path",
                "  edit     edit file   Ctrl+S save   Esc close",
                "  view     view image.png    bars: VGA test pattern",
                "  play     play [10|20|30] file.gif|mp4   Space pause   Esc exit",
                "  ask      Codex   Y apply edits / N discard   ask /new reset",
                "  askfile  Review FILE before sending   asksave NAME.txt",
                "  build    build NAME | load NAME | run NAME | netboot NAME",
                "           Targets: demo, ok, loop    Esc cancels transfers"
            };
            for (unsigned i = 0; i < sizeof lines / sizeof lines[0]; ++i) {
                if (i) term_newline();
                term_print(lines[i], RESULT);
            }
        }
    } else if (equal(cmd, "keys")) {
        term_print("Arrows Home End Delete  Shift: select  Ctrl+Left/Right: word", RESULT);
        term_newline();
        term_print("Ctrl+A/C/X/V: select/copy/cut/paste  Ctrl+C: cancel", RESULT);
        term_newline();
        term_print("PgUp/PgDn: scroll  Ctrl+Shift+Up: browse  Esc: return", RESULT);
    } else if (equal(cmd, "net")) {
        if (ask_busy() && equal(arg,"cancel")) ask_cancel();
        else if (ask_busy() && !equal(arg,"status") && !equal(arg,"stats")) term_print("Busy",ERROR_TEXT);
        else net_command(arg);
        if (equal(arg,"stats")) media_stats();
    } else if (equal(cmd, "hello") && !*arg) {
        term_print("Hello World!", RESULT);
    } else if (equal(cmd, "time") && !*arg) {
        uint32_t seconds = TIMER_SECONDS;
        term_print("Uptime: ", RESULT);
        term_unsigned(seconds);
        term_print(" s", RESULT);
    } else if (equal(cmd, "fib")) {
        fib(arg);
    } else {
        if (boot_command(cmd,arg) || ask_command(cmd,arg)) return;
        if (ask_busy() && !equal(cmd,"pwd")) term_print("Busy",ERROR_TEXT);
        else if (media_command(cmd,arg) || fs_command(cmd,arg)) return;
        else term_print("Unknown Command", ERROR_TEXT);
    }
    term_newline();
}

static void handle(unsigned event) {
    if (boot_key(event) || media_key(event) || fs_key(event) || term_navigate(event) || ask_key(event)) return;
    unsigned old = edit.len;
    int append = old==edit.pos && old==edit.anchor && !(event&CTRL) &&
                 (event&255)>=' ' && (event&255)<='~';
    switch (editor_key(event)) {
    case SUBMIT: {
        char cmd[LINE_SIZE];
        for (unsigned i=0; i<=edit.len; ++i) cmd[i]=edit.text[i];
        term_finish(1);
        editor_commit();
        execute(cmd);
        term_prompt();
        break;
    }
    case INTERRUPT:
        if (!net_cancel()) {
            edit.len=0;
            editor_commit();
            term_render(0);
        }
        break;
    case TOO_LONG: term_notice("Input limit: 127 bytes"); break;
    case REDRAW: term_render(append ? old : 0); break;
    default: break;
    }
}

int main(void) {
    terminal_init();
    boot_init();
    term_prompt();
    for (;;) {
        unsigned event;
        for (unsigned i=0; i<4 && key_poll(&event); ++i) handle(event);
        net_poll();
        fs_poll();
        media_poll();
        ask_poll();
        boot_poll();
        if (!term_paused() && net_ready()) {
            term_finish(0);
            net_print();
            term_newline();
            term_prompt();
        }
    }
}
