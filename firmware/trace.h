#ifndef LAB12_TRACE_H
#define LAB12_TRACE_H
void trace_command(const char *arg);
void trace_latest(void);
int trace_active(void);
int trace_key(unsigned event);
void trace_poll(void);
#endif
