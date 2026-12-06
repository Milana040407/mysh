#ifndef BUILTINS_H
#define BUILTINS_H

int is_builtin(char **argv);
int execute_builtin(char **argv);
int shell_exit_requested(void);
int shell_exit_status(void);

#endif