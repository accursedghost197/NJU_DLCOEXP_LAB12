/* Full audio_app + DAW cycle-model harness.
 *
 * A deterministic keyboard script creates twelve pulse-wide tracks, enters
 * each track page, fills all 128 sixteenth positions (len 1), and returns to
 * the overview.  Every written PWM sample is a real audio_app_run frame, so
 * rvsim's number includes DSP, tick events, key handling, command commits and
 * sparse VGA-cell updates.  The benchmark then keeps looping the dense
 * 12-voice pattern until rvsim's sample cap is reached. */
#include <stdint.h>
#include "audio_app.h"

#define AUDIO_SAMPLE (*(volatile uint32_t *)0x00500000u)
#define AUDIO_READY  (*(volatile uint32_t *)0x00500004u)

#define SCRIPT_MAX 768u
static uint8_t g_script[SCRIPT_MAX];
static unsigned g_script_len;
static unsigned g_script_pos;
static unsigned g_next_key_at = 600u;
static unsigned g_samples;

static volatile uint16_t g_vga[30u * 70u];
static volatile uint32_t g_cursor;
static unsigned long g_ui_calls;

static void append_ch(char c) { if (g_script_len < SCRIPT_MAX) g_script[g_script_len++] = (uint8_t)c; }
static void append_str(const char *s) { while (*s) append_ch(*s++); }
static void append_uint(unsigned v)
{
    char b[5]; unsigned n = 0u;
    do { b[n++] = (char)('0' + v % 10u); v /= 10u; } while (v);
    while (n) append_ch(b[--n]);
}
static void append_cmd(const char *s) { append_str(s); append_ch('\r'); }

static uint8_t bench_ready(void) { return 1u; }
static void bench_write(uint8_t sample)
{
    AUDIO_SAMPLE = sample;
    AUDIO_READY = 0u;
    g_samples++;
}

static int bench_poll(void)
{
    uint8_t c;
    if (g_script_pos >= g_script_len || g_samples < g_next_key_at) return -1;
    c = g_script[g_script_pos++];
    g_next_key_at = g_samples + (c == '\r' ? 650u : 20u);
    return (int)c;
}

static void bench_put(unsigned row, unsigned col, char ch, unsigned style)
{
    if (col >= 70u) return;
    if (row >= 30u) return;
    g_vga[row * 70u + col] = (uint16_t)(((unsigned char)ch) | (style << 8));
    g_ui_calls++;
}

static void bench_cursor(unsigned row, unsigned col, unsigned visible)
{
    g_cursor = (row << 16) | (col << 1) | (visible ? 1u : 0u);
}

static const AudioPlatform g_platform = {
    bench_ready, bench_write, bench_poll, bench_put, bench_cursor
};

int main(void)
{
    unsigned i;
    append_cmd("daw");
    for (i = 0u; i < 12u; i++) append_cmd("new pulse-wide");
    for (i = 0u; i < 12u; i++) {
        append_str("enter "); append_uint(i); append_ch('\r');
        append_cmd("many 0 1 1 C4");
        append_cmd("back");
    }
    g_next_key_at += 10000u; /* let the last full repaint and edit settle */
    audio_app_run(&g_platform);
    for (;;) { }
}
