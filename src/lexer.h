#ifndef LEXER_H
#define LEXER_H

#include <stddef.h>

typedef enum {
    TOKEN_WORD,

    TOKEN_PIPE,        // |
    TOKEN_BACKGROUND,  // &
    TOKEN_SEMICOLON,   // ;
    TOKEN_AND,         // &&
    TOKEN_OR,          // ||

    TOKEN_LPAREN,      // (
    TOKEN_RPAREN,      // )

    TOKEN_INPUT,       // <
    TOKEN_OUTPUT,      // >
    TOKEN_APPEND,      // >>

    TOKEN_END
} TokenType;

typedef struct {
    TokenType type;
    char *value;
} Token;

typedef struct {
    Token *tokens; // указатель на первый элемент массива токенов
    size_t count;  // Количество токенов, которые уже находятся в массиве
    size_t capacity; // Количество токенов, для которых сейчас выделена память
} TokenArray;

/* Разбивает строку на последовательность токенов. */
int lex(const char *input, TokenArray *result);

/* Освобождает память, занятую токенами. */
void free_tokens(TokenArray *array);

/* Возвращает название типа токена, преобразует тип токена в строку */
const char *token_type_name(TokenType type);

#endif 