#ifndef LAB12_FS_H
#define LAB12_FS_H
int fs_command(const char *cmd,const char *path);
int fs_key(unsigned event);
void fs_poll(void);
void fs_program_complete(const char *arg);
void fs_complete(const char *arg,int dirs);
const char *fs_open_error(void);
int fs_busy(void);
const char *fs_cwd(void);
unsigned fs_request_path(const char *arg,unsigned start);
#endif
