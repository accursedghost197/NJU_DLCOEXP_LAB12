#include "terminal.h"
#include "editor.h"

enum { WIDTH=68, ROWS=29, RING=127, TITLE_ROW=127 };
static unsigned oldest, last, top, column, prompt, drawn;
static unsigned answer_col;
static unsigned char wrapped[RING];
static int browsing, notice;
struct point { unsigned row, col; };
static struct point focus, mark;

static unsigned physical(unsigned row) {
    unsigned n = oldest + row;
    return n >= RING ? n-RING : n;
}

static void put(unsigned row, unsigned col, unsigned cell) {
    TEXT_CELLS[(physical(row)<<7) + 1 + col] = cell;
}

static unsigned get(unsigned row, unsigned col) {
    unsigned index = (physical(row)<<7) + 1 + col;
    return (TEXT_WORDS[index>>1] >> ((index&1)<<4)) & 65535;
}

static void clear(unsigned row) {
    for (unsigned i=0; i<35; ++i) TEXT_WORDS[(row<<6)+i] = 0x00200020;
}

static unsigned bottom(void) { return last < ROWS ? 0 : last+1-ROWS; }

static void cursor(unsigned row, unsigned col) {
    VGA_FIRST_ROW = physical(top);
    VGA_CURSOR = VGA_ENABLED | ((!browsing && top != bottom()) ? VGA_HIDE_CURSOR:0)
                 | (physical(row)<<7) | (col+1);
}

void term_notice(const char *s) {
    notice = *s!=0;
    for (unsigned i=43; i<69; ++i)
        TEXT_CELLS[(TITLE_ROW<<7)+i] = (TITLE<<8) | (*s ? *s++ : ' ');
}

void term_clear(void) {
    VGA_CURSOR = 0;
    oldest=last=top=column=prompt=drawn=answer_col=0;
    browsing=notice=0;
    for (unsigned i=0;i<RING;++i) wrapped[i]=0;
    for (unsigned i=0;i<ROWS; ++i) clear(i);
    term_notice("");
}

void terminal_init(void) {
    term_clear();
    for (unsigned i=0; i<35; ++i) TEXT_WORDS[(TITLE_ROW<<6)+i] = 0x04200420;
    const char *s = "terminal";
    for (unsigned i=0; s[i]; ++i) TEXT_CELLS[(TITLE_ROW<<7)+1+i] = (TITLE<<8)|s[i];
}

// Only advance while viewing live output. This keeps the selection stable.
static void advance(int soft) {
    wrapped[physical(last)] = soft;
    if (last == RING-1) {
        oldest = physical(1);
        if (prompt) --prompt;
    } else ++last;
    wrapped[physical(last)] = 0;
    clear(physical(last));
    top = bottom();
    VGA_FIRST_ROW = physical(top);
    column = 0;
}

void term_newline(void) { advance(0); }

void term_put(char ch, enum text_style style) {
    put(last, column, (style<<8)|(unsigned char)ch);
    if (++column == WIDTH) advance(1);
}

void term_print(const char *text, enum text_style style) {
    while (*text) term_put(*text++, style);
}

void term_unsigned(uint32_t value) {
    static const uint32_t powers[] = {
        1000000000u, 100000000u, 10000000u, 1000000u, 100000u,
        10000u, 1000u, 100u, 10u, 1u
    };
    unsigned started = 0;
    for (unsigned i = 0; i < sizeof powers / sizeof powers[0]; ++i) {
        char digit = '0';
        while (value >= powers[i]) { value -= powers[i]; ++digit; }
        if (started || digit != '0' || powers[i] == 1) {
            term_put(digit, RESULT);
            started = 1;
        }
    }
}


static void edit_cursor(void) {
    unsigned p = edit.pos + 2;
    cursor(prompt + (p >= WIDTH), p >= WIDTH ? p-WIDTH : p);
}

void term_render(unsigned start) {
    if (edit.len >= 66 && last == prompt) advance(1);
    if (edit.len < 66 && last > prompt) {
        --last;
        wrapped[physical(last)] = 0;
        top = bottom();
    }
    unsigned lo=edit.pos, hi=edit.anchor;
    if (lo>hi) { unsigned t=lo; lo=hi; hi=t; }
    for (unsigned i=start; i<drawn || i<edit.len; ++i) {
        unsigned cell = i < edit.len ? (unsigned char)edit.text[i] : ' ';
        if (i>=lo && i<hi) cell |= 0x800;
        put(prompt+(i>=66), i>=66 ? i-66 : i+2, cell);
    }
    drawn = edit.len;
    edit_cursor();
}

void term_prompt(void) {
    prompt = last;
    drawn = 0;
    put(prompt,0,(PROMPT<<8)|'>');
    put(prompt,1,(PROMPT<<8)|' ');
    term_render(0);
}

void term_finish(int keep) {
    answer_col=0;
    if (keep) {
        if (edit.anchor != edit.pos) { edit.anchor = edit.pos; term_render(0); }
        term_newline();
    } else {
        if (last != prompt) clear(physical(last));
        last = prompt;
        top = bottom();
        wrapped[physical(last)] = 0;
        clear(physical(last));
        column = 0;
    }
}

// The live prompt stays below a partial line. Any intervening submission
// clears answer_col, so an unrelated local result can never be overwritten.
void term_answer(const unsigned char *text,unsigned length,int streaming) {
    unsigned resume=answer_col;
    term_finish(0);
    if (resume && last) { --last; column=resume; }
    for (unsigned i=0;i<length;++i) {
        if (text[i]=='\n') term_newline();
        else term_put(text[i],RESULT);
    }
    if (streaming) answer_col=column;
    if (column) term_newline();
    term_prompt();
}

int key_poll(unsigned *event) {
    if (!KEY_READY) return 0;
    *event = KEY_DATA;
    KEY_POP = 1;
    return 1;
}

int term_paused(void) { return browsing || top != bottom(); }

static int before(struct point a, struct point b) {
    return a.row < b.row || (a.row == b.row && a.col < b.col);
}

// Moving one endpoint toggles just the interval it crossed. Copying skips
// padding at hard line ends but preserves spaces across soft wraps.
static void range(struct point a, struct point b, int copy) {
    if (before(b,a)) { struct point t=a; a=b; b=t; }
    unsigned n=0;
    for (unsigned r=a.row; r<=b.row; ++r) {
        unsigned lo = r==a.row ? a.col : 0, hi = r==b.row ? b.col : WIDTH;
        int hard = !wrapped[physical(r)];
        if (copy && hard)
            while (hi>lo && (get(r,hi-1)&255)==' ') --hi;
        for (unsigned i=lo; i<hi; ++i) {
            unsigned cell=get(r,i);
            if (!copy) put(r,i,cell^0x800);
            else if (n < CLIP_SIZE-1) clipboard[n++]=(char)cell;
            else goto full;
        }
        if (copy && hard && r<b.row) {
            if (n == CLIP_SIZE-1) goto full;
            clipboard[n++]='\n';
        }
    }
    if (copy) { clipboard[n]=0; term_notice("Copied"); }
    return;
full:
    clipboard[n]=0;
    term_notice("Clipboard truncated");
}

int term_navigate(unsigned event) {
    if (notice && !browsing) term_notice("");
    unsigned k=event&255;
    int page = k==KEY_PAGE_UP || k==KEY_PAGE_DOWN;
    if (!browsing && k==UP && (event&(CTRL|SHIFT))==(CTRL|SHIFT)) {
        browsing=1;
        focus.row = top!=bottom() ? top : (prompt ? prompt-1 : 0);
        if (focus.row<top) focus.row=top;
        focus.col=0;
        mark=focus;
        term_notice("Browse  Esc to return");
        cursor(focus.row,0);
        return 1;
    }
    if (!browsing) {
        if (page || top!=bottom()) {
            if (k==KEY_PAGE_UP) top = top>ROWS ? top-ROWS : 0;
            else if (k==KEY_PAGE_DOWN && top+ROWS < bottom()) top+=ROWS;
            else top=bottom();
            edit_cursor();
        }
        return page;
    }
    if (k==ESC || ((event&CTRL) && (k|32)=='c' &&
        focus.row==mark.row && focus.col==mark.col)) {
        range(mark,focus,0);
        browsing=0;
        top=bottom();
        term_notice("");
        edit_cursor();
        return 1;
    }
    if ((event&CTRL) && (k|32)=='c') { range(mark,focus,1); return 1; }
    struct point from=focus;
    switch (k) {
    case HOME: focus.col=0; break;
    case END: focus.col=WIDTH; break;
    case LEFT:
        if (focus.col) --focus.col;
        else if (focus.row) { --focus.row; focus.col=WIDTH-1; }
        break;
    case RIGHT:
        if (focus.col<WIDTH) ++focus.col;
        else if (focus.row<last) { ++focus.row; focus.col=0; }
        break;
    case UP: case KEY_PAGE_UP:
        focus.row = focus.row > (page ? ROWS:1) ? focus.row-(page ? ROWS:1):0;
        break;
    case DOWN: case KEY_PAGE_DOWN:
        focus.row += page ? ROWS:1;
        if (focus.row>last) focus.row=last;
        break;
    default: return 1;
    }
    if (event&SHIFT) range(from,focus,0);
    else { range(mark,from,0); mark=focus; }
    if (focus.row<top) top=focus.row;
    if (focus.row>=top+ROWS) top=focus.row+1-ROWS;
    cursor(focus.row,focus.col);
    return 1;
}

// Park the 29 visible document rows in the unused columns of the
// 128-cell stride. This preserves every history row without a RAM copy.
void term_overlay(int open) {
    VGA_CURSOR=0;
    for (unsigned r=0; r<ROWS; ++r) {
        unsigned a=r<<6;
        unsigned b=(r<<7)+35;
        for (unsigned i=0;i<35;++i) {
            unsigned slot=b+i+(i>=29 ? 35:0);
            if (open) TEXT_WORDS[slot]=TEXT_WORDS[a+i];
            else TEXT_WORDS[a+i]=TEXT_WORDS[slot];
        }
    }
    if (open) VGA_FIRST_ROW=0;
    else { term_notice(""); edit_cursor(); }
}
