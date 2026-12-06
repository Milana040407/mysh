#ifndef JOBS_H
#define JOBS_H
#include <sys/types.h>
void jobs_init(void);
int jobs_add(pid_t pid, pid_t pgid);
void jobs_reap(void);
int jobs_print(void);
int jobs_wait(const char *target);
int jobs_wait_all(void);
int jobs_foreground(const char *target);
int jobs_background(const char *target);
int jobs_kill(const char *signal_arg, const char *target);
#endif
