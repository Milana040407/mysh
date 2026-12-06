#define _POSIX_C_SOURCE 200809L

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "lexer.h"
#include "parser.h"
#include "executor.h"
#include "builtins.h"
#include "jobs.h"

static const char *ast_name(AstType type)
{
    switch (type) {
        case AST_SIMPLE: return "SIMPLE";
        case AST_SUBSHELL: return "SUBSHELL";
        case AST_PIPE: return "PIPE";
        case AST_AND: return "AND";
        case AST_OR: return "OR";
        case AST_SEQUENCE: return "SEQUENCE";
        case AST_BACKGROUND: return "BACKGROUND";
    }
    return "UNKNOWN";
}

static void dump_ast(const AstNode *node, int depth)
{
    if (node == NULL) return;
    for (int i = 0; i < depth; ++i) printf("  ");
    printf("%s\n", ast_name(node->type));

    if (node->type == AST_SIMPLE) {
        for (Word *w = node->data.simple.words; w; w = w->next) {
            for (int i = 0; i < depth + 1; ++i) printf("  ");
            printf("WORD [%s]\n", w->value);
        }
        for (Redirection *r = node->data.simple.redirections; r; r = r->next) {
            for (int i = 0; i < depth + 1; ++i) printf("  ");
            printf("REDIR %s %s\n", token_type_name(r->type), r->filename);
        }
    } else if (node->type == AST_SUBSHELL) {
        dump_ast(node->data.subshell.body, depth + 1);
    } else if (node->type == AST_BACKGROUND) {
        dump_ast(node->data.background.child, depth + 1);
    } else {
        dump_ast(node->data.binary.left, depth + 1);
        dump_ast(node->data.binary.right, depth + 1);
    }
}

static int run_line(const char *line, int dump_tokens, int dump_tree)
{
    TokenArray tokens = {0};
    if (lex(line, &tokens) != 0) {
        fprintf(stderr, "mysh: lexer: syntax or allocation error\n");
        return 2;
    }

    if (dump_tokens) {
        for (size_t i = 0; i < tokens.count; ++i) {
            printf("%s", token_type_name(tokens.tokens[i].type));
            if (tokens.tokens[i].value != NULL)
                printf(" [%s]", tokens.tokens[i].value);
            putchar('\n');
        }
        free_tokens(&tokens);
        return 0;
    }

    AstNode *ast = parse(&tokens);
    if (ast == NULL) {
        fprintf(stderr, "mysh: parser: syntax error\n");
        free_tokens(&tokens);
        return 2;
    }

    if (dump_tree) {
        dump_ast(ast, 0);
        free_ast(ast);
        free_tokens(&tokens);
        return 0;
    }

    int status = execute(ast);
    reap_background_processes();
    free_ast(ast);
    free_tokens(&tokens);
    return status;
}

int main(int argc, char **argv)
{
    if (argc == 3 && strcmp(argv[1], "-c") == 0)
        return run_line(argv[2], 0, 0);
    if (argc == 2 && strcmp(argv[1], "--dump-tokens") == 0) {
        char *line = NULL;
        size_t cap = 0;
        ssize_t n = getline(&line, &cap, stdin);
        int result = n < 0 ? 0 : run_line(line, 1, 0);
        free(line);
        return result;
    }
    if (argc == 2 && strcmp(argv[1], "--dump-ast") == 0) {
        char *line = NULL;
        size_t cap = 0;
        ssize_t n = getline(&line, &cap, stdin);
        int result = n < 0 ? 0 : run_line(line, 0, 1);
        free(line);
        return result;
    }
    if (argc != 1) {
        fprintf(stderr, "Usage: mysh [-c command | --dump-tokens | --dump-ast]\n");
        return 2;
    }

    jobs_init();
    int interactive = isatty(STDIN_FILENO);
    char *line = NULL;
    size_t capacity = 0;
    int last_status = 0;

    for (;;) {
        reap_background_processes();
        if (interactive) {
            printf("mysh$ ");
            fflush(stdout);
        }

        ssize_t length = getline(&line, &capacity, stdin);
        if (length < 0)
            break;

        if (length == 1 && line[0] == '\n')
            continue;

        last_status = run_line(line, 0, 0);
        if (shell_exit_requested()) {
            last_status = shell_exit_status();
            break;
        }
    }

    free(line);
    reap_background_processes();
    return last_status;
}
