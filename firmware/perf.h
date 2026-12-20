#ifndef LAB12_PERF_H
#define LAB12_PERF_H
#include <stdint.h>
enum { CYCLES, RETIRED, STALL, BRANCH, TAKEN, FLUSH, FORWARD, LOAD, COUNTERS };
struct sample { uint32_t v[COUNTERS]; };
#define SNAP_A ((volatile uint32_t *)0x00400100u)
#define SNAP_B ((volatile uint32_t *)0x00400120u)

static inline unsigned ratio(unsigned n,unsigned d,unsigned scale) {
    return d ? (unsigned)((uint64_t)n*scale/d) : 0;
}
void bench(const char *arg);
void perf_open(void);
int perf_active(void);
int perf_key(unsigned key);
void perf_poll(void);
#endif
