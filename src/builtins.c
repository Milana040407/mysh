#include "builtins.h"
#include "executor.h"
#include "jobs.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <errno.h>

static int exit_requested = 0;
static int exit_status = 0;

int shell_exit_requested(void)
{
    return exit_requested;
}

int shell_exit_status(void)
{
    return exit_status;
}

static int builtin_cd(char **argv)
{
    const char *path = argv[1];

    // Если аргумент не указан, используем HOME
    if (path == NULL) {
        path = getenv("HOME"); // Получает значение переменной окружения HOME
    }

    if (path == NULL) {
        fprintf(stderr, "cd: HOME not set\n");
        return 1;
    }

    // Проверяем, не передано ли слишком много аргументов
    if (argv[2] != NULL) {
        fprintf(stderr, "cd: too many arguments\n");
        return 1;
    }

    // Меняем рабочую директорию
    if (chdir(path) == -1) { // меняет текущую рабочую директорию процесса
        perror("cd");
        return 1;
    }

    return 0;
}

static int builtin_pwd(void)
{
    char *cwd = getcwd(NULL, 0); // получает текущую директорию и выделяет под неё необходимую память

    if (cwd == NULL) {
        perror("pwd");
        return 1;
    }

    printf("%s\n", cwd);

    free(cwd);

    return 0;
}

static int builtin_echo(char **argv)
{
    int i = 1;
    int newline = 1;

    // Проверяем наличие опции -n
    if (argv[i] != NULL && strcmp(argv[i], "-n") == 0) {
        newline = 0;
        i++;
    }

    // Выводим аргументы через пробел
    while (argv[i] != NULL) {
        printf("%s", argv[i]);

        if (argv[i + 1] != NULL) {
            printf(" ");
        }

        i++;
    }

    if (newline) {
        printf("\n");
    }

    return 0;
}

static int builtin_help(void)
{
    printf("Built-in commands:\n");
    printf("  cd [directory]  - change current directory\n");
    printf("  pwd             - print current directory\n");
    printf("  echo [-n]       - print arguments\n");
    printf("  help            - show this help\n");
    printf("  exit [code]     - exit the shell\n");
    printf("  jobs            - list background jobs\n");
    printf("  fg [%%n]         - bring a job to the foreground\n");
    printf("  bg [%%n]         - continue a job in the background\n");
    printf("  kill [-signal] target - send a signal\n");
    printf("  wait [pid|%%n]   - wait for a process or job\n");

    return 0;
}

static int builtin_exit(char **argv)
{
    if (argv[1] != NULL && argv[2] != NULL) {
        fprintf(stderr, "exit: too many arguments\n");
        return 1;
    }

    if (argv[1] != NULL) {
        char *end;
        errno = 0;

        long value = strtol(argv[1], &end, 10); // преобразует строковый аргумент в число

        if (errno != 0 || *end != '\0') {
            fprintf(stderr, "exit: numeric argument required\n");
            return 2;
        }

        exit_status = (unsigned char)value;
    }

    exit_requested = 1;

    return exit_status;
}

int is_builtin(char **argv)
{
    if (argv == NULL || argv[0] == NULL) {
        return 0;
    }

    if (strcmp(argv[0], "cd") == 0 ||
        strcmp(argv[0], "pwd") == 0 ||
        strcmp(argv[0], "echo") == 0 || 
        strcmp(argv[0], "help") == 0 ||
        strcmp(argv[0], "exit") == 0 ||
        strcmp(argv[0], "wait") == 0 ||
        strcmp(argv[0], "jobs") == 0 ||
        strcmp(argv[0], "fg") == 0 ||
        strcmp(argv[0], "bg") == 0 ||
        strcmp(argv[0], "kill") == 0) {
        return 1;
    }

    return 0;
}

int execute_builtin(char **argv)
{
    if (strcmp(argv[0], "cd") == 0) {
        return builtin_cd(argv);
    }

    if (strcmp(argv[0], "pwd") == 0) {
        return builtin_pwd();
    }

    if (strcmp(argv[0], "echo") == 0) {
        return builtin_echo(argv);
    }

    if (strcmp(argv[0], "help") == 0) 
        return builtin_help();

    if (strcmp(argv[0], "exit") == 0) {
        return builtin_exit(argv);
    }

    if (strcmp(argv[0], "jobs") == 0) {
        if (argv[1]) { fprintf(stderr, "jobs: too many arguments\n"); return 2; }
        return jobs_print();
    }

    if (strcmp(argv[0], "fg") == 0) {
        if (argv[2]) { fprintf(stderr, "fg: too many arguments\n"); return 2; }
        return jobs_foreground(argv[1]);
    }

    if (strcmp(argv[0], "bg") == 0) {
        if (argv[2]) { fprintf(stderr, "bg: too many arguments\n"); return 2; }
        return jobs_background(argv[1]);
    }

    if (strcmp(argv[0], "kill") == 0) {
        const char *sig = NULL;
        const char *target = argv[1];
        if (target && target[0] == '-') { sig = target; target = argv[2]; }
        if (!target || (sig && argv[3]) || (!sig && argv[2])) {
            fprintf(stderr, "usage: kill [-signal] pid|%%job\n");
            return 2;
        }
        return jobs_kill(sig, target);
    }

    if (strcmp(argv[0], "wait") == 0) {
        if (argv[2]) { fprintf(stderr, "wait: too many arguments\n"); return 2; }
        return jobs_wait(argv[1]);
    }

    return 1;
}