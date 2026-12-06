#ifndef EXECUTOR_H
#define EXECUTOR_H

#include "parser.h"

int execute(AstNode *node);
void reap_background_processes(void); // // функция сбора зомби
int wait_for_background_processes(void);

#endif