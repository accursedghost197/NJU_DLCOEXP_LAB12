#ifndef LAB12_NET_H
#define LAB12_NET_H
void net_command(const char *arg);
int net_cancel(void);
void net_poll(void);
int net_ready(void);
void net_print(void);
#endif
