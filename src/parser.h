#ifndef PARSER_H
#define PARSER_H
// защищают заголовочный файл от повторного включения

#include "lexer.h"

typedef enum {
    AST_SIMPLE, // простая команда, например echo hello
    AST_SUBSHELL, // подоболочка, например (echo hello)
    AST_PIPE, // конвейер
    AST_AND, // логический оператор &&
    AST_OR, // логический оператор ||
    AST_SEQUENCE, // последовательное выполнение через ;
    AST_BACKGROUND // запуск команды в фоне через &
} AstType;

// Мы должны сохранить тип перенаправления и имя файла
typedef struct Redirection {
    TokenType type; 
    char *filename; 
    struct Redirection *next; // Указатель на следующее перенаправление, у команды может быть несколько перенаправлений, 
} Redirection; 

typedef struct Word {
    char *value;
    struct Word *next;
} Word;

// узел дерева.
typedef struct AstNode {
    AstType type; 

    union {
        struct {
            Word *words;
            Redirection *redirections;
        } simple; // простая команда

        struct {
            struct AstNode *body; // хранит указатель на корень дерева внутри скобок
            Redirection *redirections;
        } subshell; // подоболочка

        struct {
            struct AstNode *left;
            struct AstNode *right;
        } binary; // конвейер, логические операторыи и последовательное выполнение

        struct {
            struct AstNode *child;
        } background;
    } data; // фоновый узел
} AstNode;

AstNode *parse(TokenArray *tokens); 
void free_ast(AstNode *node); 

#endif