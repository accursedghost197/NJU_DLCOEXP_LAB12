/* Read-only copy of audio-decoder's 18 TMB1 tone records and names.
 * Field layout is byte-for-byte the 24-byte Timb record used by the decoder. */
#ifndef SIMPLE_DAW_TIMBRES_H
#define SIMPLE_DAW_TIMBRES_H

#include <stdint.h>
#include "daw.h"

typedef struct {
    uint8_t vol;
    uint8_t osc_idx;
    int8_t  penv_oct;
    int8_t  rsv2;
    uint8_t shift;
    uint8_t venv_en, a, h, d, s, r;
    uint8_t penv_en;
    int8_t  depth;
    uint8_t pa, ph, pd, ps, pr;
    uint8_t vlfo_en;
    int8_t  vamt;
    uint8_t vper;
    uint8_t plfo_en;
    int8_t  pamt;
    uint8_t pper;
} DawTimb;

typedef struct {
    DawTimb timb;
    char name[16];
} DawToneDef;

typedef char daw_timb_must_be_24[(sizeof(DawTimb) == 24u) ? 1 : -1];

extern const DawToneDef daw_tones[DAW_TONES];

#endif /* SIMPLE_DAW_TIMBRES_H */
