#ifndef LAB12_TERMINAL_H
#define LAB12_TERMINAL_H
#include <stdint.h>

enum text_style { NORMAL, PROMPT, RESULT, ERROR_TEXT, TITLE };
void terminal_init(void);
void term_put(char ch, enum text_style style);
void term_print(const char *text, enum text_style style);
void term_unsigned(uint32_t value);
void term_backspace(void);
void term_newline(void);
char term_read(void);
#endif
