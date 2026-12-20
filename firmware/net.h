#ifndef LAB12_NET_H
#define LAB12_NET_H
void net_command(const char *arg);
int net_cancel(void);
void net_poll(void);
int net_ready(void);
int net_busy(void);
int net_begin_test(unsigned count);
void net_print(void);
// Single in-flight control RPC. Buffer holds request, then the matching reply.
extern unsigned char net_data[1201];
extern unsigned net_length;
int net_file_request(unsigned type, unsigned len);
int net_file_result(void);
void net_file_abort(void);
unsigned net_session(void);
#endif
