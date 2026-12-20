#ifndef LAB12_SHELL_H
#define LAB12_SHELL_H
#include <stdint.h>
int shell_command(const char *cmd,const char *arg);
void shell_tab(void);
const char *calculate(const char *expr,int32_t *result);
#endif
