#include "editor.h"

struct line edit;
char clipboard[CLIP_SIZE];
static struct line draft;
static char history[8][LINE_SIZE];
static unsigned next, count, depth, preferred;

static unsigned copy(char *dest, const char *src) {
    unsigned n = 0;
    while (src[n]) { dest[n] = src[n]; ++n; }
    dest[n] = 0;
    return n;
}

static void restore(struct line *dest, const struct line *src) {
    dest->len = copy(dest->text, src->text);
    dest->pos = src->pos;
    dest->anchor = src->anchor;
}

void editor_commit(void) {
    if (edit.len) {
        copy(history[next], edit.text);
        next = (next + 1) & 7;
        if (count < 8) ++count;
    }
    preferred = depth = edit.pos = edit.anchor = edit.len = 0;
    edit.text[0] = 0;
}

const char *editor_history(unsigned age) {
    return age<count ? history[(next-1-age)&7] : 0;
}

static void recall(int older) {
    if (older) {
        if (depth == count) return;
        if (!depth) restore(&draft, &edit);
        ++depth;
    } else {
        if (!depth) return;
        if (!--depth) { restore(&edit, &draft); return; }
    }
    edit.len = copy(edit.text, history[(next - depth) & 7]);
    edit.anchor = edit.pos = edit.len;
}

static int word(char c) {
    return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') ||
           (c >= 'A' && c <= 'Z') || c == '_';
}

int copy_range(const char *text, unsigned lo, unsigned hi) {
    if (hi-lo>=CLIP_SIZE) return 0;
    for (unsigned i=lo;i<hi;++i) clipboard[i-lo]=text[i];
    clipboard[hi-lo]=0;
    return 1;
}

enum action edit_range(char *text, unsigned *len, unsigned lo, unsigned hi,
                       const char *insert, unsigned capacity, unsigned *cursor) {
    unsigned n=0, tail=*len-hi;
    while (insert[n]) ++n;
    if (lo+n+tail>capacity) return TOO_LONG;
    if (lo+n>hi) {
        for (unsigned i=tail;i;--i) text[lo+n+i-1]=text[hi+i-1];
    } else if (lo+n<hi) {
        for (unsigned i=0;i<tail;++i) text[lo+n+i]=text[hi+i];
    }
    for (unsigned i=0;i<n;++i) text[lo+i]=insert[i];
    *len=lo+n+tail;
    text[*len]=0;
    *cursor=lo+n;
    return REDRAW;
}

static enum action replace(unsigned lo, unsigned hi, const char *s) {
    unsigned n=0;
    char clean[LINE_SIZE];
    for (; *s; ++s) {
        char c=*s;
        if (c=='\r' || c=='\n') c=' ';
        if (c<' ' || c>'~') continue;
        if (n==LINE_SIZE-1) return TOO_LONG;
        clean[n++]=c;
    }
    clean[n]=0;
    enum action result=edit_range(edit.text,&edit.len,lo,hi,clean,LINE_SIZE-1,&edit.pos);
    if (result==REDRAW) edit.anchor=edit.pos;
    return result;
}

enum action editor_key(unsigned event) {
    unsigned k = event & 255, ctrl = event & CTRL, shift = event & SHIFT;
    unsigned p = edit.pos, a = edit.anchor, lo = p<a ? p:a, hi = p<a ? a:p;
    if (k != UP && k != DOWN) preferred = 0;
    if (ctrl && k < 128) {
        switch (k | 32) {
        case 'a': edit.anchor = 0; edit.pos = edit.len; return REDRAW;
        case 'x':
        case 'c':
            if (lo == hi) return (k|32)=='c' ? INTERRUPT : UNCHANGED;
            copy_range(edit.text,lo,hi);
            return (k|32)=='x' ? replace(lo,hi,"") : UNCHANGED;
        case 'v': return clipboard[0] ? replace(lo,hi,clipboard) : UNCHANGED;
        default: return UNCHANGED;
        }
    }
    switch (k) {
    case '\r': return SUBMIT;
    case ESC: edit.anchor = p; return REDRAW;
    case '\b':
    case DELETE_KEY:
        if (lo == hi) {
            if (k == '\b' && lo) --lo;
            else if (k == DELETE_KEY && hi < edit.len) ++hi;
            else return UNCHANGED;
        }
        return replace(lo,hi,"");
    case LEFT:
        if (!shift && lo != hi) p = lo;
        else if (ctrl) {
            while (p && !word(edit.text[p-1])) --p;
            while (p && word(edit.text[p-1])) --p;
        } else if (p) --p;
        break;
    case RIGHT:
        if (!shift && lo != hi) p = hi;
        else if (ctrl) {
            while (word(edit.text[p])) ++p;
            while (p < edit.len && !word(edit.text[p])) ++p;
        } else if (p < edit.len) ++p;
        break;
    case UP: case DOWN:
        // The two-cell prompt leaves 66 positions on the first row.
        if (!preferred) preferred = (p < 66 ? p+2 : p-66) + 1;
        if (k == UP && p >= 66) p = preferred > 3 ? preferred-3 : 0;
        else if (k == DOWN && p < 66 && edit.len >= 66) {
            p = preferred + 65;
            if (p > edit.len) p = edit.len;
        } else if (shift) p = k == UP ? 0 : edit.len;
        else { preferred = 0; recall(k == UP); return REDRAW; }
        break;
    case HOME: p = 0; break;
    case END: p = edit.len; break;
    default:
        if (k >= ' ' && k <= '~') {
            char s[2] = {(char)k, 0};
            return replace(lo, hi, s);
        }
        return UNCHANGED;
    }
    edit.pos = p;
    if (!shift) edit.anchor = p;
    return REDRAW;
}
