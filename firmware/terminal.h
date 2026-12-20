#ifndef LAB12_TERMINAL_H
#define LAB12_TERMINAL_H
#include <stdint.h>

enum text_style { NORMAL, PROMPT, RESULT, ERROR_TEXT, TITLE };
void terminal_init(void);
void term_clear(void);
void term_put(char ch, enum text_style style);
void term_print(const char *text, enum text_style style);
void term_unsigned(uint32_t value);

void term_newline(void);
int key_poll(unsigned *event);
int term_navigate(unsigned event);
int term_paused(void);
void term_prompt(void);
void term_render(unsigned start);
void term_finish(int keep);
void term_answer(const unsigned char *text, unsigned length, int streaming);
void term_notice(const char *s);
void term_overlay(int open);
#endif
