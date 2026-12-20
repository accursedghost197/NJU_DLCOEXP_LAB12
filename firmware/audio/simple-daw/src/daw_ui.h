/* Command parser and 70x30 renderer for the two DAW pages.
 * Independent of VGA/keyboard: audio_app owns input/output text and passes it
 * in when formatting prompt/output rows. */
#ifndef SIMPLE_DAW_UI_H
#define SIMPLE_DAW_UI_H

#include <stdint.h>
#include "daw.h"

#ifdef __cplusplus
extern "C" {
#endif

#define DAW_UI_ROWS 30u
#define DAW_UI_COLS 70u

enum { DAW_UI_OVERVIEW = 0u, DAW_UI_TRACK = 1u };
enum { DAW_UI_STAY = 0, DAW_UI_EXIT_DAW = 1 };

/* Style IDs intentionally match the existing audio_app text styles. */
enum {
    DAW_UI_S_NORMAL  = 0u,
    DAW_UI_S_PROMPT  = 1u,
    DAW_UI_S_RESULT  = 2u,
    DAW_UI_S_ERROR   = 3u,
    DAW_UI_S_TITLE   = 4u
};

typedef struct {
    uint8_t view;                 /* OVERVIEW or TRACK */
    uint8_t focus;                /* 0..11, or 0xFF when there is no focus */
    uint8_t track;                /* current track when view == TRACK */
    uint8_t bar;                  /* displayed bar, 0..7 */
    uint8_t pitch_lo;             /* bottom row of 21-semitone piano roll */
    uint8_t bar_notes;            /* distinct effective notes visible in bar */
    uint8_t roll_pitch[16];       /* effective MIDI pitch per 16th, FF=empty */
    uint8_t roll_flags[16];       /* bit0=starts here, bit1=ends here */
    uint32_t sig[DAW_TRACKS];     /* cached overview voice signatures */
} DawUi;

void daw_ui_init(DawUi *ui);
int  daw_ui_command(DawUi *ui, const char *line, unsigned len,
                    char *out, unsigned out_cap, uint8_t *out_style);
int  daw_ui_escape(DawUi *ui, char *out, unsigned out_cap, uint8_t *out_style);
void daw_ui_on_commit(DawUi *ui);
uint32_t daw_ui_overview_sig(unsigned track);

/* Build one complete 70-column, NUL-terminated row.  Returns its style.
 * input/output are the caller-owned command line and last result. */
uint8_t daw_ui_format_row(const DawUi *ui, unsigned row,
                          const char *input, const char *output, uint8_t output_style,
                          char *out);

#ifdef __cplusplus
}
#endif

#endif /* SIMPLE_DAW_UI_H */
