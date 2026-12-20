/* Bare-metal RV32IM cycle-model harness.  It writes one DAW sample per loop
 * to the real PWM MMIO address; tools/rvsim counts cycles between those writes.
 *
 * Build with DAW_BENCH_DENSE=1 for all 12 tracks retriggering every 16th-note
 * grid point (worst supported event load), or 0 for sustained 8-bar notes. */
#include <stdint.h>
#include "daw.h"

#ifndef DAW_BENCH_TONE
#define DAW_BENCH_TONE 16u
#endif
#ifndef DAW_BENCH_DENSE
#define DAW_BENCH_DENSE 1
#endif

#define AUDIO_SAMPLE (*(volatile uint32_t *)0x00500000u)
#define AUDIO_READY  (*(volatile uint32_t *)0x00500004u)

static void settle(void)
{
    while (daw_job_busy()) daw_service();
}

int main(void)
{
    unsigned i;
    uint8_t pitch;

    daw_reset();
    for (i = 0u; i < DAW_TRACKS; i++) {
        unsigned id = 0u;
        (void)daw_add_track(DAW_BENCH_TONE, &id);
        pitch = (uint8_t)(48u + i * 2u);
        if (DAW_BENCH_DENSE) {
            unsigned made = 0u;
            (void)daw_note_many(i, 0u, 1u, 1u, 0u, &pitch, 1u, &made);
        } else {
            (void)daw_note_set(i, 0u, 128u, pitch);
        }
        settle();
    }

    for (;;) {
        uint8_t sample;
        while (!(AUDIO_READY & 1u)) { }
        sample = daw_next_sample();
        AUDIO_SAMPLE = sample;
        AUDIO_READY = 0u;
    }
}
