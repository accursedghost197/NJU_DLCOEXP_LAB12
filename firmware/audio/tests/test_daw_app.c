/* End-to-end audio_app_run test for DAW entry, both pages, live audio,
 * transaction commits, visit-local undo, and return to audio HOME. */
#include <stdio.h>
#include <string.h>
#include "audio_app.h"

#define MAX_EVENTS 1024u
#define MAX_FRAMES 9000u
#define MAX_SNAPS 8u

typedef struct { unsigned at; int key; } Event;
typedef struct { char ch; unsigned style; } Cell;
static Event events[MAX_EVENTS];
static unsigned event_count, next_event;
static unsigned frame_count, script_t;
static Cell screen[30][70];
static char snaps[MAX_SNAPS][30][71];
static unsigned snap_at[MAX_SNAPS], snap_frame[MAX_SNAPS];
static int snap_taken[MAX_SNAPS];
static unsigned char samples[MAX_FRAMES];
static unsigned sample_count;
static unsigned char hw_pending = 128u;
static unsigned cursor_row, cursor_col, cursor_visible;
static unsigned long ui_calls;
static int failed;
#define CK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); failed++; } } while (0)

static void add_event(unsigned at, int key)
{
    if (event_count >= MAX_EVENTS) { printf("event overflow\n"); return; }
    events[event_count].at = at; events[event_count].key = key; event_count++;
}

static void type_cmd(const char *s)
{
    while (*s) add_event(script_t++, (unsigned char)*s++);
    add_event(script_t++, '\r');
}

static void wait_until(unsigned frame)
{
    if (frame > script_t) script_t = frame;
}

static uint8_t fake_ready(void) { return 1u; }

static void snap_take(unsigned id)
{
    unsigned r, c;
    for (r = 0u; r < 30u; r++) {
        for (c = 0u; c < 70u; c++) snaps[id][r][c] = screen[r][c].ch;
        snaps[id][r][70] = 0;
    }
    snap_frame[id] = frame_count;
    snap_taken[id] = 1;
}

static void fake_write(uint8_t sample)
{
    unsigned i;
    if (sample_count < MAX_FRAMES) samples[sample_count++] = sample;
    hw_pending = sample;
    frame_count++;
    for (i = 0u; i < MAX_SNAPS; i++)
        if (!snap_taken[i] && frame_count == snap_at[i]) snap_take(i);
}

static int fake_poll(void)
{
    if (next_event < event_count && events[next_event].at <= frame_count)
        return events[next_event++].key;
    return -1;
}

static void fake_put(unsigned row, unsigned col, char ch, unsigned style)
{
    if (row >= 30u || col >= 70u) { printf("bad put\n"); failed++; return; }
    screen[row][col].ch = ch;
    screen[row][col].style = style;
    ui_calls++;
}

static void fake_cursor(unsigned row, unsigned col, unsigned visible)
{
    cursor_row = row; cursor_col = col; cursor_visible = visible;
}

static const AudioPlatform platform = { fake_ready, fake_write, fake_poll, fake_put, fake_cursor };

static int has_snap(unsigned id, const char *s)
{
    unsigned r;
    for (r = 0u; r < 30u; r++) if (strstr(snaps[id][r], s)) return 1;
    return 0;
}

#define HAS(id,s) do { if (!has_snap(id,s)) { printf("FAIL line %d snap %u missing '%s'\n", __LINE__, id, s); failed++; } } while (0)
#define ROW(id,row,s) do { if (snap_taken[id] && strstr(snaps[id][row], s) == 0) { printf("FAIL line %d snap %u row %u missing '%s':\n%s\n", __LINE__, id, row, s, snaps[id][row]); failed++; } } while (0)

static void prep_snap(unsigned id, unsigned at)
{
    snap_at[id] = at;
}

static void dump_all(void)
{
    unsigned id, r;
    for (id = 0u; id < MAX_SNAPS; id++) if (snap_taken[id]) {
        printf("--- snapshot %u at frame %u ---\n", id, snap_frame[id]);
        for (r = 0u; r < 30u; r++) printf("%02u %s\n", r, snaps[id][r]);
    }
}

int main(void)
{
    unsigned i, nonmid = 0u, first_nonmid = 0u, last_nonmid = 0u;
    memset(screen, ' ', sizeof screen);
    script_t = 600u;

    /* 0: HOME shows the new daw command before we enter. */
    prep_snap(0u, 560u);
    type_cmd("daw");                 /* Enter at 603 */
    wait_until(1150u);
    /* 1: empty overview, fully painted. */
    prep_snap(1u, 1130u);
    script_t = 1160u;
    type_cmd("new organ");
    type_cmd("bpm 140");
    wait_until(1900u);
    /* 2: populated overview after new+bpm. */
    prep_snap(2u, 1860u);
    script_t = 1910u;
    type_cmd("enter 0");
    type_cmd("set 0 4 C4");
    type_cmd("many 32 2 4 8 C4 E4 G4 C5");
    wait_until(2650u);
    /* 3: track page after the staged batch commits and bar 3 is selected. */
    prep_snap(3u, 2630u);
    script_t = 2660u;
    type_cmd("undo");
    wait_until(3320u);
    /* 4: undo restored the pre-many track and jumped to its earliest touched bar. */
    prep_snap(4u, 3310u);
    script_t = 3330u;
    type_cmd("undo");                /* no second undo in this visit */
    wait_until(3900u);
    /* 5: error output is visible, page still bar 3. */
    prep_snap(5u, 3890u);
    script_t = 3920u;
    type_cmd("back");
    wait_until(4500u);
    /* 6: overview again, note count reflects the surviving set note. */
    prep_snap(6u, 4490u);
    script_t = 4550u;
    type_cmd("quit");                /* DAW -> audio HOME (not terminal) */
    wait_until(5200u);
    /* 7: HOME repainted and audio still running. */
    prep_snap(7u, 5190u);
    script_t = 5250u;
    type_cmd("daw");                 /* reset fresh DAW: zero tracks */
    script_t = 5450u;
    add_event(script_t++, 3);        /* Ctrl+C in overview -> HOME */
    script_t = 6150u;
    type_cmd("quit");                /* HOME quit: finally return to terminal */

    audio_app_run(&platform);
    for (i = 0u; i < sample_count; i++) {
        if (samples[i] != 128u) {
            if (!first_nonmid) first_nonmid = i;
            last_nonmid = i;
            nonmid++;
        }
    }
    if (failed) dump_all();
    CK(frame_count >= 6150u && sample_count == frame_count);
    CK(hw_pending == 128u && samples[sample_count - 1u] == 128u);
    CK(next_event == event_count);
    for (i = 0u; i < MAX_SNAPS; i++) CK(snap_taken[i]);
    HAS(0u, "A U D I O   W O R K B E N C H");
    HAS(0u, "daw      Build looping tracks");
    HAS(0u, "CMDS: play | synth | daw | quit");
    HAS(1u, "SIMPLE DAW / OVERVIEW");
    HAS(1u, "TRACKS 00/12");
    HAS(1u, "NO TRACK -- use new [tone]");
    HAS(1u, "OVERVIEW COMMANDS");
    ROW(1u, 27u, "cmd>");
    HAS(2u, "SIMPLE DAW / OVERVIEW");
    HAS(2u, "BPM 140");
    HAS(2u, "TRACKS 01/12");
    HAS(2u, "organ");
    ROW(2u, 5u, "organ");
    HAS(3u, "SIMPLE DAW / TRACK 00 / organ");
    HAS(3u, "BPM 140");
    HAS(3u, "BAR 03/08 [TICK 032..047]");
    HAS(3u, "U:READY");
    HAS(3u, "OK: many wrote 008 notes from tick 032");
    ROW(3u, 25u, "CMD  set s l p");
    ROW(3u, 26u, "GLOBAL tick");
    ROW(3u, 27u, "cmd>");
    /* The surviving note@0 is C4; bar 3 notes come from intervals of 4. */
    HAS(3u, "[======]");
    HAS(4u, "SIMPLE DAW / TRACK 00 / organ");
    HAS(4u, "BAR 03/08");
    HAS(4u, "N00");
    HAS(4u, "U:---");
    HAS(4u, "OK: undo note edit accepted");
    HAS(5u, "ERR: no note edit to undo");
    HAS(6u, "SIMPLE DAW / OVERVIEW");
    HAS(6u, "TRACKS 01/12");
    HAS(6u, "NOTES 001");
    HAS(7u, "A U D I O   W O R K B E N C H");
    CK(nonmid > 100u);
    CK(first_nonmid > 1900u && first_nonmid < 2000u);
    CK(last_nonmid < 5190u);
    if (failed) { printf("FAIL test_daw_app: %d failures\n", failed); return 1; }
    printf("PASS test_daw_app: %u frames, %u non-MID DAW samples (first %u, last %u), UI cells %lu\n",
           frame_count, nonmid, first_nonmid, last_nonmid, ui_calls);
    return 0;
}
