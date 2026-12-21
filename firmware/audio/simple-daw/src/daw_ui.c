/* Two-layer DAW command parser and deterministic ASCII renderer. */
#include <stddef.h>
#include "daw_ui.h"

/* ---- Tiny formatting buffer --------------------------------------------- */

typedef struct {
    char s[72];
    unsigned n;
} Txt;

static void t_init(Txt *t) { t->n = 0u; t->s[0] = 0; }

static void t_ch(Txt *t, char c)
{
    if (t->n < 70u) {
        t->s[t->n++] = c;
        t->s[t->n] = 0;
    }
}

static void t_a(Txt *t, const char *s)
{
    while (*s) t_ch(t, *s++);
}

static void t_u(Txt *t, unsigned v, unsigned width, char pad)
{
    char tmp[12];
    unsigned n = 0u;
    do {
        tmp[n++] = (char)('0' + v % 10u);
        v /= 10u;
    } while (v && n < sizeof tmp);
    while (n < width) {
        t_ch(t, pad);
        width--;
    }
    while (n) t_ch(t, tmp[--n]);
}

static void t_pad(Txt *t, unsigned current, unsigned width)
{
    while (current < width) {
        t_ch(t, ' ');
        current++;
    }
}

static unsigned s_len(const char *s)
{
    unsigned n = 0u;
    while (s[n]) n++;
    return n;
}

static const char *const g_notes[12] = {
    "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"
};

static void note_name(char out[4], unsigned midi)
{
    const char *p = g_notes[midi % 12u];
    unsigned n = 0u, oct = midi / 12u - 1u;
    while (*p) out[n++] = *p++;
    if (oct >= 10u) out[n++] = (char)('0' + oct / 10u);
    out[n++] = (char)('0' + oct % 10u);
    out[n] = 0;
}

/* ---- Command parsing helpers -------------------------------------------- */

typedef struct { const char *s; unsigned n; } Tok;

static int next_tok(const char *s, unsigned len, unsigned *pos, Tok *out)
{
    unsigned p = *pos;
    while (p < len && s[p] == ' ') p++;
    if (p >= len) { *pos = p; return 0; }
    out->s = s + p;
    while (p < len && s[p] != ' ') p++;
    out->n = p - (unsigned)(out->s - s);
    *pos = p;
    return 1;
}

static int tok_is(Tok t, const char *lit)
{
    unsigned i;
    for (i = 0u; i < t.n; i++)
        if (t.s[i] != lit[i]) return 0;
    return lit[t.n] == 0;
}

static int parse_uint(Tok t, unsigned *out)
{
    unsigned i, v = 0u;
    if (t.n == 0u || t.n > 9u) return 0;
    for (i = 0u; i < t.n; i++) {
        unsigned c = (unsigned char)t.s[i];
        if (c < '0' || c > '9') return 0;
        v = v * 10u + (c - '0');
    }
    *out = v;
    return 1;
}

/* Scientific pitch, letter case-insensitive, optional # or b, octave 1..7. */
static int parse_pitch(Tok t, unsigned *out)
{
    unsigned c, pc, oct, n = t.n, i = 1u;
    int semi = 0, midi;
    static const uint8_t base[7] = { 9u, 11u, 0u, 2u, 4u, 5u, 7u }; /* A..G */
    if (n < 2u || n > 3u) return 0;
    c = (unsigned char)t.s[0];
    if (c >= 'a' && c <= 'z') c -= 'a' - 'A';
    if (c < 'A' || c > 'G') return 0;
    pc = base[c - 'A'];
    if (n == 3u) {
        char a = t.s[1];
        if (a == '#') semi = 1;
        else if (a == 'b') semi = -1;
        else return 0;
        i = 2u;
    }
    c = (unsigned char)t.s[i];
    if (c < '1' || c > '7') return 0;
    oct = c - '0';
    midi = (int)(12u * (oct + 1u) + pc) + semi;
    if (midi < (int)DAW_PITCH_MIN || midi > (int)DAW_PITCH_MAX) return 0;
    *out = (unsigned)midi;
    return 1;
}

static void reply(char *out, unsigned cap, uint8_t *style, uint8_t st, const char *msg)
{
    unsigned i = 0u;
    if (style) *style = st;
    if (!out || cap == 0u) return;
    while (msg[i] && i + 1u < cap) { out[i] = msg[i]; i++; }
    out[i] = 0;
}

static void reply_txt(char *out, unsigned cap, uint8_t *style, uint8_t st, const Txt *t)
{
    if (style) *style = st;
    if (!out || cap == 0u) return;
    {
        unsigned i = 0u;
        while (i < t->n && i + 1u < cap) { out[i] = t->s[i]; i++; }
        out[i] = 0;
    }
}

static void reply_err(char *out, unsigned cap, uint8_t *style, const char *msg)
{
    reply(out, cap, style, DAW_UI_S_ERROR, msg);
}

/* ---- View model ---------------------------------------------------------- */

static void rebuild_view(DawUi *ui)
{
    unsigned tick, c, minp = 255u, maxp = 0u;
    uint8_t cur_pitch = 0xFFu;
    uint16_t cur_end = 0u;
    unsigned bar_start = (unsigned)ui->bar * DAW_TICKS_PER_BAR;
    unsigned bar_end = bar_start + DAW_TICKS_PER_BAR;

    for (c = 0u; c < 16u; c++) {
        ui->roll_pitch[c] = 0xFFu;
        ui->roll_flags[c] = 0u;
    }

    for (tick = 0u; tick < DAW_TICKS; tick++) {
        uint16_t cell = daw_note_at(ui->track, tick);
        uint8_t flags = 0u;
        if (DAW_NOTE_USED(cell)) {
            unsigned next = tick + 1u;
            unsigned end = tick + DAW_NOTE_LEN(cell);
            while (next < DAW_TICKS && daw_note_at(ui->track, next) == DAW_NOTE_EMPTY) next++;
            if (next < end) end = next;   /* later trigger preempts */
            cur_pitch = (uint8_t)DAW_NOTE_PITCH(cell);
            cur_end = (uint16_t)end;
            flags = 1u;
        }
        if (tick < bar_start || tick >= bar_end) continue;
        c = tick - bar_start;
        if (cur_pitch != 0xFFu && tick < cur_end) {
            ui->roll_pitch[c] = cur_pitch;
            ui->roll_flags[c] = flags;
            if (tick + 1u >= cur_end) ui->roll_flags[c] |= 2u;
            if (cur_pitch < minp) minp = cur_pitch;
            if (cur_pitch > maxp) maxp = cur_pitch;
        }
    }

    ui->bar_notes = 0u;
    for (c = 0u; c < 16u; c++) {
        if (ui->roll_pitch[c] != 0xFFu && (c == 0u || (ui->roll_flags[c] & 1u)))
            ui->bar_notes++;
    }
    if (minp == 255u) {
        ui->pitch_lo = 48u;   /* C3..G#4 default for an empty bar */
    } else {
        int center = ((int)minp + (int)maxp) / 2;
        int bottom = center - 10;
        if (bottom < (int)DAW_PITCH_MIN) bottom = (int)DAW_PITCH_MIN;
        if (bottom > (int)DAW_PITCH_MAX - (int)(DAW_VIEW_ROWS - 1u))
            bottom = (int)DAW_PITCH_MAX - (int)(DAW_VIEW_ROWS - 1u);
        ui->pitch_lo = (uint8_t)bottom;
    }
}

static void set_bar(DawUi *ui, unsigned bar)
{
    ui->bar = (uint8_t)bar;
    rebuild_view(ui);
}

void daw_ui_init(DawUi *ui)
{
    volatile unsigned char *p = (volatile unsigned char *)ui;
    unsigned i;
    /* Avoid an LTO-synthesized memset in the freestanding image. */
    for (i = 0u; i < sizeof(*ui); i++) p[i] = 0u;
    ui->view = DAW_UI_OVERVIEW;
    ui->focus = 0xFFu;
    ui->track = 0u;
    ui->bar = 0u;
    ui->pitch_lo = 48u;
    for (i = 0u; i < 16u; i++) ui->roll_pitch[i] = 0xFFu;
}

uint32_t daw_ui_overview_sig(unsigned t)
{
    unsigned pitch = 0u, left = 0u, state;
    if (!daw_track_exists(t)) return 0u;
    state = daw_voice_info(t, &pitch, &left);
    return 1u | (state << 1) | (pitch << 3) | (left << 10);
}

void daw_ui_on_commit(DawUi *ui)
{
    if (ui->view == DAW_UI_TRACK && daw_track_exists(ui->track)) {
        set_bar(ui, (daw_commit_min_tick() / DAW_TICKS_PER_BAR) % DAW_BARS);
    }
}

static int finish_track_command(DawUi *ui, const Tok *toks, unsigned nt,
                                char *out, unsigned out_cap, uint8_t *style)
{
    unsigned t = ui->track;
    Tok t1;
    unsigned a, b, c, d;
    unsigned pos;

    t1 = toks[0];
    if (tok_is(t1, "set")) {
        char nb[4];
        int had_old;
        Txt msg;
        if (nt != 4u) { reply_err(out, out_cap, style, "ERR: usage: set start len pitch"); return DAW_UI_STAY; }
        if (!parse_uint(toks[1], &a) || !parse_uint(toks[2], &b) || !parse_pitch(toks[3], &d)) {
            reply_err(out, out_cap, style, "ERR: bad set arguments (start len pitch)"); return DAW_UI_STAY;
        }
        {
            daw_status st = daw_note_set(t, a, b, d);
            if (st == DAW_ERR_BUSY) { reply_err(out, out_cap, style, "ERR: edit pending"); return DAW_UI_STAY; }
            if (st == DAW_ERR_TRACK) { reply_err(out, out_cap, style, "ERR: no such track"); return DAW_UI_STAY; }
            if (st == DAW_ERR_RANGE) { reply_err(out, out_cap, style, "ERR: start 0..127 or pitch C1..B7"); return DAW_UI_STAY; }
            if (st != DAW_OK) { reply_err(out, out_cap, style, "ERR: start+len must fit in 0..127"); return DAW_UI_STAY; }
        }
        {
            uint16_t old = daw_note_at(t, a);
            had_old = DAW_NOTE_USED(old) ? 1 : 0;
        }
        note_name(nb, d);
        t_init(&msg);
        t_a(&msg, "OK: set tick "); t_u(&msg, a, 3u, '0');
        t_a(&msg, " len "); t_u(&msg, b, 2u, '0'); t_ch(&msg, ' '); t_a(&msg, nb);
        if (had_old) t_a(&msg, " (replaces old note)");
        reply_txt(out, out_cap, style, DAW_UI_S_RESULT, &msg);
        ui->bar = (uint8_t)(a / DAW_TICKS_PER_BAR);
        return DAW_UI_STAY;
    }
    if (tok_is(t1, "many")) {
        uint8_t pitches[DAW_PATTERN_MAX];
        unsigned pc = 0u, explicit = 0u, count = 0u, made = 0u;
        daw_status st;
        Txt msg;
        if (nt < 5u) { reply_err(out, out_cap, style, "ERR: usage: many start len interval [count] pitch..."); return DAW_UI_STAY; }
        if (!parse_uint(toks[1], &a) || !parse_uint(toks[2], &b) || !parse_uint(toks[3], &c)) {
            reply_err(out, out_cap, style, "ERR: bad many numbers"); return DAW_UI_STAY;
        }
        /* Optional count is the first all-digit token after interval. */
        if (toks[4].n && toks[4].s[0] >= '0' && toks[4].s[0] <= '9') {
            if (!parse_uint(toks[4], &count) || count == 0u || count > DAW_TICKS) {
                reply_err(out, out_cap, style, "ERR: count must be 1..128"); return DAW_UI_STAY;
            }
            explicit = 1u;
            pos = 5u;
        } else {
            pos = 4u;
        }
        if (pos >= nt) { reply_err(out, out_cap, style, "ERR: pitch list is empty"); return DAW_UI_STAY; }
        while (pos < nt) {
            unsigned p;
            if (pc >= DAW_PATTERN_MAX) { reply_err(out, out_cap, style, "ERR: pitch list max 8"); return DAW_UI_STAY; }
            if (!parse_pitch(toks[pos], &p)) { reply_err(out, out_cap, style, "ERR: pitch must be C1..B7"); return DAW_UI_STAY; }
            pitches[pc++] = (uint8_t)p;
            pos++;
        }
        st = daw_note_many(t, a, b, c, explicit ? count : 0u, pitches, pc, &made);
        if (st == DAW_ERR_FIT) {
            reply_err(out, out_cap, style, explicit ? "ERR: count does not fit inside the loop" : "ERR: no notes fit inside the loop");
            return DAW_UI_STAY;
        }
        if (st == DAW_ERR_RANGE) { reply_err(out, out_cap, style, "ERR: bad range for start/len/interval/pitch"); return DAW_UI_STAY; }
        if (st == DAW_ERR_BUSY) { reply_err(out, out_cap, style, "ERR: edit pending"); return DAW_UI_STAY; }
        if (st != DAW_OK) { reply_err(out, out_cap, style, "ERR: many rejected"); return DAW_UI_STAY; }
        t_init(&msg);
        t_a(&msg, "OK: many wrote "); t_u(&msg, made, 3u, '0'); t_a(&msg, " notes from tick "); t_u(&msg, a, 3u, '0');
        reply_txt(out, out_cap, style, DAW_UI_S_RESULT, &msg);
        ui->bar = (uint8_t)(a / DAW_TICKS_PER_BAR);
        return DAW_UI_STAY;
    }
    if (tok_is(t1, "undo")) {
        daw_status st;
        if (nt != 1u) { reply_err(out, out_cap, style, "ERR: undo takes no arguments"); return DAW_UI_STAY; }
        st = daw_request_undo();
        if (st == DAW_ERR_NO_UNDO) { reply_err(out, out_cap, style, "ERR: no note edit to undo"); return DAW_UI_STAY; }
        if (st == DAW_ERR_BUSY) { reply_err(out, out_cap, style, "ERR: edit pending"); return DAW_UI_STAY; }
        if (st != DAW_OK) { reply_err(out, out_cap, style, "ERR: undo failed"); return DAW_UI_STAY; }
        reply(out, out_cap, style, DAW_UI_S_RESULT, "OK: undo note edit accepted");
        return DAW_UI_STAY;
    }
    if (tok_is(t1, "bar")) {
        if (nt != 2u || !parse_uint(toks[1], &a) || a < 1u || a > DAW_BARS) {
            reply_err(out, out_cap, style, "ERR: bar must be 1..8"); return DAW_UI_STAY;
        }
        set_bar(ui, a - 1u);
        reply(out, out_cap, style, DAW_UI_S_RESULT, "OK: bar selected");
        return DAW_UI_STAY;
    }
    if (tok_is(t1, "next") || tok_is(t1, "prev")) {
        if (nt != 1u) { reply_err(out, out_cap, style, "ERR: next/prev take no arguments"); return DAW_UI_STAY; }
        if (tok_is(t1, "next")) set_bar(ui, ((unsigned)ui->bar + 1u) % DAW_BARS);
        else set_bar(ui, ((unsigned)ui->bar + DAW_BARS - 1u) % DAW_BARS);
        reply(out, out_cap, style, DAW_UI_S_RESULT, "OK: bar selected");
        return DAW_UI_STAY;
    }
    if (tok_is(t1, "up") || tok_is(t1, "down")) {
        unsigned lo;
        if (nt != 1u) { reply_err(out, out_cap, style, "ERR: up/down take no arguments"); return DAW_UI_STAY; }
        lo = ui->pitch_lo;
        if (tok_is(t1, "up")) {
            lo += 12u;
            if (lo > DAW_PITCH_MAX - (DAW_VIEW_ROWS - 1u)) lo = DAW_PITCH_MAX - (DAW_VIEW_ROWS - 1u);
        } else {
            if (lo < DAW_PITCH_MIN + 12u) lo = DAW_PITCH_MIN;
            else lo -= 12u;
        }
        ui->pitch_lo = (uint8_t)lo;
        reply(out, out_cap, style, DAW_UI_S_RESULT, "OK: pitch window moved");
        return DAW_UI_STAY;
    }
    if (tok_is(t1, "back")) {
        if (nt != 1u) { reply_err(out, out_cap, style, "ERR: back takes no arguments"); return DAW_UI_STAY; }
        if (daw_job_busy()) { reply_err(out, out_cap, style, "ERR: edit pending"); return DAW_UI_STAY; }
        daw_clear_undo();
        ui->view = DAW_UI_OVERVIEW;
        ui->focus = ui->track;
        {
            unsigned i;
            for (i = 0u; i < DAW_TRACKS; i++) ui->sig[i] = daw_ui_overview_sig(i);
        }
        reply(out, out_cap, style, DAW_UI_S_RESULT, "OK: back to overview (undo cleared)");
        return DAW_UI_STAY;
    }
    reply_err(out, out_cap, style, "ERR: unknown track command");
    return DAW_UI_STAY;
}

int daw_ui_command(DawUi *ui, const char *line, unsigned len,
                   char *out, unsigned out_cap, uint8_t *style)
{
    Tok toks[16];
    unsigned nt = 0u, pos = 0u;
    if (style) *style = DAW_UI_S_NORMAL;
    if (out && out_cap) out[0] = 0;
    while (nt < 16u && next_tok(line, len, &pos, &toks[nt])) nt++;
    if (nt == 0u) { if (style) *style = DAW_UI_S_NORMAL; return DAW_UI_STAY; }
    if (out_cap == 0u || !out) return DAW_UI_STAY;

    if (ui->view == DAW_UI_TRACK) {
        if (daw_job_busy()) {
            reply_err(out, out_cap, style, "ERR: edit pending -- try again");
            return DAW_UI_STAY;
        }
        return finish_track_command(ui, toks, nt, out, out_cap, style);
    }

    if (tok_is(toks[0], "new")) {
        int tone = 0;
        unsigned id = 0u;
        daw_status st;
        Txt msg;
        if (nt > 2u) { reply_err(out, out_cap, style, "ERR: usage: new [tone]"); return DAW_UI_STAY; }
        if (nt == 2u) {
            tone = daw_find_tone(toks[1].s, toks[1].n);
            if (tone < 0) { reply_err(out, out_cap, style, "ERR: unknown tone name"); return DAW_UI_STAY; }
        }
        st = daw_add_track((unsigned)tone, &id);
        if (st == DAW_ERR_FULL) { reply_err(out, out_cap, style, "ERR: all 12 tracks are used"); return DAW_UI_STAY; }
        if (st == DAW_ERR_BUSY) { reply_err(out, out_cap, style, "ERR: edit pending"); return DAW_UI_STAY; }
        if (st != DAW_OK) { reply_err(out, out_cap, style, "ERR: cannot create track"); return DAW_UI_STAY; }
        ui->focus = (uint8_t)id;
        {
            unsigned i;
            for (i = 0u; i < DAW_TRACKS; i++) ui->sig[i] = daw_ui_overview_sig(i);
        }
        t_init(&msg);
        t_a(&msg, "OK: track "); t_u(&msg, id, 2u, '0'); t_a(&msg, " created with "); t_a(&msg, daw_tone_name((unsigned)tone));
        reply_txt(out, out_cap, style, DAW_UI_S_RESULT, &msg);
        return DAW_UI_STAY;
    }
    if (tok_is(toks[0], "tone")) {
        unsigned t, tone;
        int found;
        daw_status st;
        Txt msg;
        if (nt != 3u || !parse_uint(toks[1], &t)) { reply_err(out, out_cap, style, "ERR: usage: tone track name"); return DAW_UI_STAY; }
        found = daw_find_tone(toks[2].s, toks[2].n);
        if (found < 0) { reply_err(out, out_cap, style, "ERR: unknown tone name"); return DAW_UI_STAY; }
        tone = (unsigned)found;
        st = daw_set_track_tone(t, tone);
        if (st == DAW_ERR_TRACK) { reply_err(out, out_cap, style, "ERR: no such track"); return DAW_UI_STAY; }
        if (st == DAW_ERR_BUSY) { reply_err(out, out_cap, style, "ERR: edit pending"); return DAW_UI_STAY; }
        if (st != DAW_OK) { reply_err(out, out_cap, style, "ERR: tone rejected"); return DAW_UI_STAY; }
        ui->focus = (uint8_t)t;
        t_init(&msg);
        t_a(&msg, "OK: tone T"); t_u(&msg, t, 2u, '0'); t_a(&msg, " -> "); t_a(&msg, daw_tone_name(tone)); t_a(&msg, " (next note)");
        reply_txt(out, out_cap, style, DAW_UI_S_RESULT, &msg);
        return DAW_UI_STAY;
    }
    if (tok_is(toks[0], "del")) {
        unsigned t;
        daw_status st;
        Txt msg;
        if (nt != 2u || !parse_uint(toks[1], &t)) { reply_err(out, out_cap, style, "ERR: usage: del track"); return DAW_UI_STAY; }
        st = daw_delete_track(t);
        if (st == DAW_ERR_TRACK) { reply_err(out, out_cap, style, "ERR: no such track"); return DAW_UI_STAY; }
        if (st == DAW_ERR_BUSY) { reply_err(out, out_cap, style, "ERR: edit pending"); return DAW_UI_STAY; }
        if (st != DAW_OK) { reply_err(out, out_cap, style, "ERR: delete failed"); return DAW_UI_STAY; }
        if (ui->focus == (uint8_t)t) ui->focus = 0xFFu;
        {
            unsigned i;
            for (i = 0u; i < DAW_TRACKS; i++) ui->sig[i] = daw_ui_overview_sig(i);
        }
        t_init(&msg);
        t_a(&msg, "OK: track "); t_u(&msg, t, 2u, '0'); t_a(&msg, " deleted");
        reply_txt(out, out_cap, style, DAW_UI_S_RESULT, &msg);
        return DAW_UI_STAY;
    }
    if (tok_is(toks[0], "bpm")) {
        unsigned v;
        daw_status st;
        Txt msg;
        if (nt != 2u || !parse_uint(toks[1], &v)) { reply_err(out, out_cap, style, "ERR: bpm must be an integer 40..300"); return DAW_UI_STAY; }
        st = daw_set_bpm(v);
        if (st == DAW_ERR_RANGE) { reply_err(out, out_cap, style, "ERR: bpm must be 40..300"); return DAW_UI_STAY; }
        if (st == DAW_ERR_BUSY) { reply_err(out, out_cap, style, "ERR: edit pending"); return DAW_UI_STAY; }
        if (st != DAW_OK) { reply_err(out, out_cap, style, "ERR: bpm rejected"); return DAW_UI_STAY; }
        t_init(&msg);
        t_a(&msg, "OK: BPM "); t_u(&msg, v, 0u, ' '); t_a(&msg, " (phase kept)");
        reply_txt(out, out_cap, style, DAW_UI_S_RESULT, &msg);
        return DAW_UI_STAY;
    }
    if (tok_is(toks[0], "enter")) {
        unsigned t, i;
        Txt msg;
        if (nt != 2u || !parse_uint(toks[1], &t)) { reply_err(out, out_cap, style, "ERR: usage: enter track"); return DAW_UI_STAY; }
        if (!daw_track_exists(t)) { reply_err(out, out_cap, style, "ERR: no such track"); return DAW_UI_STAY; }
        daw_clear_undo();
        ui->view = DAW_UI_TRACK;
        ui->track = (uint8_t)t;
        ui->focus = (uint8_t)t;
        set_bar(ui, 0u);
        for (i = 0u; i < DAW_TRACKS; i++) ui->sig[i] = daw_ui_overview_sig(i);
        t_init(&msg);
        t_a(&msg, "OK: entered track "); t_u(&msg, t, 2u, '0'); t_a(&msg, " piano roll");
        reply_txt(out, out_cap, style, DAW_UI_S_RESULT, &msg);
        return DAW_UI_STAY;
    }
    if (tok_is(toks[0], "quit")) {
        if (nt != 1u) { reply_err(out, out_cap, style, "ERR: quit takes no arguments"); return DAW_UI_STAY; }
        reply(out, out_cap, style, DAW_UI_S_RESULT, "OK: leaving DAW for audio HOME");
        return DAW_UI_EXIT_DAW;
    }
    reply_err(out, out_cap, style, "ERR: unknown overview command");
    return DAW_UI_STAY;
}

int daw_ui_escape(DawUi *ui, char *out, unsigned out_cap, uint8_t *style)
{
    if (ui->view != DAW_UI_TRACK) { if (style) *style = DAW_UI_S_NORMAL; return DAW_UI_STAY; }
    if (daw_job_busy()) {
        reply_err(out, out_cap, style, "ERR: edit pending");
        return DAW_UI_STAY;
    }
    daw_clear_undo();
    ui->view = DAW_UI_OVERVIEW;
    ui->focus = ui->track;
    {
        unsigned i;
        for (i = 0u; i < DAW_TRACKS; i++) ui->sig[i] = daw_ui_overview_sig(i);
    }
    reply(out, out_cap, style, DAW_UI_S_RESULT, "OK: back to overview (undo cleared)");
    return DAW_UI_STAY;
}

/* ---- 70x30 renderer ------------------------------------------------------ */

static void row_begin(char *out)
{
    unsigned i;
    for (i = 0u; i < DAW_UI_COLS; i++) out[i] = ' ';
    out[0] = '|';
    out[DAW_UI_COLS - 1u] = '|';
    out[DAW_UI_COLS] = 0;
}

static void row_border(char *out)
{
    unsigned i;
    for (i = 0u; i < DAW_UI_COLS; i++) out[i] = '-';
    out[0] = '+';
    out[DAW_UI_COLS - 1u] = '+';
    out[DAW_UI_COLS] = 0;
}

static void put_txt(char *out, const Txt *t)
{
    unsigned i;
    for (i = 0u; i < t->n && i < DAW_UI_COLS - 2u; i++) out[1u + i] = t->s[i];
}

/* Counts distinct effective notes outside the current pitch window using the
 * already rebuilt 16-tick roll. */
static void hidden_counts(const DawUi *ui, unsigned *hi, unsigned *lo)
{
    unsigned c, top = (unsigned)ui->pitch_lo + DAW_VIEW_ROWS - 1u;
    *hi = 0u; *lo = 0u;
    for (c = 0u; c < 16u; c++) {
        unsigned p = ui->roll_pitch[c];
        if (p == 0xFFu) continue;
        if (!(c == 0u || (ui->roll_flags[c] & 1u))) continue;
        if (p > top) (*hi)++;
        else if (p < ui->pitch_lo) (*lo)++;
    }
}

static uint8_t format_overview(const DawUi *ui, unsigned row,
                               const char *input, const char *output, uint8_t output_style,
                               char *out)
{
    Txt t;
    uint8_t style = DAW_UI_S_NORMAL;
    unsigned tick = daw_tick(), bpm = daw_bpm(), used = daw_track_count();

    if (row == 0u || row == 29u) { row_border(out); return DAW_UI_S_TITLE; }
    row_begin(out);
    t_init(&t);
    if (row == 1u) {
        t_a(&t, " SIMPLE DAW / OVERVIEW   BPM "); t_u(&t, bpm, 3u, ' ');
        t_a(&t, "   LOOP 8 BARS / 4/4   GRID 1/4 BEAT");
        style = DAW_UI_S_TITLE;
    } else if (row == 2u) {
        unsigned bar = tick / DAW_TICKS_PER_BAR + 1u;
        unsigned beat = (tick % DAW_TICKS_PER_BAR) / DAW_TICKS_PER_BEAT + 1u;
        unsigned pct = tick * 100u / DAW_TICKS;
        t_a(&t, " PLAY "); t_u(&t, tick, 3u, '0'); t_a(&t, "/128  BAR ");
        t_u(&t, bar, 2u, '0'); t_a(&t, " BEAT "); t_u(&t, beat, 2u, '0');
        t_a(&t, "  "); t_u(&t, pct, 2u, '0'); t_a(&t, "%  TRACKS ");
        t_u(&t, used, 2u, '0'); t_a(&t, "/12  RUN");
        style = DAW_UI_S_PROMPT;
    } else if (row == 4u) {
        t_a(&t, "   ID TONE            NOTES NOW LEFT STATE");
        style = DAW_UI_S_PROMPT;
    } else if (row >= 5u && row < 5u + DAW_TRACKS) {
        unsigned id = row - 5u;
        if (!daw_track_exists(id)) {
            t_a(&t, "   "); t_u(&t, id, 2u, ' '); t_a(&t, " -                   -  --  -- EMPTY");
        } else {
            const char *nm = daw_tone_name(daw_track_tone(id));
            unsigned pitch = 0u, left = 0u, state = daw_voice_info(id, &pitch, &left);
            char nb[4];
            t_ch(&t, ' '); t_ch(&t, ui->focus == id ? '>' : ' '); t_ch(&t, ' ');
            t_u(&t, id, 2u, ' '); t_ch(&t, ' '); t_a(&t, nm);
            t_pad(&t, s_len(nm), 15u);
            t_ch(&t, ' '); t_u(&t, daw_track_note_count(id), 5u, ' '); t_ch(&t, ' ');
            if (state == DAW_VOICE_IDLE) { t_a(&t, " -- "); }
            else { note_name(nb, pitch); t_pad(&t, s_len(nb), 2u); t_a(&t, nb); t_ch(&t, ' '); }
            if (state == DAW_VOICE_ON) { t_u(&t, left, 3u, ' '); }
            else { t_a(&t, " --"); }
            t_ch(&t, ' ');
            t_a(&t, state == DAW_VOICE_IDLE ? "SILENT" : (state == DAW_VOICE_ON ? "ON" : "REL"));
            if (ui->focus == id) style = DAW_UI_S_PROMPT;
        }
    } else if (row == 17u) {
        row_border(out); return DAW_UI_S_TITLE;
    } else if (row == 18u) {
        if (used == 0u) {
            t_a(&t, " FOCUS  NO TRACK -- use new [tone] to create one");
        } else {
            unsigned f = ui->focus;
            const char *nm;
            if (f >= DAW_TRACKS || !daw_track_exists(f)) {
                for (f = 0u; f < DAW_TRACKS; f++) if (daw_track_exists(f)) break;
            }
            nm = daw_tone_name(daw_track_tone(f));
            t_a(&t, " FOCUS T"); t_u(&t, f, 2u, '0'); t_ch(&t, ' '); t_a(&t, nm);
            t_ch(&t, ' '); t_a(&t, "NOTES "); t_u(&t, daw_track_note_count(f), 3u, '0');
            t_a(&t, "  enter "); t_u(&t, f, 2u, '0'); t_a(&t, " opens piano roll");
        }
        style = DAW_UI_S_PROMPT;
    } else if (row == 20u) {
        t_a(&t, " OVERVIEW COMMANDS"); style = DAW_UI_S_PROMPT;
    } else if (row == 21u) {
        t_a(&t, "   new [tone]       create blank track (default lead-sine) cap 12");
    } else if (row == 22u) {
        t_a(&t, "   tone <t> <name>  choose one of 18 read-only presets (next note)");
    } else if (row == 23u) {
        t_a(&t, "   del <t>          delete whole track immediately");
    } else if (row == 24u) {
        t_a(&t, "   bpm <40..300>    change tempo without restarting the loop");
    } else if (row == 25u) {
        t_a(&t, "   enter <t>        open track piano roll    quit: leave DAW");
    } else if (row == 26u) {
        t_a(&t, "   Ctrl+C leaves DAW for audio HOME from either layer");
    } else if (row == 27u) {
        t_a(&t, " cmd> "); if (input) t_a(&t, input);
        style = DAW_UI_S_PROMPT;
    } else if (row == 28u) {
        t_a(&t, " OUT> "); t_a(&t, output ? output : "");
        if (output && output[0]) style = output_style;
    }
    put_txt(out, &t);
    return style;
}

static uint8_t format_track(const DawUi *ui, unsigned row,
                            const char *input, const char *output, uint8_t output_style,
                            char *out)
{
    Txt t, left, right;
    uint8_t style = DAW_UI_S_NORMAL;
    unsigned tick = daw_tick(), bpm = daw_bpm();
    unsigned t_id = ui->track;

    if (row == 0u || row == 29u) { row_border(out); return DAW_UI_S_TITLE; }
    row_begin(out);
    t_init(&t);
    if (row == 1u) {
        t_init(&left); t_init(&right);
        t_a(&left, " SIMPLE DAW / TRACK "); t_u(&left, t_id, 2u, '0'); t_a(&left, " / "); t_a(&left, daw_tone_name(daw_track_tone(t_id)));
        t_a(&right, "BPM "); t_u(&right, bpm, 3u, ' '); t_a(&right, "  PLAY "); t_u(&right, tick, 3u, '0'); t_a(&right, "/128");
        t_a(&t, left.s);
        if (left.n + right.n < 68u) t_pad(&t, left.n, 68u - right.n);
        t_a(&t, right.s);
        style = DAW_UI_S_TITLE;
    } else if (row == 2u) {
        unsigned global = (unsigned)ui->bar * DAW_TICKS_PER_BAR;
        unsigned hi, lo, in_view;
        char lo_name[4], hi_name[4];
        hidden_counts(ui, &hi, &lo);
        in_view = ui->bar_notes > hi + lo ? ui->bar_notes - hi - lo : 0u;
        note_name(lo_name, ui->pitch_lo);
        note_name(hi_name, (unsigned)ui->pitch_lo + DAW_VIEW_ROWS - 1u);
        t_a(&t, " BAR "); t_u(&t, (unsigned)ui->bar + 1u, 2u, '0'); t_a(&t, "/08 [TICK ");
        t_u(&t, global, 3u, '0'); t_a(&t, ".."); t_u(&t, global + DAW_TICKS_PER_BAR - 1u, 3u, '0');
        t_a(&t, "] VIEW "); t_a(&t, lo_name); t_a(&t, ".."); t_a(&t, hi_name);
        t_a(&t, " N"); t_u(&t, in_view, 2u, '0');
        t_a(&t, " U:"); t_a(&t, daw_undo_available() ? "READY" : "---");
        if (hi) { t_a(&t, " ^"); t_u(&t, hi, 2u, '0'); }
        if (lo) { t_a(&t, " v"); t_u(&t, lo, 2u, '0'); }
        style = DAW_UI_S_PROMPT;
    } else if (row == 3u) {
        unsigned i;
        t_a(&t, "TICK");
        for (i = 1u; i <= 16u; i++) t_u(&t, i, 4u, ' ');
        style = DAW_UI_S_PROMPT;
    } else if (row >= 4u && row < 4u + DAW_VIEW_ROWS) {
        unsigned pitch = (unsigned)ui->pitch_lo + DAW_VIEW_ROWS - 1u - (row - 4u);
        unsigned c;
        char nb[4];
        note_name(nb, pitch);
        t_a(&t, nb); t_pad(&t, s_len(nb), 4u);
        for (c = 0u; c < 16u; c++) {
            if (ui->roll_pitch[c] != pitch) {
                t_a(&t, " .  ");
            } else {
                uint8_t f = ui->roll_flags[c];
                t_ch(&t, (f & 1u) ? '[' : '=');
                t_ch(&t, '='); t_ch(&t, '=');
                t_ch(&t, (f & 2u) ? ']' : '=');
            }
        }
    } else if (row == 25u) {
        t_a(&t, " CMD  set s l p | many s l step [n] p... | undo | back/Esc");
        style = DAW_UI_S_PROMPT;
    } else if (row == 26u) {
        t_a(&t, " VIEW bar N | next | prev | up | down   edits use GLOBAL tick s");
        style = DAW_UI_S_PROMPT;
    } else if (row == 27u) {
        t_a(&t, " cmd> "); if (input) t_a(&t, input);
        style = DAW_UI_S_PROMPT;
    } else if (row == 28u) {
        t_a(&t, " OUT> "); t_a(&t, output ? output : "");
        if (output && output[0]) style = output_style;
    }
    put_txt(out, &t);
    return style;
}

uint8_t daw_ui_format_row(const DawUi *ui, unsigned row,
                          const char *input, const char *output, uint8_t output_style,
                          char *out)
{
    if (row >= DAW_UI_ROWS) return DAW_UI_S_NORMAL;
    if (ui->view == DAW_UI_TRACK)
        return format_track(ui, row, input, output, output_style, out);
    return format_overview(ui, row, input, output, output_style, out);
}
