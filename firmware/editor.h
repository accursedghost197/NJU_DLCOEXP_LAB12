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
#endif
