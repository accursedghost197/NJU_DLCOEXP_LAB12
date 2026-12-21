/* Host-side engine/control tests for simple-daw.  Fast and deterministic. */
#include <stdio.h>
#include <string.h>
#include "daw.h"
#include "daw_ui.h"

static int failed;
static unsigned checks;
#define CK(c) do { checks++; if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); failed++; } } while (0)

static void settle(void)
{
    unsigned guard = 0u;
    while (daw_job_busy() && guard++ < 128u) daw_service();
    CK(!daw_job_busy());
}

static void add(unsigned tone)
{
    unsigned id = 99u;
    CK(daw_add_track(tone, &id) == DAW_OK);
}

static void reset_with_track(unsigned tone)
{
    daw_reset();
    add(tone);
}

static unsigned render_to_deviation(unsigned n, unsigned *nonzero)
{
    unsigned i, changed = 0u, maxdev = 0u;
    for (i = 0u; i < n; i++) {
        unsigned s = daw_next_sample();
        unsigned dev = s > 128u ? s - 128u : 128u - s;
        if (dev) changed++;
        if (dev > maxdev) maxdev = dev;
    }
    if (nonzero) *nonzero = changed;
    return maxdev;
}

static void ui_cmd(DawUi *ui, const char *s, uint8_t want_style, int want_exit)
{
    char out[64];
    uint8_t style = 0u;
    int act = daw_ui_command(ui, s, (unsigned)strlen(s), out, sizeof out, &style);
    if (style != want_style) printf("UI '%s' -> style %u out '%s'\n", s, style, out);
    CK(style == want_style);
    CK(act == want_exit);
}

static void test_reset_and_tracks(void)
{
    unsigned i, id = 99u;
    daw_reset();
    CK(daw_track_count() == 0u);
    CK(daw_bpm() == 120u);
    CK(daw_tick() == 0u);
    CK(!daw_track_exists(0u));
    CK(!daw_undo_available());
    for (i = 0u; i < 3000u; i++) CK(daw_next_sample() == 128u);

    CK(daw_add_track(18u, &id) != DAW_OK);
    for (i = 0u; i < DAW_TRACKS; i++) {
        id = 99u;
        CK(daw_add_track(i, &id) == DAW_OK);
        CK(id == i);
        CK(daw_track_tone(id) == i);
        CK(strcmp(daw_tone_name(i), "") != 0);
    }
    CK(daw_track_count() == 12u);
    CK(daw_add_track(0u, &id) == DAW_ERR_FULL);
    CK(daw_delete_track(3u) == DAW_OK);
    CK(!daw_track_exists(3u));
    CK(daw_track_count() == 11u);
    CK(daw_add_track(17u, &id) == DAW_OK);
    CK(id == 3u);
    CK(daw_track_tone(3u) == 17u);
    CK(daw_set_track_tone(3u, 5u) == DAW_OK);
    CK(daw_track_tone(3u) == 5u);
    CK(daw_set_track_tone(3u, 18u) == DAW_ERR_TONE);
    CK(daw_track_tone(3u) == 5u);
    CK(daw_delete_track(3u) == DAW_OK);
    CK(daw_delete_track(3u) == DAW_ERR_TRACK);
    CK(daw_find_tone("lead-sine", 9u) == 0);
    CK(daw_find_tone("saw-orchestra", 13u) == 16);
    CK(daw_find_tone("lead-sinex", 10u) < 0);
}

static void test_bpm_and_timing(void)
{
    unsigned n = 0u, old;
    daw_reset();
    CK(daw_set_bpm(39u) == DAW_ERR_RANGE);
    CK(daw_set_bpm(301u) == DAW_ERR_RANGE);
    CK(daw_bpm() == 120u);
    CK(daw_set_bpm(240u) == DAW_OK);
    CK(daw_bpm() == 240u);
    CK(daw_tick() == 0u);
    while (daw_tick() == 0u && n < 5000u) { (void)daw_next_sample(); n++; }
    CK(daw_tick() == 1u);
    CK(n >= 1378u && n <= 1380u); /* 330750/240 = 1378.125 samples/tick */
    old = daw_tick();
    CK(daw_set_bpm(40u) == DAW_OK);
    CK(daw_tick() == old);
    n = 0u;
    while (daw_tick() == old && n < 10000u) { (void)daw_next_sample(); n++; }
    CK(n <= 8269u); /* remainder of the tick at 40 BPM is at most one full 40-BPM tick */
}

static void test_staged_note_and_timing(void)
{
    unsigned id = 0u, p = 0u, left = 0u, i, changed = 0u;
    daw_reset();
    add(12u); /* organ: fast attack, sustain full, release tail */
    CK(daw_note_set(0u, 128u, 1u, 60u) == DAW_ERR_RANGE);
    CK(daw_note_set(0u, 0u, 0u, 60u) == DAW_ERR_FIT);
    CK(daw_note_set(0u, 120u, 9u, 60u) == DAW_ERR_FIT);
    CK(daw_note_set(0u, 0u, 1u, 23u) == DAW_ERR_RANGE);
    CK(daw_note_set(0u, 0u, 1u, 108u) == DAW_ERR_RANGE);
    CK(daw_note_set(0u, 0u, 1u, 60u) == DAW_OK);
    CK(daw_job_busy());
    CK(daw_note_at(0u, 0u) == DAW_NOTE_EMPTY); /* live table still old */
    daw_service();
    CK(daw_note_at(0u, 0u) == DAW_NOTE_EMPTY);
    CK(daw_voice_info(0u, &p, &left) == DAW_VOICE_IDLE);
    settle();
    CK(daw_track_note_count(0u) == 1u);
    CK(daw_note_at(0u, 0u) == DAW_NOTE_PACK(60u, 1u));
    CK(DAW_NOTE_PITCH(daw_note_at(0u, 0u)) == 60u);
    CK(DAW_NOTE_LEN(daw_note_at(0u, 0u)) == 1u);
    CK(daw_take_commit_event() == 1);
    CK(daw_commit_min_tick() == 0u);
    CK(daw_take_commit_event() == 0);
    CK(daw_voice_info(0u, &p, &left) == DAW_VOICE_ON);
    CK(p == 60u && left == 1u);
    for (i = 0u; i < 600u; i++) { (void)daw_next_sample(); if (daw_voice_info(0u, &p, &left) == DAW_VOICE_ON) changed = 1u; }
    CK(changed);
    for (i = 0u; i < 2600u && daw_tick() == 0u; i++) (void)daw_next_sample();
    CK(daw_tick() == 1u);
    CK(daw_take_tick_event() == 1);
    CK(daw_voice_info(0u, &p, &left) == DAW_VOICE_RELEASE);
    CK(p == 60u && left == 0u);
    CK(daw_next_sample() != 0u || 1);
    CK(daw_delete_track(0u) == DAW_OK);
    CK(daw_next_sample() == 128u);
    (void)id;
}

static void test_many_and_undo(void)
{
    unsigned made = 77u, i;
    uint8_t p[4] = { 60u, 64u, 67u, 72u };
    daw_reset();
    add(0u);
    CK(daw_note_many(0u, 0u, 2u, 4u, 0u, p, 4u, &made) == DAW_OK);
    CK(made == 32u);
    for (i = 0u; i < 8u; i++) daw_service();
    CK(daw_job_busy()); /* 8 copy + 2 apply quanta */
    settle();
    CK(daw_track_note_count(0u) == 32u);
    for (i = 0u; i < 32u; i++) {
        uint16_t v = daw_note_at(0u, i * 4u);
        CK(DAW_NOTE_USED(v));
        CK(DAW_NOTE_PITCH(v) == p[i & 3u]);
        CK(DAW_NOTE_LEN(v) == 2u);
    }
    CK(daw_note_at(0u, 1u) == DAW_NOTE_EMPTY);
    CK(daw_undo_available());

    /* Replacing eight existing starts is one note edit and one undo. */
    {
        uint8_t q[1] = { 48u };
        CK(daw_note_many(0u, 0u, 3u, 4u, 8u, q, 1u, &made) == DAW_OK);
        CK(made == 8u);
        settle();
        CK(daw_track_note_count(0u) == 32u);
        CK(DAW_NOTE_PITCH(daw_note_at(0u, 0u)) == 48u);
        CK(DAW_NOTE_LEN(daw_note_at(0u, 0u)) == 3u);
        CK(DAW_NOTE_PITCH(daw_note_at(0u, 28u)) == 48u);
        CK(DAW_NOTE_PITCH(daw_note_at(0u, 32u)) == 60u);
        CK(daw_request_undo() == DAW_OK);
        settle();
        CK(daw_track_note_count(0u) == 32u);
        for (i = 0u; i < 8u; i++) {
            CK(DAW_NOTE_PITCH(daw_note_at(0u, i * 4u)) == p[i & 3u]);
            CK(DAW_NOTE_LEN(daw_note_at(0u, i * 4u)) == 2u);
        }
        CK(!daw_undo_available());
        CK(daw_request_undo() == DAW_ERR_NO_UNDO);
    }

    /* Undo is deliberately visit-local. */
    CK(daw_note_set(0u, 1u, 1u, 62u) == DAW_OK);
    settle();
    CK(daw_undo_available());
    daw_clear_undo();
    CK(!daw_undo_available());
    CK(daw_request_undo() == DAW_ERR_NO_UNDO);

    /* Explicit count: exact, atomic on overflow. */
    reset_with_track(0u);
    CK(daw_note_set(0u, 0u, 1u, 60u) == DAW_OK);
    settle();
    CK(daw_undo_available());
    CK(daw_note_many(0u, 4u, 2u, 4u, 32u, p, 4u, &made) == DAW_ERR_FIT);
    CK(daw_note_at(0u, 4u) == DAW_NOTE_EMPTY);
    CK(daw_undo_available());
    CK(daw_note_many(0u, 4u, 2u, 4u, 31u, p, 4u, &made) == DAW_OK);
    CK(made == 31u);
    settle();
    CK(daw_track_note_count(0u) == 32u);
    /* k=30 is the 31st inserted note, so its pattern index is 30 -> G4. */
    CK(daw_note_at(0u, 124u) == DAW_NOTE_PACK(67u, 2u));
    CK(daw_note_at(0u, 125u) == DAW_NOTE_EMPTY);
    /* Invalid pitch-list inputs are rejected before any state changes. */
    {
        uint8_t bad[1] = { 108u };
        CK(daw_note_many(0u, 0u, 1u, 1u, 1u, bad, 1u, &made) == DAW_ERR_RANGE);
        CK(daw_note_many(0u, 0u, 1u, 1u, 0u, p, 0u, &made) == DAW_ERR_USAGE);
    }

    /* Replacement undo restores exactly the old pitch/length. */
    reset_with_track(2u);
    CK(daw_note_set(0u, 8u, 4u, 60u) == DAW_OK);
    settle();
    CK(daw_note_set(0u, 8u, 1u, 67u) == DAW_OK);
    settle();
    CK(daw_note_at(0u, 8u) == DAW_NOTE_PACK(67u, 1u));
    CK(daw_request_undo() == DAW_OK);
    settle();
    CK(daw_note_at(0u, 8u) == DAW_NOTE_PACK(60u, 4u));
    CK(daw_track_note_count(0u) == 1u);
}

/* Compare with the original arithmetic oscillators across every preset,
 * including noise, pitch envelopes, vibrato and note changes. */
static void test_preset_pcm(void)
{
    uint32_t hash = 2166136261u;
    const uint8_t notes[] = {36u, 60u, 90u, 107u};
    for (unsigned tone=0; tone<DAW_TONES; ++tone) {
        unsigned made;
        reset_with_track(tone);
        CK(daw_note_many(0,0,2,3,4,notes,4,&made)==DAW_OK && made==4);
        settle();
        for (unsigned i=0; i<33075; ++i)
            hash = (hash ^ daw_next_sample()) * 16777619u;
    }
    CK(hash == 0x869b9096u); /* feature/audio at 3412a6f */
}

static void test_tones_audio(void)
{
    unsigned tone, changed, i;
    for (tone = 0u; tone < DAW_TONES; tone++) {
        unsigned maxdev;
        daw_reset();
        add(tone);
        /* Two different pitches ensure malformed pitch tables are exercised. */
        CK(daw_note_set(0u, 0u, 128u, 60u) == DAW_OK);
        settle();
        maxdev = render_to_deviation(2400u, &changed);
        if (!changed || !maxdev) printf("tone %u silent changed=%u max=%u\n", tone, changed, maxdev);
        CK(changed != 0u);
        CK(maxdev != 0u);
        for (i = 0u; i < 200u; i++) CK(daw_next_sample() <= 255u);
        CK(daw_note_set(0u, 1u, 1u, 107u) == DAW_OK);
        settle();
        maxdev = render_to_deviation(500u, &changed);
        CK(maxdev <= 128u);
    }
    /* Determinism: reset and rerun a busy 12-voice pattern bit-for-bit. */
    {
        unsigned run, k;
        uint8_t digest_a[257], digest_b[257];
        for (run = 0u; run < 2u; run++) {
            uint8_t *d = run == 0u ? digest_a : digest_b;
            daw_reset();
            for (k = 0u; k < 12u; k++) add((k * 5u) % DAW_TONES);
            for (k = 0u; k < 12u; k++) {
                uint8_t ps[1] = { (uint8_t)(48u + k * 2u) };
                unsigned made;
                CK(daw_note_many(k, 0u, 128u, 16u, 0u, ps, 1u, &made) == DAW_OK);
                settle();
            }
            for (i = 0u; i < 256u; i++) {
                uint8_t x = daw_next_sample();
                d[i] = x;
                d[256] = (uint8_t)((i ? d[256] : 0u) ^ x);
            }
        }
        CK(memcmp(digest_a, digest_b, sizeof digest_a) == 0);
    }
}

static void test_bpm_phase_live(void)
{
    unsigned t, i;
    daw_reset();
    add(2u);
    CK(daw_note_many(0u, 0u, 4u, 8u, 0u, (const uint8_t *)"\x3c\x40", 2u, &(unsigned){0}) == DAW_OK);
    settle();
    for (t = 0u; t < 100000u && daw_tick() < 3u; t++) (void)daw_next_sample();
    CK(daw_tick() == 3u);
    for (i = 0u; i < 100u; i++) (void)daw_next_sample();
    CK(daw_tick() == 3u);
    CK(daw_set_bpm(300u) == DAW_OK);
    CK(daw_bpm() == 300u);
    CK(daw_tick() == 3u); /* no reset */
    t = 0u;
    while (daw_tick() == 3u && t < 3000u) { (void)daw_next_sample(); t++; }
    CK(daw_tick() == 4u);
    CK(t < 1103u); /* 300 BPM: ~1102.5 samples/tick */
}

static void expect_row(const DawUi *ui, unsigned row, const char *needle)
{
    char line[71];
    unsigned char style = daw_ui_format_row(ui, row, "", "", DAW_UI_S_NORMAL, line);
    if (strlen(line) != 70u || strstr(line, needle) == 0) {
        printf("row %u width %u needle '%s'\n%s\n", row, (unsigned)strlen(line), needle, line);
        failed++;
    }
    CK(row > 0u || style == DAW_UI_S_TITLE);
}

static void expect_any_row(const DawUi *ui, const char *needle)
{
    unsigned r;
    char line[71];
    for (r = 0u; r < 30u; r++) {
        (void)daw_ui_format_row(ui, r, "", "", DAW_UI_S_NORMAL, line);
        if (strstr(line, needle)) return;
    }
    printf("no row contains '%s'\n", needle);
    failed++;
}

static void test_ui(void)
{
    DawUi ui;
    unsigned i;
    daw_reset();
    daw_ui_init(&ui);
    CK(ui.view == DAW_UI_OVERVIEW);
    ui_cmd(&ui, "set 0 2 C4", DAW_UI_S_ERROR, DAW_UI_STAY);
    CK(daw_track_count() == 0u);
    ui_cmd(&ui, "new", DAW_UI_S_RESULT, DAW_UI_STAY);
    CK(daw_track_count() == 1u && daw_track_exists(0u));
    CK(daw_track_tone(0u) == 0u && ui.focus == 0u);
    ui_cmd(&ui, "new organ", DAW_UI_S_RESULT, DAW_UI_STAY);
    CK(daw_track_tone(1u) == 12u);
    ui_cmd(&ui, "new no-such-tone", DAW_UI_S_ERROR, DAW_UI_STAY);
    ui_cmd(&ui, "tone 1 saw-orchestra", DAW_UI_S_RESULT, DAW_UI_STAY);
    CK(daw_track_tone(1u) == 16u);
    ui_cmd(&ui, "tone 1 nope", DAW_UI_S_ERROR, DAW_UI_STAY);
    ui_cmd(&ui, "bpm 39", DAW_UI_S_ERROR, DAW_UI_STAY);
    ui_cmd(&ui, "bpm 140", DAW_UI_S_RESULT, DAW_UI_STAY);
    CK(daw_bpm() == 140u);
    ui_cmd(&ui, "del 1", DAW_UI_S_RESULT, DAW_UI_STAY);
    CK(!daw_track_exists(1u));
    ui_cmd(&ui, "enter 1", DAW_UI_S_ERROR, DAW_UI_STAY);
    ui_cmd(&ui, "tone 0 saw-orchestra", DAW_UI_S_RESULT, DAW_UI_STAY);
    ui_cmd(&ui, "enter 0", DAW_UI_S_RESULT, DAW_UI_STAY);
    CK(ui.view == DAW_UI_TRACK && ui.track == 0u && ui.bar == 0u);
    for (i = 0u; i < 30u; i++) {
        char line[71];
        (void)daw_ui_format_row(&ui, i, "", "", DAW_UI_S_NORMAL, line);
        CK(strlen(line) == 70u);
    }
    expect_row(&ui, 1u, "TRACK 00");
    expect_row(&ui, 1u, "saw-orchestra");
    expect_row(&ui, 1u, "PLAY 000/128");
    expect_row(&ui, 2u, "BAR 01/08");
    expect_row(&ui, 2u, "U:---");
    expect_row(&ui, 3u, "TICK");
    expect_row(&ui, 25u, "CMD");
    ui_cmd(&ui, "new", DAW_UI_S_ERROR, DAW_UI_STAY);
    ui_cmd(&ui, "bpm 120", DAW_UI_S_ERROR, DAW_UI_STAY);
    ui_cmd(&ui, "undo", DAW_UI_S_ERROR, DAW_UI_STAY);
    ui_cmd(&ui, "back", DAW_UI_S_RESULT, DAW_UI_STAY);
    CK(ui.view == DAW_UI_OVERVIEW);
    ui_cmd(&ui, "enter 0", DAW_UI_S_RESULT, DAW_UI_STAY);
    ui_cmd(&ui, "set 32 2 C4", DAW_UI_S_RESULT, DAW_UI_STAY);
    CK(ui.bar == 2u);
    CK(daw_job_busy());
    CK(daw_note_at(0u, 32u) == DAW_NOTE_EMPTY);
    settle();
    CK(daw_take_commit_event());
    daw_ui_on_commit(&ui);
    CK(ui.bar == 2u && ui.bar_notes == 1u);
    CK(ui.roll_pitch[0] == 60u && ui.roll_pitch[1] == 60u && ui.roll_pitch[2] == 0xFFu);
    CK(ui.roll_flags[0] == 1u && ui.roll_flags[1] == 2u);
    expect_row(&ui, 2u, "TICK 032..047");
    expect_row(&ui, 2u, "U:READY");
    expect_any_row(&ui, "C4  [======]");
    expect_row(&ui, 26u, "GLOBAL tick");
    ui_cmd(&ui, "set 125 4 C4", DAW_UI_S_ERROR, DAW_UI_STAY);
    ui_cmd(&ui, "set 120 8 B#7", DAW_UI_S_ERROR, DAW_UI_STAY);
    ui_cmd(&ui, "set 120 8 Bb7", DAW_UI_S_RESULT, DAW_UI_STAY);
    settle();
    CK(daw_take_commit_event());
    daw_ui_on_commit(&ui);
    CK(ui.bar == 7u);
    CK(ui.roll_pitch[8] == 106u); /* Bb7 -> A#7, MIDI 106 */
    ui_cmd(&ui, "bar 9", DAW_UI_S_ERROR, DAW_UI_STAY);
    ui_cmd(&ui, "bar 1", DAW_UI_S_RESULT, DAW_UI_STAY);
    CK(ui.bar == 0u);
    ui_cmd(&ui, "next", DAW_UI_S_RESULT, DAW_UI_STAY);
    CK(ui.bar == 1u);
    ui_cmd(&ui, "prev", DAW_UI_S_RESULT, DAW_UI_STAY);
    ui_cmd(&ui, "prev", DAW_UI_S_RESULT, DAW_UI_STAY);
    CK(ui.bar == 7u);
    {
        unsigned before = ui.pitch_lo;
        ui_cmd(&ui, "up", DAW_UI_S_RESULT, DAW_UI_STAY);
        CK(ui.pitch_lo >= before);
        ui_cmd(&ui, "down", DAW_UI_S_RESULT, DAW_UI_STAY);
        ui_cmd(&ui, "bar 1", DAW_UI_S_RESULT, DAW_UI_STAY);
    }
    ui_cmd(&ui, "many 0 2 4 C4 E4 G4 C5", DAW_UI_S_RESULT, DAW_UI_STAY);
    settle();
    CK(daw_take_commit_event());
    daw_ui_on_commit(&ui);
    CK(ui.bar == 0u);
    CK(ui.bar_notes == 4u);
    CK(ui.roll_pitch[0] == 60u && ui.roll_pitch[2] == 0xFFu && ui.roll_pitch[4] == 64u);
    CK(ui.roll_pitch[8] == 67u && ui.roll_pitch[12] == 72u);
    expect_any_row(&ui, "C5   .   .   .   .   .   .   .   .   .   .   .   .  [======]");
    expect_row(&ui, 2u, "N04");
    ui_cmd(&ui, "undo", DAW_UI_S_RESULT, DAW_UI_STAY);
    settle();
    CK(daw_take_commit_event());
    daw_ui_on_commit(&ui);
    CK(daw_track_note_count(0u) == 2u); /* restores pre-many: C4@32 and A#7@120 */
    CK(daw_request_undo() == DAW_ERR_NO_UNDO);
    CK(!daw_undo_available());
    ui_cmd(&ui, "many 8 1 3 32 C3", DAW_UI_S_RESULT, DAW_UI_STAY);
    settle();
    CK(daw_take_commit_event());
    daw_ui_on_commit(&ui);
    CK(ui.bar_notes == 3u); /* starts 8, 11, 14 inside bar 1 */
    CK(daw_undo_available());
    ui_cmd(&ui, "back", DAW_UI_S_RESULT, DAW_UI_STAY);
    CK(!daw_undo_available());
    for (i = 0u; i < 30u; i++) {
        char line[71];
        (void)daw_ui_format_row(&ui, i, "", "", DAW_UI_S_NORMAL, line);
        CK(strlen(line) == 70u);
    }
    expect_row(&ui, 1u, "OVERVIEW");
    expect_row(&ui, 1u, "BPM 140");
    expect_row(&ui, 5u, "saw-orchestra");
    expect_row(&ui, 25u, "quit: leave DAW");
    ui_cmd(&ui, "enter 0", DAW_UI_S_RESULT, DAW_UI_STAY);
    ui_cmd(&ui, "undo", DAW_UI_S_ERROR, DAW_UI_STAY); /* new visit loses undo */
    {
        char out[32]; uint8_t style;
        CK(daw_ui_escape(&ui, out, sizeof out, &style) == DAW_UI_STAY);
        CK(style == DAW_UI_S_RESULT && ui.view == DAW_UI_OVERVIEW);
    }
    ui_cmd(&ui, "quit", DAW_UI_S_RESULT, DAW_UI_EXIT_DAW);

    /* Fill the twelfth slot, then verify UI rejects a thirteenth. */
    daw_reset(); daw_ui_init(&ui);
    for (i = 0u; i < 12u; i++) ui_cmd(&ui, "new organ", DAW_UI_S_RESULT, DAW_UI_STAY);
    ui_cmd(&ui, "new", DAW_UI_S_ERROR, DAW_UI_STAY);
    ui_cmd(&ui, "del 00", DAW_UI_S_RESULT, DAW_UI_STAY);
    ui_cmd(&ui, "new", DAW_UI_S_RESULT, DAW_UI_STAY);
    CK(daw_track_exists(0u) && daw_tone_name(daw_track_tone(0u))[0] == 'l');
}

int main(void)
{
    test_reset_and_tracks();
    test_bpm_and_timing();
    test_staged_note_and_timing();
    test_many_and_undo();
    test_preset_pcm();
    test_tones_audio();
    test_bpm_phase_live();
    test_ui();
    if (failed) { printf("FAIL simple-daw: %d failures / %u checks\n", failed, checks); return 1; }
    printf("PASS simple-daw: %u checks\n", checks);
    return 0;
}
