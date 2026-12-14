#ifndef LAB12_BOOT_H
#define LAB12_BOOT_H
void boot_init(void);
void boot_poll(void);
int boot_key(unsigned event);
int boot_command(const char *cmd,const char *arg);
#endif
