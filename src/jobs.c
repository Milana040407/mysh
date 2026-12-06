#define _POSIX_C_SOURCE 200809L
#include "jobs.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <signal.h>
#include <unistd.h>
#include <sys/wait.h>


typedef enum { JOB_RUNNING, JOB_STOPPED, JOB_DONE } JobState;
typedef struct Job { int id; pid_t pid, pgid; JobState state; struct Job *next; } Job;
static Job *job_list;
static int next_job_id = 1;
static pid_t shell_pgid;
static int shell_terminal = STDIN_FILENO;
static int interactive;

static Job *find_job(const char *target)
{
    if (!target || target[0] != '%') {
        Job *last = NULL;
        for (Job *j = job_list; j; j = j->next) if (j->state != JOB_DONE) last = j;
        return last;
    }
    char *end; errno = 0; long id = strtol(target + 1, &end, 10);
    if (errno || *end || id <= 0) return NULL;
    for (Job *j = job_list; j; j = j->next) if (j->id == id) return j;
    return NULL;
}
static void remove_job(Job *job)
{
    Job **p = &job_list;
    while (*p && *p != job) p = &(*p)->next;
    if (*p) { *p = job->next; free(job); }
}
static int wait_one(Job *job, int options)
{
    int status; pid_t r;
    do { r = waitpid(job->pid, &status, options); } while (r == -1 && errno == EINTR);
    if (r == -1) { if (errno == ECHILD) { job->state = JOB_DONE; return 0; } perror("waitpid"); return 1; }
    if (!r) return 0;
    if (WIFSTOPPED(status)) job->state = JOB_STOPPED;
    else if (WIFCONTINUED(status)) job->state = JOB_RUNNING;
    else if (WIFEXITED(status) || WIFSIGNALED(status)) job->state = JOB_DONE;
    return 0;
}
static int parse_signal(const char *arg)
{
    if (!arg) return SIGTERM;
    const char *s = arg[0] == '-' ? arg + 1 : arg;
    if (!strncmp(s, "SIG", 3)) s += 3;
    if (!strcmp(s,"TERM")) return SIGTERM;
    if (!strcmp(s,"KILL")) return SIGKILL;
    if (!strcmp(s,"INT")) return SIGINT;
    if (!strcmp(s,"STOP")) return SIGSTOP;
    if (!strcmp(s,"CONT")) return SIGCONT;
    if (!strcmp(s,"HUP")) return SIGHUP;
    char *end; long n = strtol(s, &end, 10);
    if (*s && !*end && n > 0 && n <= 64) return (int)n;
    return -1;
}
void jobs_init(void)
{
    interactive = isatty(shell_terminal);
    if (!interactive) return;

    /* Оболочка остаётся в текущей foreground-группе; задания получают свои группы. */
    shell_pgid = getpgrp();
    signal(SIGINT, SIG_IGN);
    signal(SIGQUIT, SIG_IGN);
    signal(SIGTSTP, SIG_IGN);
    signal(SIGTTIN, SIG_IGN);
    signal(SIGTTOU, SIG_IGN);
}
int jobs_add(pid_t pid, pid_t pgid)
{
    Job *j = malloc(sizeof(*j)); if (!j) { perror("malloc"); return -1; }
    j->id=next_job_id++; j->pid=pid; j->pgid=pgid; j->state=JOB_RUNNING; j->next=job_list; job_list=j;
    printf("[%d] %ld\n", j->id, (long)pid); fflush(stdout); return 0;
}
void jobs_reap(void)
{ for (Job *j=job_list; j; j=j->next) if(j->state!=JOB_DONE) (void)wait_one(j,WNOHANG|WUNTRACED|WCONTINUED); }
int jobs_print(void)
{
    jobs_reap(); Job *j=job_list;
    while(j) { Job *next=j->next; const char *s=j->state==JOB_RUNNING?"Running":j->state==JOB_STOPPED?"Stopped":"Done";
        printf("[%d] %-7s %ld\n",j->id,s,(long)j->pid); if(j->state==JOB_DONE) remove_job(j); j=next; }
    return 0;
}
static Job *job_from_target(const char *target, int *is_pid)
{
    *is_pid=0;
    if(target && target[0]!='%') { char *end; errno=0; long p=strtol(target,&end,10); if(errno||*end||p<=0)return NULL;
        *is_pid=1; for(Job*j=job_list;j;j=j->next)if(j->pid==(pid_t)p)return j; return NULL; }
    return find_job(target);
}
int jobs_wait(const char *target)
{
    if (!target) return jobs_wait_all();
    int is_pid;
    Job *j = job_from_target(target, &is_pid);
    if(!j){fprintf(stderr,"wait: no such job or pid: %s\n",target);return 1;}
    int r=wait_one(j,WUNTRACED); if(j->state==JOB_DONE)remove_job(j); return r;
}
int jobs_wait_all(void)
{
    int result=0; Job*j=job_list;
    while(j){Job*next=j->next;if(j->state!=JOB_DONE)result|=wait_one(j,WUNTRACED);if(j->state==JOB_DONE)remove_job(j);j=next;} return result;
}
int jobs_foreground(const char *target)
{
    Job*j=find_job(target); if(!j){fprintf(stderr,"fg: no such job\n");return 1;}
    if(interactive && tcsetpgrp(shell_terminal,j->pgid)==-1)perror("tcsetpgrp");
    if(j->state==JOB_STOPPED && kill(-j->pgid,SIGCONT)==-1)perror("fg: SIGCONT");
    j->state=JOB_RUNNING; int r=wait_one(j,WUNTRACED);
    if(interactive && tcsetpgrp(shell_terminal,shell_pgid)==-1)perror("tcsetpgrp");
    if (j->state == JOB_DONE) remove_job(j);
    return r;
}
int jobs_background(const char *target)
{
    Job*j=find_job(target);if(!j){fprintf(stderr,"bg: no such job\n");return 1;}
    if(kill(-j->pgid,SIGCONT)==-1){perror("bg: SIGCONT");return 1;}j->state=JOB_RUNNING;
    printf("[%d] %ld continued\n",j->id,(long)j->pid);return 0;
}
int jobs_kill(const char *signal_arg,const char *target)
{
    int sig=parse_signal(signal_arg);if(sig==-1){fprintf(stderr,"kill: invalid signal: %s\n",signal_arg);return 2;}
    int is_pid;Job*j=job_from_target(target,&is_pid);
    if(is_pid){char*end;long p=strtol(target,&end,10);if(kill((pid_t)p,sig)==-1){perror("kill");return 1;}return 0;}
    if(!j){fprintf(stderr,"kill: no such job: %s\n",target);return 1;}
    if(kill(-j->pgid,sig)==-1){perror("kill");return 1;}return 0;
}
