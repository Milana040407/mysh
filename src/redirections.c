#include "redirections.h"

#include <stdio.h>
#include <fcntl.h>
#include <unistd.h>

int apply_redirections(Redirection *redirections)
{
    for (Redirection *current = redirections;
         current != NULL;
         current = current->next) {

        int fd;
        int target;

        if (current->type == TOKEN_INPUT) {
            fd = open(current->filename, O_RDONLY);
            target = STDIN_FILENO; // Открываем файл только для чтения и связываем его со стандартным вводом
        }
        else if (current->type == TOKEN_OUTPUT) {
            fd = open(current->filename,
                      O_WRONLY | O_CREAT | O_TRUNC,
                      0666);

            target = STDOUT_FILENO;
        }
        else if (current->type == TOKEN_APPEND) {
            fd = open(current->filename,
                      O_WRONLY | O_CREAT | O_APPEND,
                      0666);

            target = STDOUT_FILENO;
        }
        else {
            continue;
        }

        if (fd == -1) {
            perror(current->filename);
            return -1;
        }

        if (dup2(fd, target) == -1) {
            perror("dup2");
            close(fd);
            return -1;
        }

        close(fd);
    }

    return 0;
}