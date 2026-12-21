#ifndef LAB12_DESKTOP_H
#define LAB12_DESKTOP_H
void desktop_open(int files, const char *arg);
int desktop_active(void);
int desktop_key(unsigned event);
void desktop_poll(void);
#endif
