#ifndef LAB12_EDITOR_H
#define LAB12_EDITOR_H
#include "mmio.h"

#define LINE_SIZE 128
#define CLIP_SIZE 512
struct line {
    char text[LINE_SIZE];
    unsigned len, pos, anchor;
};
extern struct line edit;
extern char clipboard[CLIP_SIZE];
enum action { UNCHANGED, REDRAW, SUBMIT, INTERRUPT, TOO_LONG };
enum action editor_key(unsigned event);
void editor_commit(void);
const char *editor_history(unsigned age);
// Shared by the shell line and the multi-line file editor.
enum action edit_range(char *text, unsigned *len, unsigned lo, unsigned hi,
                       const char *insert, unsigned capacity, unsigned *cursor);
int copy_range(const char *text, unsigned lo, unsigned hi);
#endif
