#include "executor.h"
#include "builtins.h"
#include "redirections.h"
#include "jobs.h"

#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <sys/wait.h>
#include <errno.h>
#include <sys/types.h>
#include <signal.h>

// преобразует список в массив
static char **build_argv(Word *words)
{
    size_t count = 0;

    // Считаем количество слов
    for (Word *current = words; current != NULL; current = current->next) {
        count++;
    }

    // Выделяем память под массив указателей
    char **argv = calloc(count + 4, sizeof(char *));
    if (argv == NULL) {
        perror("malloc");
        return NULL;
    }

    // Заполняем массив
    size_t i = 0;

    for (Word *current = words; current != NULL; current = current->next) {
        argv[i] = current->value;
        i++;
    }

    // Последний элемент обязательно NULL
    argv[i] = NULL;

    return argv;
}

static int execute_builtin_with_redirections(char **argv, Redirection *redirections);

static int execute_simple(AstNode *node)
{
    char **argv = build_argv(node->data.simple.words);

    if (argv == NULL) {
        return 1;
    }

    if (is_builtin(argv)) {
        int result = execute_builtin_with_redirections(argv, node->data.simple.redirections);

        free(argv);
        return result;
    }

    pid_t pid = fork();

    if (pid == -1) {
        perror("fork");
        free(argv);
        return 1;
    }

    if (pid == 0) {
    // Дочерний процесс
        signal(SIGINT, SIG_DFL);
        signal(SIGQUIT, SIG_DFL);
        signal(SIGTSTP, SIG_DFL);
        signal(SIGTTIN, SIG_DFL);
        signal(SIGTTOU, SIG_DFL);

        if (apply_redirections(node->data.simple.redirections) == -1) {
            _exit(1);
        }

        execvp(argv[0], argv);

        int err = errno;
        perror(argv[0]);
        _exit(err == ENOENT ? 127 : 126);
    }

    // Родительский процесс

    int status;

    while (waitpid(pid, &status, 0) == -1) {
        if (errno == EINTR) {
            continue;
        }

        perror("waitpid");
        free(argv);
        return 1;
    }

    free(argv);

    if (WIFEXITED(status)) {
        return WEXITSTATUS(status);
    }

    if (WIFSIGNALED(status)) {
        return 128 + WTERMSIG(status);
    }

    return 1;
}

// перенаправления встроенных команд.
// обычная внешняя команда запускается в дочернем процессе, а встроенная команда у нас выполняется прямо в процессе самой оболочки.
// Идея: мы временно изменяем стандартные потоки оболочки, выполняем встроенную команду, а затем обязательно возвращаем всё в исходное состояние.
static int execute_builtin_with_redirections(char **argv, Redirection *redirections)
{
    // Сохраняем стандартный ввод и вывод 
    int saved_stdin = dup(STDIN_FILENO); // создаёт новый файловый дескриптор, который ссылается на тот же открытый файл, что и исходный
    int saved_stdout = dup(STDOUT_FILENO);

    if (saved_stdin == -1 || saved_stdout == -1) {
        perror("dup");

        if (saved_stdin != -1) {
            close(saved_stdin); // чтобы не оставлять лишний открытый дескриптор
        }

        if (saved_stdout != -1) {
            close(saved_stdout);
        }

        return 1;
    }

    // Применяем перенаправления
    int result;

    if (apply_redirections(redirections) == -1) {
        result = 1;
    } else {
        result = execute_builtin(argv);
    }

    fflush(stdout); // printf() не всегда сразу записывает данные в файл: вывод может временно храниться в буфере. Поэтому перед восстановлением stdout 
    // мы принудительно сбрасываем буфер, чтобы текст попал именно в файл.

    // Восстанавливаем стандартные потоки
    if (dup2(saved_stdin, STDIN_FILENO) == -1) {
        perror("dup2");
        result = 1;
    }

    if (dup2(saved_stdout, STDOUT_FILENO) == -1) {
        perror("dup2");
        result = 1;
    }

    close(saved_stdin);
    close(saved_stdout);

    return result;
}

static int wait_for_process(pid_t pid, int *status)
{
    while (waitpid(pid, status, 0) == -1) {
        if (errno == EINTR)
            continue;

        perror("waitpid");
        return -1;
    }

    return 0;
}

// считает количество команд
static size_t count_pipeline_commands(AstNode *node)
{
    if (node->type != AST_PIPE)
        return 1;

    return count_pipeline_commands(node->data.binary.left) + count_pipeline_commands(node->data.binary.right);
}

// собирает указатели на команды в массив
static void collect_pipeline_commands(AstNode *node, AstNode **commands, size_t *index)
{
    if (node->type == AST_PIPE) {
        collect_pipeline_commands(node->data.binary.left, commands, index);

        collect_pipeline_commands(node->data.binary.right, commands, index);
    }
    else {
        commands[(*index)++] = node;
    }
}

static int execute_pipeline(AstNode *node)
{
    size_t count = count_pipeline_commands(node);
    size_t pipe_count = count - 1;

    AstNode **commands = malloc(count * sizeof(AstNode *));
    pid_t *pids = malloc(count * sizeof(pid_t));
    int *pipefds = malloc(pipe_count * 2 * sizeof(int));

    if (commands == NULL || pids == NULL || (pipe_count > 0 && pipefds == NULL)) {
        perror("malloc");
        free(commands);
        free(pids);
        free(pipefds);
        return 1;
    }

    size_t index = 0;
    collect_pipeline_commands(node, commands, &index);

    // Создаём все каналы заранее
    size_t created_pipes = 0;

    for (size_t i = 0; i < pipe_count; i++) {
        if (pipe(&pipefds[i * 2]) == -1) {
            perror("pipe");

            for (size_t j = 0; j < created_pipes; j++) {
                close(pipefds[j * 2]);
                close(pipefds[j * 2 + 1]);
            }

            free(commands);
            free(pids);
            free(pipefds);
            return 1;
        }

        created_pipes++;
    }

    fflush(NULL);

    size_t created_processes = 0;

    // Запускаем все команды
    for (size_t i = 0; i < count; i++) {
        pid_t pid = fork();

        if (pid == -1) {
            perror("fork");

            // Закрываем все каналы в родителе
            for (size_t j = 0; j < pipe_count; j++) {
                close(pipefds[j * 2]);
                close(pipefds[j * 2 + 1]);
            }

            // Останавливаем уже запущенные процессы
            for (size_t j = 0; j < created_processes; j++) {
                kill(pids[j], SIGTERM);
            }

            // Дожидаемся их завершения
            for (size_t j = 0; j < created_processes; j++) {
                wait_for_process(pids[j], NULL);
            }

            free(commands);
            free(pids);
            free(pipefds);
            return 1;
        }

        if (pid == 0) {
            signal(SIGINT, SIG_DFL);
            signal(SIGQUIT, SIG_DFL);
            signal(SIGTSTP, SIG_DFL);
            signal(SIGTTIN, SIG_DFL);
            signal(SIGTTOU, SIG_DFL);
            // Если команда не первая, подключаем stdin
            // к предыдущему каналу
            if (i > 0) {
                if (dup2(pipefds[(i - 1) * 2], STDIN_FILENO) == -1) {
                    perror("dup2");
                    _exit(1);
                }
            }

            // Если команда не последняя, подключаем stdout
            // к следующему каналу
            if (i < pipe_count) {
                if (dup2(pipefds[i * 2 + 1], STDOUT_FILENO) == -1) {
                    perror("dup2");
                    _exit(1);
                }
            }

            // Закрываем все исходные дескрипторы каналов
            for (size_t j = 0; j < pipe_count; j++) {
                close(pipefds[j * 2]);
                close(pipefds[j * 2 + 1]);
            }

            int result = execute(commands[i]);

            fflush(stdout);
            _exit(result);
        }

        pids[i] = pid;
        created_processes++;
    }

    // Родитель больше не использует каналы
    for (size_t i = 0; i < pipe_count; i++) {
        close(pipefds[i * 2]);
        close(pipefds[i * 2 + 1]);
    }

    // Дожидаемся всех процессов
    int last_status = 0;
    int wait_error = 0;

    for (size_t i = 0; i < count; i++) {
        int status;

        if (wait_for_process(pids[i], &status) == -1) { // сначала запускаем все процессы, а потом ожидаем их завершения, чтобы не было взаимной блокировки
            wait_error = 1;
            continue;
        }

        if (i == count - 1) {
            last_status = status;
        }
    }

    free(commands);
    free(pids);
    free(pipefds);

    if (wait_error)
        return 1;

    if (WIFEXITED(last_status))
        return WEXITSTATUS(last_status);

    if (WIFSIGNALED(last_status))
        return 128 + WTERMSIG(last_status);

    return 1;
}

static int execute_background(AstNode *node)
{
    pid_t pid = fork();

    if (pid == -1) {
        perror("fork");
        return 1;
    }

    if (pid == 0) {
        /* Каждое фоновое задание получает отдельную группу процессов. */
        (void)setpgid(0, 0);
        signal(SIGINT, SIG_DFL);
        signal(SIGQUIT, SIG_DFL);
        signal(SIGTSTP, SIG_DFL);
        signal(SIGTTIN, SIG_DFL);
        signal(SIGTTOU, SIG_DFL);
        int status = execute(node->data.background.child);
        _exit(status);
    }

    /* Дублируем setpgid в родителе, чтобы избежать гонки с дочерним. */
    (void)setpgid(pid, pid);
    if (jobs_add(pid, pid) == -1) {
        kill(-pid, SIGTERM);
        wait_for_process(pid, NULL);
        return 1;
    }
    return 0;
}

static int execute_subshell(AstNode *node)
{
    pid_t pid = fork();

    if (pid == -1) {
        perror("fork");
        return 1;
    }

    if (pid == 0) {
        if (apply_redirections(node->data.subshell.redirections) == -1) {
            _exit(1);
        }

        int result = execute(node->data.subshell.body);
        _exit(result);
    }

    int status;

    if (wait_for_process(pid, &status) == -1) {
        return 1;
    }

    if (WIFEXITED(status)) {
        return WEXITSTATUS(status);
    }

    if (WIFSIGNALED(status)) {
        return 128 + WTERMSIG(status);
    }

    return 1;
}

int execute(AstNode *node)
{
    if (shell_exit_requested()) {
        return shell_exit_status();
    }
    
    if (node == NULL) {
        return 0;
    }

    switch (node->type) {
        case AST_SIMPLE:
            return execute_simple(node);

        case AST_PIPE:
            return execute_pipeline(node);

        case AST_AND: {
            int left_status = execute(node->data.binary.left);

            if (left_status == 0) {
                return execute(node->data.binary.right);
            }

            return left_status;
        }

        case AST_OR: {
            int left_status = execute(node->data.binary.left);

            if (left_status != 0) {
                return execute(node->data.binary.right);
            }

            return left_status;
        }

        case AST_SEQUENCE: {
            execute(node->data.binary.left);
            return execute(node->data.binary.right);
        }

        case AST_BACKGROUND:
            return execute_background(node);

        case AST_SUBSHELL:
            return execute_subshell(node);

        default:
            fprintf(stderr, "Unsupported AST node\n");
            return 1;
    }
}

void reap_background_processes(void)
{
    jobs_reap();
}

int wait_for_background_processes(void)
{
    return jobs_wait_all();
}
