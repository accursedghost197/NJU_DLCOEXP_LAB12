/* simple-daw: editable, always-running 8-bar loop engine.
 *
 * Real-time path (daw_next_sample) only advances a Q32 tick accumulator,
 * renders at most 12 monophonic tones copied from audio-decoder, mixes and
 * clamps.  There is no division, floating point or allocation in that path.
 * All tone setup divisions happen once when the DAW is entered.
 *
 * Edits use a 13th note buffer as a transaction shadow.  daw_service() copies
 * and mutates a bounded number of cells per audio gap, then swaps the buffer
 * index atomically.  Audio therefore never observes a half-applied command.
 */
#include <stddef.h>
#include "daw.h"
#include "daw_timbres.h"

/* The freestanding firmware normally gets memset from audio-decoder's
 * board_libc.c.  LTO can synthesize a new memset call after that definition
 * has already been lowered away; this weak fallback keeps the engine linkable
 * without touching audio-decoder.  The strong board_libc version is used
 * whenever it survives. */
#if defined(__GNUC__)
__attribute__((weak, noinline, used))
void *memset(void *dst, int c, size_t n)
{
    volatile unsigned char *d = (volatile unsigned char *)dst;
    while (n--) *d++ = (unsigned char)c;
    return dst;
}
#endif

/* ---- Configuration copied from audio-decoder's DSP ---------------------- */
#define DAW_FS                 22050u
#define DAW_SQ_EDGE_SHIFT      4u
#define DAW_SAW_EDGE_SHIFT     4u
#define DAW_PULSE_DUTY_NUM     1u
#define DAW_PULSE_DUTY_DEN     3u
#define DAW_NOISE_SEED         0xACE1u
#define DAW_ENV_UNIT_MS        4u
#define DAW_LFO_UNIT_MS        16u
#define DAW_MIX_SHIFT          1
#define DAW_PITCH_INC_MAX      2440000000u
#define DAW_JOB_QUANTUM        16u     /* notes or 2-byte cells per service */
#define DAW_COPY_CELLS         16u     /* shadow cells copied per service */

extern const unsigned char  daw_sine[256];
extern const unsigned short daw_pitch_ratio[256];
extern const uint32_t       daw_pitch_inc[DAW_PITCH_MAX - DAW_PITCH_MIN + 1u];

enum { DAW_ENV_A = 0, DAW_ENV_H, DAW_ENV_D, DAW_ENV_S, DAW_ENV_R, DAW_ENV_OFF };
enum { DAW_JOB_NONE = 0, DAW_JOB_SET = 1, DAW_JOB_MANY = 2, DAW_JOB_UNDO = 3 };
enum { DAW_PHASE_COPY = 0, DAW_PHASE_APPLY = 1 };

typedef struct {
    uint32_t acc;
    uint32_t h_end;
    uint32_t hold_n;
    uint32_t r_inv;
    uint16_t inc_a;
    uint16_t inc_d;
    uint16_t inc_r;
    uint8_t  state;
    uint8_t  s_lvl;
} DawEnv;

typedef struct {
    uint32_t h_end;
    uint32_t r_inv;
    uint16_t inc_a;
    uint16_t inc_d;
    uint8_t  state;
    uint8_t  s_lvl;
} DawEnvSetup;

typedef struct {
    uint32_t phase;
    uint32_t inc;
} DawLfo;

typedef struct {
    uint32_t phase;
    uint32_t phase_inc;
    DawEnv   venv;
    DawEnv   penv;
    DawLfo   lv;
    DawLfo   lp;
    uint16_t ticks_left;
    uint8_t  active;
    const DawTimb *timbre;
    const uint8_t *wave;
    int32_t gain;
    uint8_t  pitch;
    uint8_t  start_tick;
} DawVoice;

typedef struct {
    uint8_t used;
    uint8_t tone;
    uint8_t buf;
    uint8_t n_notes;
} DawTrack;

typedef struct {
    DawEnvSetup venv;
    DawEnvSetup penv;
    uint32_t    lv_inc;
    uint32_t    lp_inc;
} DawToneRt;

typedef struct {
    uint8_t  type;
    uint8_t  phase;
    uint8_t  track;
    uint8_t  start;
    uint8_t  len;
    uint8_t  interval;
    uint8_t  pitch_count;
    uint8_t  pitches[DAW_PATTERN_MAX];
    uint8_t  pat_idx;
    uint8_t  copied;
    uint16_t total;
    uint16_t pos;
    uint8_t  new_count;
    uint8_t  min_tick;
} DawJob;

static uint16_t  g_pool[DAW_TRACKS + 1u][DAW_TICKS];
static DawTrack  g_tracks[DAW_TRACKS];
static DawVoice  g_voices[DAW_TRACKS];
static DawToneRt g_tone_rt[DAW_TONES];
static DawJob    g_job;
static uint8_t   g_scratch;
static uint8_t   g_tracks_used;
static uint16_t  g_bpm;
static uint8_t   g_tick;
static uint8_t   g_tick_event;
static uint8_t   g_commit_event;
static uint8_t   g_commit_min_tick;
static uint8_t   g_tones_ready;
static uint16_t  g_lfsr;
static uint32_t  g_tick_acc;
static uint32_t  g_tick_inc;
static uint8_t   g_undo_valid;
static uint8_t   g_undo_track;
static uint16_t  g_undo_count;
static uint8_t   g_undo_idx[DAW_TICKS];
static uint16_t  g_undo_old[DAW_TICKS];

/* Deliberately volatile: keeps freestanding LTO from turning a guaranteed-zero
 * loop into an external memset reference in this self-contained engine. */
static void daw_clear_cells(uint8_t buf)
{
    volatile uint16_t *p = g_pool[buf];
    unsigned i;
    for (i = 0u; i < DAW_TICKS; i++) p[i] = DAW_NOTE_EMPTY;
}

/* ---- Oscillator/pitch helpers (copied from audio-decoder, DAW-local) ---- */

#define DAW_OSC_W   (256u >> DAW_SQ_EDGE_SHIFT)
#define DAW_OSC_SW  (256u >> DAW_SAW_EDGE_SHIFT)
#define DAW_OSC_SE  (256u - DAW_OSC_SW)
#define DAW_OSC_B   ((256u * DAW_PULSE_DUTY_NUM) / DAW_PULSE_DUTY_DEN)
#define DAW_OSC_SAW_RECIP  (((255u << 8) / (DAW_OSC_SE - 1u)) + 1u)
#define DAW_OSC_SAW_EDGE_RECIP (((255u << 8) / (DAW_OSC_SW - 1u)) + 1u)

static inline uint8_t daw_osc_ease(uint8_t t)
{
    if (t < 128u) {
        uint16_t v = (uint16_t)t * t;
        return (uint8_t)(v >> 7);
    } else {
        uint16_t m = (uint16_t)(255u - t);
        uint16_t v = m * m;
        return (uint8_t)(255u - (v >> 7));
    }
}

/* Same arithmetic shapes as the decoder's osc_render.  Noise advances the
 * single deterministic LFSR only when a noise voice is actually rendered. */
static inline uint8_t daw_osc_render(uint8_t idx, uint8_t x)
{
    switch (idx) {
    case 1u:
        return daw_sine[x];
    case 2u:
        if (x < DAW_OSC_W) return daw_osc_ease((uint8_t)(x << DAW_SQ_EDGE_SHIFT));
        if (x < 128u) return 255u;
        if (x < 128u + DAW_OSC_W)
            return (uint8_t)(255u - daw_osc_ease((uint8_t)((x - 128u) << DAW_SQ_EDGE_SHIFT)));
        return 0u;
    case 3u:
        return (x < 128u) ? (uint8_t)(x << 1) : (uint8_t)((255u - x) << 1);
    case 4u:
        if (x < DAW_OSC_W) return daw_osc_ease((uint8_t)(x << DAW_SQ_EDGE_SHIFT));
        if (x < DAW_OSC_B) return 255u;
        if (x < DAW_OSC_B + DAW_OSC_W)
            return (uint8_t)(255u - daw_osc_ease((uint8_t)((x - DAW_OSC_B) << DAW_SQ_EDGE_SHIFT)));
        return 0u;
    case 5u:
        g_lfsr ^= (uint16_t)(g_lfsr << 7);
        g_lfsr ^= (uint16_t)(g_lfsr >> 9);
        g_lfsr ^= (uint16_t)(g_lfsr << 8);
        return (uint8_t)(g_lfsr >> 8);
    case 6u:
        if (x < DAW_OSC_SE)
            return (uint8_t)(((uint32_t)x * DAW_OSC_SAW_RECIP) >> 8);
        {
            uint32_t t = ((uint32_t)(x - DAW_OSC_SE) * DAW_OSC_SAW_EDGE_RECIP) >> 8;
            if (t > 255u) t = 255u;
            return (uint8_t)(255u - daw_osc_ease((uint8_t)t));
        }
    default:
        return DAW_OUT_MID;
    }
}

static inline uint32_t daw_pitch_apply(uint32_t inc, int32_t m)
{
    int32_t q, rem;
    uint32_t r;
    if (m == 0) return inc;
    // Ordinary vibrato stays within half an octave. Avoid integer DIV
    // and octave clamping for these samples without changing rounding.
    if ((uint32_t)(m + 96) < 192u) {
        r = daw_pitch_ratio[(uint32_t)(m + 128)];
        return (inc >> 13) * r + (((inc & 0x1FFFu) * r) >> 13);
    }
    q = (m >= 0) ? (m + 96) / 192 : -((-m + 95) / 192);
    rem = m - q * 192;
    if (q > 4) q = 4;
    if (q < -4) q = -4;
    if (q > 0) {
        uint32_t cap = DAW_PITCH_INC_MAX >> q;
        inc = (inc > cap) ? cap : (inc << q);
    } else if (q < 0) {
        inc >>= (uint32_t)(-q);
    }
    r = daw_pitch_ratio[(uint32_t)(rem + 128)];
    return (inc >> 13) * r + (((inc & 0x1FFFu) * r) >> 13);
}

/* ---- Precomputed envelopes / LFOs --------------------------------------- */

static void daw_env_setup(DawEnvSetup *s, uint8_t a, uint8_t h, uint8_t d,
                          uint8_t sus, uint8_t r)
{
    uint32_t A = (uint32_t)a * DAW_ENV_UNIT_MS * DAW_FS / 1000u;
    uint32_t H = (uint32_t)h * DAW_ENV_UNIT_MS * DAW_FS / 1000u;
    uint32_t D = (uint32_t)d * DAW_ENV_UNIT_MS * DAW_FS / 1000u;
    uint32_t R = (uint32_t)r * DAW_ENV_UNIT_MS * DAW_FS / 1000u;
    uint32_t T = (uint32_t)(255u - sus) << 8;

    s->h_end = H;
    /* Q16 reciprocal rounded up.  Release slope is computed with one MUL. */
    s->r_inv = R ? ((65536u + R - 1u) / R) : 0u;
    s->inc_a = A ? (uint16_t)((65280u + A - 1u) / A) : 0u;
    s->inc_d = D ? (uint16_t)((T + D - 1u) / D) : 0u;
    s->s_lvl = sus;
    if (a == 0u)
        s->state = (h == 0u) ? ((d == 0u) ? DAW_ENV_S : DAW_ENV_D) : DAW_ENV_H;
    else
        s->state = DAW_ENV_A;
}

static uint32_t daw_lfo_increment(uint8_t period_units)
{
    uint32_t n = (uint32_t)period_units * DAW_LFO_UNIT_MS * DAW_FS / 1000u;
    if (n == 0u) return 0u;
    {
        uint32_t q = 0xFFFFFFFFu / n;
        uint32_t r = 0xFFFFFFFFu % n + 1u;
        return (r >= n) ? q + 1u : q;
    }
}

/* Called once on first DAW entry.  Its divisions are not in playback path. */
// Build the 8-bit periodic waveforms once. Noise remains stateful.
static uint8_t g_waves[7][256];

static void daw_prepare_tones(void)
{
    unsigned i;
    if (g_tones_ready) return;
    for (i = 0; i < 7; ++i)
        if (i != 5)
            for (unsigned x = 0; x < 256; ++x)
                g_waves[i][x] = daw_osc_render((uint8_t)i, (uint8_t)x);
    for (i = 0u; i < DAW_TONES; i++) {
        const DawTimb *t = &daw_tones[i].timb;
        DawToneRt *rt = &g_tone_rt[i];
        daw_env_setup(&rt->venv, t->a, t->h, t->d, t->s, t->r);
        daw_env_setup(&rt->penv, t->pa, t->ph, t->pd, t->ps, t->pr);
        rt->lv_inc = t->vlfo_en ? daw_lfo_increment(t->vper) : 0u;
        rt->lp_inc = t->plfo_en ? daw_lfo_increment(t->pper) : 0u;
    }
    g_tones_ready = 1u;
}

static uint32_t daw_bpm_increment(unsigned bpm)
{
    /* floor(bpm * 2^32 / 330750), split so both divisions are 32-bit. */
    uint32_t hi = (uint32_t)bpm << 20;
    uint32_t q = hi / 330750u;
    uint32_t r = hi % 330750u;
    return (q << 12) + ((r << 12) / 330750u);
}

/* ---- Voice --------------------------------------------------------------- */

static void daw_voice_load_env(DawEnv *e, const DawEnvSetup *s)
{
    /* Decoder env_start: a==0 starts at full level (percussive presets). */
    e->acc = s->inc_a ? 0u : 65280u;
    e->h_end = s->h_end;
    e->hold_n = 0u;
    e->r_inv = s->r_inv;
    e->inc_a = s->inc_a;
    e->inc_d = s->inc_d;
    e->inc_r = 0u;
    e->state = s->state;
    e->s_lvl = s->s_lvl;
}

static inline void daw_env_release(DawEnv *e)
{
    if (e->state == DAW_ENV_R || e->state == DAW_ENV_OFF) return;
    if (e->r_inv == 0u) {
        e->acc = 0u;
        e->state = DAW_ENV_OFF;
        return;
    }
    {
        uint32_t inc = (e->acc * e->r_inv) >> 16;
        if (inc == 0u) inc = 1u;
        e->inc_r = (uint16_t)inc;
        e->state = DAW_ENV_R;
    }
}

static inline uint32_t daw_env_tick(DawEnv *e)
{
    uint32_t target;
    switch (e->state) {
    case DAW_ENV_A:
        e->acc += e->inc_a;
        if (e->acc >= 65280u) {
            e->acc = 65280u;
            e->hold_n = 0u;
            e->state = e->h_end ? DAW_ENV_H : (e->inc_d ? DAW_ENV_D : DAW_ENV_S);
        }
        break;
    case DAW_ENV_H:
        if (e->hold_n >= e->h_end) {
            e->hold_n = 0u;
            e->state = e->inc_d ? DAW_ENV_D : DAW_ENV_S;
        } else {
            e->hold_n++;
        }
        break;
    case DAW_ENV_D:
        target = (uint32_t)e->s_lvl << 8;
        if (e->inc_d == 0u || e->acc <= target + e->inc_d) {
            e->acc = target;
            e->state = DAW_ENV_S;
        } else {
            e->acc -= e->inc_d;
        }
        break;
    case DAW_ENV_S:
        e->acc = (uint32_t)e->s_lvl << 8;
        break;
    case DAW_ENV_R:
        if (e->acc <= e->inc_r) {
            e->acc = 0u;
            e->state = DAW_ENV_OFF;
        } else {
            e->acc -= e->inc_r;
        }
        break;
    default:
        e->acc = 0u;
        break;
    }
    return e->acc >> 8;
}

static void daw_voice_start(uint8_t t, uint8_t tone, uint8_t pitch, uint8_t len)
{
    DawVoice *v = &g_voices[t];
    const DawTimb *tim = &daw_tones[tone].timb;
    const DawToneRt *rt = &g_tone_rt[tone];

    v->phase = 0u;
    v->phase_inc = daw_pitch_inc[pitch - DAW_PITCH_MIN];
    v->ticks_left = len;
    v->active = 1u;
    v->timbre = tim;
    v->wave = tim->osc_idx == 5 ? NULL : g_waves[tim->osc_idx];
    v->gain = ((int32_t)tim->vol * (int32_t)DAW_VOICE_GAIN_VEL) >> 7;
    v->pitch = pitch;
    v->start_tick = g_tick;
    if (tim->venv_en) daw_voice_load_env(&v->venv, &rt->venv);
    if (tim->penv_en) daw_voice_load_env(&v->penv, &rt->penv);
    if (tim->vlfo_en) { v->lv.phase = 0u; v->lv.inc = rt->lv_inc; }
    if (tim->plfo_en) { v->lp.phase = 0u; v->lp.inc = rt->lp_inc; }
}

/* One monophonic decoder voice per track; no detune/echo. */
static int32_t daw_voice_render(DawVoice *v)
{
    const DawTimb *t;
    uint32_t inc;
    int32_t pm = 0, s, vol, env;

    if (!v->active) return 0;
    t = v->timbre;

    if (t->plfo_en) {
        v->lp.phase += v->lp.inc;
        pm += ((int32_t)t->pamt * ((int32_t)daw_sine[(uint8_t)(v->lp.phase >> 24)] - 128)) >> 7;
    }
    if (t->penv_en) {
        int32_t depth = (int32_t)t->depth + (int32_t)t->penv_oct * 192;
        pm += (depth * (int32_t)daw_env_tick(&v->penv)) >> 8;
    }

    inc = v->phase_inc;
    if (pm) inc = daw_pitch_apply(inc, pm);
    v->phase += inc;
    s = (int32_t)(v->wave ? v->wave[v->phase >> 24] : daw_osc_render(5, 0)) - (int32_t)DAW_OUT_MID;

    if (t->venv_en) {
        uint32_t e = daw_env_tick(&v->venv);
        env = (int32_t)e;
        if (v->venv.state == DAW_ENV_OFF || (e == 0u && v->venv.state == DAW_ENV_S))
            v->active = 0u;
    } else {
        env = 255;
    }

    vol = v->gain;
    if (t->vlfo_en) {
        v->lv.phase += v->lv.inc;
        vol += ((int32_t)t->vamt * ((int32_t)daw_sine[(uint8_t)(v->lv.phase >> 24)] - 128)) >> 7;
        if (vol < 0) vol = 0;
        else if (vol > 255) vol = 255;
    }
    return (s * vol * env) >> 16;
}

/* ---- Note buffer helpers ------------------------------------------------ */

static inline uint16_t daw_cell(unsigned t, unsigned tick)
{
    return g_pool[g_tracks[t].buf][tick];
}

/* ---- Tick boundary ------------------------------------------------------- */

static void daw_advance_tick(void)
{
    unsigned i;

    g_tick++;
    if (g_tick >= DAW_TICKS) g_tick = 0u;

    /* Existing notes first; a same-track new note below then preempts. */
    for (i = 0u; i < DAW_TRACKS; i++) {
        DawVoice *v = &g_voices[i];
        if (v->active && v->ticks_left) {
            v->ticks_left--;
            if (v->ticks_left == 0u) {
                const DawTimb *tim = v->timbre;
                if (tim->venv_en) {
                    daw_env_release(&v->venv);
                    if (tim->penv_en) daw_env_release(&v->penv);
                } else {
                    v->active = 0u;
                }
            }
        }
    }

    for (i = 0u; i < DAW_TRACKS; i++) {
        const DawTrack *tr = &g_tracks[i];
        uint16_t cell;
        if (!tr->used) continue;
        cell = daw_cell(i, g_tick);
        if (DAW_NOTE_USED(cell))
            daw_voice_start((uint8_t)i, tr->tone,
                            (uint8_t)DAW_NOTE_PITCH(cell), (uint8_t)DAW_NOTE_LEN(cell));
    }
    g_tick_event = 1u;
}

/* ---- Public lifecycle/read API ------------------------------------------ */

void daw_reset(void)
{
    unsigned i;
    daw_prepare_tones();
    for (i = 0u; i <= DAW_TRACKS; i++) daw_clear_cells((uint8_t)i);
    for (i = 0u; i < DAW_TRACKS; i++) {
        g_tracks[i].used = 0u;
        g_tracks[i].tone = 0u;
        g_tracks[i].buf = (uint8_t)i;
        g_tracks[i].n_notes = 0u;
        g_voices[i].active = 0u;
        g_voices[i].ticks_left = 0u;
        g_voices[i].start_tick = 0u;
        g_voices[i].pitch = 0u;
        g_voices[i].timbre = NULL;
        g_voices[i].phase = 0u;
        g_voices[i].phase_inc = 0u;
        g_voices[i].venv.state = DAW_ENV_OFF;
        g_voices[i].penv.state = DAW_ENV_OFF;
    }
    g_scratch = (uint8_t)DAW_TRACKS;
    g_tracks_used = 0u;
    g_bpm = DAW_BPM_DEFAULT;
    g_tick = 0u;
    g_tick_acc = 0u;
    g_tick_inc = daw_bpm_increment(g_bpm);
    g_tick_event = 0u;
    g_commit_event = 0u;
    g_commit_min_tick = 0u;
    g_lfsr = DAW_NOISE_SEED;
    g_job.type = DAW_JOB_NONE;
    g_undo_valid = 0u;
    g_undo_track = 0u;
    g_undo_count = 0u;
}

uint8_t daw_next_sample(void)
{
    uint32_t next = g_tick_acc + g_tick_inc;
    int32_t acc = 0;
    unsigned i;

    if (next < g_tick_acc) daw_advance_tick();
    g_tick_acc = next;

    for (i = 0u; i < DAW_TRACKS; i++) {
        DawVoice *v = &g_voices[i];
        if (v->active) acc += daw_voice_render(v);
    }
    acc = (acc >> DAW_MIX_SHIFT) + (int32_t)DAW_OUT_MID;
    if (acc < 0) return 0u;
    if (acc > 255) return 255u;
    return (uint8_t)acc;
}

int daw_take_tick_event(void) { int v = g_tick_event; g_tick_event = 0u; return v; }
int daw_take_commit_event(void) { int v = g_commit_event; g_commit_event = 0u; return v; }
unsigned daw_commit_min_tick(void) { return g_commit_min_tick; }
int daw_job_busy(void) { return g_job.type != DAW_JOB_NONE; }
unsigned daw_bpm(void) { return g_bpm; }
unsigned daw_tick(void) { return g_tick; }
unsigned daw_track_count(void) { return g_tracks_used; }

int daw_track_exists(unsigned t)
{
    return t < DAW_TRACKS && g_tracks[t].used;
}

unsigned daw_track_tone(unsigned t)
{
    return daw_track_exists(t) ? g_tracks[t].tone : 0u;
}

unsigned daw_track_note_count(unsigned t)
{
    return daw_track_exists(t) ? g_tracks[t].n_notes : 0u;
}

uint16_t daw_note_at(unsigned t, unsigned tick)
{
    if (!daw_track_exists(t) || tick >= DAW_TICKS) return DAW_NOTE_EMPTY;
    return daw_cell(t, tick);
}

unsigned daw_voice_info(unsigned t, unsigned *pitch, unsigned *ticks_left)
{
    const DawVoice *v;
    unsigned state;
    if (t >= DAW_TRACKS) {
        if (pitch) *pitch = 0u;
        if (ticks_left) *ticks_left = 0u;
        return DAW_VOICE_IDLE;
    }
    v = &g_voices[t];
    if (!v->active) state = DAW_VOICE_IDLE;
    else if (v->ticks_left) state = DAW_VOICE_ON;
    else state = DAW_VOICE_RELEASE;
    if (pitch) *pitch = v->active ? v->pitch : 0u;
    if (ticks_left) *ticks_left = v->active ? v->ticks_left : 0u;
    return state;
}

const char *daw_tone_name(unsigned tone)
{
    return (tone < DAW_TONES) ? daw_tones[tone].name : "";
}

int daw_find_tone(const char *name, unsigned len)
{
    unsigned i, j;
    if (!name) return -1;
    for (i = 0u; i < DAW_TONES; i++) {
        for (j = 0u; j < len; j++)
            if (daw_tones[i].name[j] != name[j]) break;
        if (j == len && daw_tones[i].name[j] == '\0') return (int)i;
    }
    return -1;
}

int daw_undo_available(void) { return g_undo_valid && g_undo_count != 0u; }

void daw_clear_undo(void)
{
    if (g_job.type == DAW_JOB_NONE) {
        g_undo_valid = 0u;
        g_undo_count = 0u;
    }
}

/* ---- Overview mutations -------------------------------------------------- */

daw_status daw_add_track(unsigned tone, unsigned *id_out)
{
    unsigned i;
    uint8_t buf;
    if (g_job.type != DAW_JOB_NONE) return DAW_ERR_BUSY;
    if (tone >= DAW_TONES) return DAW_ERR_TONE;
    for (i = 0u; i < DAW_TRACKS; i++) if (!g_tracks[i].used) break;
    if (i == DAW_TRACKS) return DAW_ERR_FULL;
    buf = g_tracks[i].buf;
    daw_clear_cells(buf);
    g_tracks[i].used = 1u;
    g_tracks[i].tone = (uint8_t)tone;
    g_tracks[i].n_notes = 0u;
    g_tracks_used++;
    if (id_out) *id_out = i;
    return DAW_OK;
}

daw_status daw_delete_track(unsigned t)
{
    if (g_job.type != DAW_JOB_NONE) return DAW_ERR_BUSY;
    if (!daw_track_exists(t)) return DAW_ERR_TRACK;
    g_voices[t].active = 0u;
    g_voices[t].ticks_left = 0u;
    g_tracks[t].used = 0u;
    g_tracks[t].n_notes = 0u;
    g_tracks_used--;
    if (g_undo_valid && g_undo_track == t) {
        g_undo_valid = 0u;
        g_undo_count = 0u;
    }
    return DAW_OK;
}

daw_status daw_set_track_tone(unsigned t, unsigned tone)
{
    if (g_job.type != DAW_JOB_NONE) return DAW_ERR_BUSY;
    if (!daw_track_exists(t)) return DAW_ERR_TRACK;
    if (tone >= DAW_TONES) return DAW_ERR_TONE;
    g_tracks[t].tone = (uint8_t)tone;
    return DAW_OK;
}

daw_status daw_set_bpm(unsigned bpm)
{
    if (g_job.type != DAW_JOB_NONE) return DAW_ERR_BUSY;
    if (bpm < DAW_BPM_MIN || bpm > DAW_BPM_MAX) return DAW_ERR_RANGE;
    g_bpm = (uint16_t)bpm;
    g_tick_inc = daw_bpm_increment(bpm);
    return DAW_OK;
}

/* ---- Staged note edits --------------------------------------------------- */

static daw_status daw_job_start_copy(uint8_t type, uint8_t t)
{
    if (g_job.type != DAW_JOB_NONE) return DAW_ERR_BUSY;
    g_job.type = type;
    g_job.phase = DAW_PHASE_COPY;
    g_job.track = t;
    g_job.copied = 0u;
    g_job.pos = 0u;
    g_job.pat_idx = 0u;
    g_job.new_count = g_tracks[t].n_notes;
    return DAW_OK;
}

daw_status daw_note_set(unsigned t, unsigned start, unsigned len, unsigned pitch)
{
    daw_status st;
    if (g_job.type != DAW_JOB_NONE) return DAW_ERR_BUSY;
    if (!daw_track_exists(t)) return DAW_ERR_TRACK;
    if (start >= DAW_TICKS) return DAW_ERR_RANGE;
    if (pitch < DAW_PITCH_MIN || pitch > DAW_PITCH_MAX) return DAW_ERR_RANGE;
    if (len == 0u || len > DAW_TICKS || start + len > DAW_TICKS) return DAW_ERR_FIT;
    st = daw_job_start_copy(DAW_JOB_SET, (uint8_t)t);
    if (st != DAW_OK) return st;
    g_job.start = (uint8_t)start;
    g_job.len = (uint8_t)len;
    g_job.interval = 1u;
    g_job.total = 1u;
    g_job.pitches[0] = (uint8_t)pitch;
    g_job.pitch_count = 1u;
    g_job.min_tick = (uint8_t)start;
    g_undo_count = 0u;
    g_undo_valid = 0u;
    return DAW_OK;
}

daw_status daw_note_many(unsigned t, unsigned start, unsigned len, unsigned interval,
                         unsigned count, const uint8_t *pitches, unsigned pitch_count,
                         unsigned *made_out)
{
    daw_status st;
    unsigned i, actual = 0u;

    if (g_job.type != DAW_JOB_NONE) return DAW_ERR_BUSY;
    if (!daw_track_exists(t)) return DAW_ERR_TRACK;
    if (!pitches || pitch_count == 0u || pitch_count > DAW_PATTERN_MAX) return DAW_ERR_USAGE;
    if (start >= DAW_TICKS) return DAW_ERR_RANGE;
    if (interval == 0u || interval > DAW_TICKS) return DAW_ERR_RANGE;
    if (count > DAW_TICKS) return DAW_ERR_RANGE;
    if (len == 0u || len > DAW_TICKS || start + len > DAW_TICKS) return DAW_ERR_FIT;
    if (count != 0u) {
        uint32_t last = (uint32_t)start + (uint32_t)(count - 1u) * interval;
        if (last >= DAW_TICKS || last + len > DAW_TICKS) return DAW_ERR_FIT;
        actual = count;
    } else {
        while (start + actual * interval + len <= DAW_TICKS) actual++;
        if (actual == 0u) return DAW_ERR_FIT;
    }
    for (i = 0u; i < pitch_count; i++)
        if (pitches[i] < DAW_PITCH_MIN || pitches[i] > DAW_PITCH_MAX) return DAW_ERR_RANGE;

    st = daw_job_start_copy(DAW_JOB_MANY, (uint8_t)t);
    if (st != DAW_OK) return st;
    g_job.start = (uint8_t)start;
    g_job.len = (uint8_t)len;
    g_job.interval = (uint8_t)interval;
    g_job.pitch_count = (uint8_t)pitch_count;
    for (i = 0u; i < pitch_count; i++) g_job.pitches[i] = pitches[i];
    g_job.total = (uint16_t)actual;
    g_job.min_tick = (uint8_t)start;
    g_undo_count = 0u;
    g_undo_valid = 0u;
    if (made_out) *made_out = actual;
    return DAW_OK;
}

daw_status daw_request_undo(void)
{
    daw_status st;
    unsigned i, min_tick = DAW_TICKS;
    if (g_job.type != DAW_JOB_NONE) return DAW_ERR_BUSY;
    if (!g_undo_valid || g_undo_count == 0u) return DAW_ERR_NO_UNDO;
    if (!daw_track_exists(g_undo_track)) {
        g_undo_valid = 0u;
        g_undo_count = 0u;
        return DAW_ERR_NO_UNDO;
    }
    for (i = 0u; i < g_undo_count; i++)
        if (g_undo_idx[i] < min_tick) min_tick = g_undo_idx[i];
    st = daw_job_start_copy(DAW_JOB_UNDO, g_undo_track);
    if (st != DAW_OK) return st;
    g_job.total = g_undo_count;
    g_job.min_tick = (uint8_t)min_tick;
    return DAW_OK;
}

/* Stop an old voice when an edit touched the slot it started from; if the new
 * contents of the current tick exist, trigger them immediately. */
static void daw_reconcile_current(uint8_t t, uint16_t touched)
{
    DawVoice *v = &g_voices[t];
    unsigned i;
    uint16_t now;

    if (v->active) {
        for (i = 0u; i < touched; i++) {
            if (g_undo_idx[i] == v->start_tick) {
                v->active = 0u;
                break;
            }
        }
    }
    now = daw_cell(t, g_tick);
    if (DAW_NOTE_USED(now) && (!v->active || v->start_tick != g_tick)) {
        daw_voice_start(t, g_tracks[t].tone,
                        (uint8_t)DAW_NOTE_PITCH(now), (uint8_t)DAW_NOTE_LEN(now));
    }
}

static void daw_job_finish(void)
{
    uint8_t t = g_job.track;
    DawTrack *tr = &g_tracks[t];
    uint8_t old_buf = tr->buf;
    uint16_t touched = g_job.type == DAW_JOB_UNDO ? g_undo_count : (uint16_t)g_undo_count;

    tr->buf = g_scratch;
    g_scratch = old_buf;
    tr->n_notes = g_job.new_count;
    if (g_job.type == DAW_JOB_UNDO) {
        g_undo_valid = 0u;
    } else {
        g_undo_valid = 1u;
        g_undo_track = t;
    }
    g_commit_min_tick = g_job.min_tick;
    g_commit_event = 1u;
    daw_reconcile_current(t, touched);
    g_job.type = DAW_JOB_NONE;
    if (g_job.type == DAW_JOB_NONE && !g_undo_valid) g_undo_count = 0u;
}

void daw_service(void)
{
    uint16_t *src, *dst;
    unsigned i;

    if (g_job.type == DAW_JOB_NONE) return;
    if (g_job.phase == DAW_PHASE_COPY) {
        src = g_pool[g_tracks[g_job.track].buf];
        dst = g_pool[g_scratch];
        i = g_job.copied;
        if (i < DAW_TICKS) {
            unsigned end = i + DAW_COPY_CELLS;
            if (end > DAW_TICKS) end = DAW_TICKS;
            for (; i < end; i++) dst[i] = src[i];
            g_job.copied = (uint8_t)i;
        }
        if (g_job.copied >= DAW_TICKS) {
            g_job.phase = DAW_PHASE_APPLY;
            g_job.pos = 0u;
        }
        return;
    }

    src = g_pool[g_tracks[g_job.track].buf];
    dst = g_pool[g_scratch];
    if (g_job.type == DAW_JOB_UNDO) {
        unsigned end = g_job.pos + DAW_JOB_QUANTUM;
        if (end > g_job.total) end = g_job.total;
        for (i = g_job.pos; i < end; i++) {
            uint16_t old = g_undo_old[i];
            uint8_t idx = g_undo_idx[i];
            uint16_t cur = dst[idx];
            if (cur == DAW_NOTE_EMPTY && old != DAW_NOTE_EMPTY) g_job.new_count++;
            else if (cur != DAW_NOTE_EMPTY && old == DAW_NOTE_EMPTY) g_job.new_count--;
            dst[idx] = old;
        }
        g_job.pos = (uint16_t)end;
    } else {
        unsigned end = g_job.pos + DAW_JOB_QUANTUM;
        if (end > g_job.total) end = g_job.total;
        for (i = g_job.pos; i < end; i++) {
            unsigned idx = (unsigned)g_job.start + (unsigned)i * g_job.interval;
            uint16_t old = src[idx];
            uint16_t val = DAW_NOTE_PACK(g_job.pitches[g_job.pat_idx], g_job.len);
            g_undo_idx[g_undo_count] = (uint8_t)idx;
            g_undo_old[g_undo_count] = old;
            g_undo_count++;
            if (old == DAW_NOTE_EMPTY) g_job.new_count++;
            dst[idx] = val;
            g_job.pat_idx++;
            if (g_job.pat_idx >= g_job.pitch_count) g_job.pat_idx = 0u;
        }
        g_job.pos = (uint16_t)end;
    }
    if (g_job.pos >= g_job.total) daw_job_finish();
}
