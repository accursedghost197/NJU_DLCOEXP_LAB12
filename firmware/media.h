#ifndef LAB12_MEDIA_H
#define LAB12_MEDIA_H
const char *media_error(void);
int media_active(void);
int media_command(const char *cmd, const char *arg);
int media_key(unsigned event);
void media_poll(void);
unsigned media_elapsed(void);
void media_stats(void);
#endif
