#ifndef LAB12_DEVICES_H
#define LAB12_DEVICES_H
int devices_command(const char *cmd,const char *arg);
int devices_active(void);
void devices_poll(void);
int devices_key(unsigned key);
#endif
