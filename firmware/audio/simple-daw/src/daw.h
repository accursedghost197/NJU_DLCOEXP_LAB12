/* simple-daw public engine/control interface.
 *
 * Pure C, no platform dependency.  The caller pulls one 8-bit unsigned PWM
 * sample with daw_next_sample() and gives the engine a small unit of service
 * after each pulled sample while human edit work is pending.  No function in
 * the per-sample path allocates, uses floating point, or calls a divider.
 */
#ifndef SIMPLE_DAW_H
#define SIMPLE_DAW_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define DAW_TRACKS          12u
#define DAW_TICKS          128u
#define DAW_BARS             8u
#define DAW_TICKS_PER_BAR   16u
#define DAW_TICKS_PER_BEAT   4u
#define DAW_TONES           18u
#define DAW_PATTERN_MAX      8u
#define DAW_BPM_DEFAULT    120u
#define DAW_BPM_MIN         40u
#define DAW_BPM_MAX        300u
#define DAW_PITCH_MIN       24u   /* C1  */
#define DAW_PITCH_MAX      107u   /* B7  */
#define DAW_VIEW_ROWS       21u   /* semitone rows on a piano-roll page */
#define DAW_OUT_MID        128u
#define DAW_VOICE_GAIN_VEL 127u

/* Packed 2-byte note cell.  Empty = 0.  Occupied has bit15 set; bits 0..6
 * hold MIDI pitch and bits 7..13 hold length-1. */
#define DAW_NOTE_EMPTY       0u
#define DAW_NOTE_PACK(p, l)  ((uint16_t)(0x8000u | ((p) & 0x7Fu) | (((l) - 1u) << 7)))
#define DAW_NOTE_USED(v)     (((v) & 0x8000u) != 0u)
#define DAW_NOTE_PITCH(v)    ((v) & 0x7Fu)
#define DAW_NOTE_LEN(v)      ((((v) >> 7) & 0x7Fu) + 1u)

typedef enum {
    DAW_OK = 0,
    DAW_ERR_USAGE,
    DAW_ERR_RANGE,
    DAW_ERR_TRACK,
    DAW_ERR_TONE,
    DAW_ERR_FULL,
    DAW_ERR_FIT,
    DAW_ERR_NO_UNDO,
    DAW_ERR_BUSY
} daw_status;

enum {
    DAW_VOICE_IDLE = 0,
    DAW_VOICE_ON,
    DAW_VOICE_RELEASE
};

/* ---- Engine lifecycle and real-time pull ------------------------------- */

/* Full power-on / new-project reset: zero tracks, BPM=120, playhead=0.
 * Also discards any pending edit and the visit-local undo record. */
void daw_reset(void);

/* Pull the next 22,050 Hz, unsigned 8-bit sample.  Advances musical time and
 * triggers/ages voices at tick boundaries.  No division in this call path. */
uint8_t daw_next_sample(void);

/* One bounded edit-work quantum, called in a non-audio gap after a sample.
 * Safe to call every frame; returns immediately when no transaction is active. */
void daw_service(void);

int      daw_job_busy(void);
int      daw_take_tick_event(void);   /* one or more tick boundaries since last call */
int      daw_take_commit_event(void); /* staged edit became visible since last call */
unsigned daw_commit_min_tick(void);   /* first affected start tick of last commit */

/* ---- Read-only project/UI state ---------------------------------------- */

unsigned    daw_bpm(void);
unsigned    daw_tick(void);
unsigned    daw_track_count(void);
int         daw_track_exists(unsigned t);
unsigned    daw_track_tone(unsigned t);
unsigned    daw_track_note_count(unsigned t);
uint16_t    daw_note_at(unsigned t, unsigned tick);
unsigned    daw_voice_info(unsigned t, unsigned *pitch, unsigned *ticks_left);
const char *daw_tone_name(unsigned tone);
int         daw_find_tone(const char *name, unsigned len);
int         daw_undo_available(void);

/* ---- Overview-layer mutations ------------------------------------------ */

daw_status daw_add_track(unsigned tone, unsigned *id_out);
daw_status daw_delete_track(unsigned t);
daw_status daw_set_track_tone(unsigned t, unsigned tone);
daw_status daw_set_bpm(unsigned bpm);

/* ---- Track-layer note edits (track id is the current page) ------------- */

daw_status daw_note_set(unsigned t, unsigned start, unsigned len, unsigned pitch);

/* count == 0 means "fill to the end of the loop"; otherwise it is an exact
 * requested note count.  pitches[0..pitch_count-1] is cycled.  On DAW_OK
 * *made_out receives the number of notes written. */
daw_status daw_note_many(unsigned t, unsigned start, unsigned len, unsigned interval,
                         unsigned count, const uint8_t *pitches, unsigned pitch_count,
                         unsigned *made_out);

/* One-level undo, only for note edits made during the current track visit. */
daw_status daw_request_undo(void);
void       daw_clear_undo(void);

#ifdef __cplusplus
}
#endif

#endif /* SIMPLE_DAW_H */
