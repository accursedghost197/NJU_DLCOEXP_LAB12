#ifndef LAB12_ASK_H
#define LAB12_ASK_H
int ask_command(const char *cmd,const char *arg);
int ask_busy(void);
int ask_key(unsigned event);
void ask_poll(void);
void ask_cancel(void);
#endif
