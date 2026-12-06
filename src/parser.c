#include <stddef.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

#include "parser.h"

typedef struct {
    TokenArray *tokens; // Указатель на массив токенов, который создал лексер
    size_t pos; // Индекс текущего токена
} Parser;

static AstNode *parse_list(Parser *parser);
static AstNode *parse_command(Parser *parser);
static AstNode *parse_subshell(Parser *parser);

// получить текущий токен
static Token *current_token(Parser *parser)
{
    return &parser->tokens->tokens[parser->pos]; // Получить структуру Parser через указатель parser, Взять поле tokens — указатель на массив токенов.
                                                //Обратиться к массиву tokens->tokens, Получить элемент с индексом pos.
}

// переход к следующему токену
static void advance(Parser *parser)
{
    if (parser->pos < parser->tokens->count) {
        parser->pos++;
    }
}

// построение узлов AST в динамической памяти
static AstNode *new_node(AstType type) 
{
    AstNode *node = calloc(1, sizeof(AstNode)); // выделяет память и заполняет её нулями

    if (node == NULL) {
        return NULL;
    }

    node->type = type;

    return node;
}

// добавление слова
static int add_word(AstNode *node, const char *value)
{
    Word *word = malloc(sizeof(Word)); // Создаём новый элемент списка

    if (word == NULL) {
        return -1;
    }

    word->value = malloc(strlen(value) + 1); // Выделяем память для текста слова, добавляем 1, чтобы поместился и '\0'.

    if (word->value == NULL) {
        free(word);
        return -1;
    }

    strcpy(word->value, value);
    word->next = NULL; 

    if (node->data.simple.words == NULL) { // Проверяем, пустой ли список
        node->data.simple.words = word; // Если это первое слово команды, оно становится началом списка.
        return 0;
    }

    // Если список уже существует, находим последний элемент
    Word *current = node->data.simple.words; 

    while (current->next != NULL) { 
        current = current->next; 
    }

    current->next = word; 

    return 0;
}

// перенаправления хранятся отдельно от слов команды
static int add_redirection(AstNode *node, TokenType type, const char *filename)
{
    Redirection *redirection = malloc(sizeof(Redirection));

    if (redirection == NULL) {
        return -1;
    }

    redirection->filename = malloc(strlen(filename) + 1);

    if (redirection->filename == NULL) {
        free(redirection);
        return -1;
    }

    strcpy(redirection->filename, filename);

    redirection->type = type;
    redirection->next = NULL;

    if (node->data.simple.redirections == NULL) {
        node->data.simple.redirections = redirection;
        return 0;
    }

    Redirection *current = node->data.simple.redirections;

    while (current->next != NULL) {
        current = current->next;
    }

    current->next = redirection;

    return 0;
}

// обрабатывает только одну простую команду
static AstNode *parse_simple(Parser *parser)
{
    AstNode *node = new_node(AST_SIMPLE);

    if (node == NULL) {
        return NULL;
    }

    int has_word = 0; // Проверяем, было ли хотя бы одно слово

    while (current_token(parser)->type == TOKEN_WORD || 
           current_token(parser)->type == TOKEN_INPUT || 
           current_token(parser)->type == TOKEN_OUTPUT ||
           current_token(parser)->type == TOKEN_APPEND) {

        Token *token = current_token(parser); 

        if (token->type == TOKEN_WORD) {
            if (add_word(node, token->value) != 0) { // Если это TOKEN_WORD, добавляем его значение в список слов
                free_ast(node);
                return NULL;
            }

            has_word = 1;
            advance(parser);
        } else { 
            TokenType redirection_type = token->type; // Сохраняем тип оператора заранее, потому что после advance() текущим токеном станет уже не оператор, 
            // а следующий токен — предположительно имя файла.

            advance(parser);

            if (current_token(parser)->type != TOKEN_WORD) { // имя файла
                free_ast(node);
                return NULL;
            }

            Token *filename = current_token(parser); 

            if (add_redirection(node, redirection_type, filename->value) != 0) {
                free_ast(node);
                return NULL;
            }

            advance(parser); 
        }
    }

    if (!has_word) { // не соответствует грамматике
        free_ast(node);
        return NULL;
    }

    return node; 
}

static AstNode *parse_pipeline(Parser *parser)
{
    AstNode *left = parse_command(parser);

    if (left == NULL) {
        return NULL;
    }

    while (current_token(parser)->type == TOKEN_PIPE) {
        advance(parser);

        AstNode *right = parse_command(parser);

        if (right == NULL) {
            free_ast(left);
            return NULL;
        }

        AstNode *pipe_node = new_node(AST_PIPE); // Создаём узел конвейера

        if (pipe_node == NULL) {
            free_ast(left);
            free_ast(right);
            return NULL;
        }

        pipe_node->data.binary.left = left;
        pipe_node->data.binary.right = right;

        left = pipe_node; // После создания конвейера переменная left начинает указывать не на первую простую команду, а на всё дерево, которое мы уже построили.
    } 

    return left;
}

static AstNode *parse_and_or(Parser *parser)
{
    AstNode *left = parse_pipeline(parser); // && и || могут соединять конвейеры

    if (left == NULL) {
        return NULL;
    }

    while (current_token(parser)->type == TOKEN_AND ||
           current_token(parser)->type == TOKEN_OR) {

        TokenType operator_type = current_token(parser)->type; // сохраняем тип оператора, потому что дальше передвигаем позицию парсера.
        advance(parser);

        AstNode *right = parse_pipeline(parser); 

        if (right == NULL) {
            free_ast(left);
            return NULL;
        }

        AstType node_type;

        if (operator_type == TOKEN_AND) {
            node_type = AST_AND;
        } else {
            node_type = AST_OR; 
        }

        AstNode *operator_node = new_node(node_type); // Соединяем деревья

        if (operator_node == NULL) {
            free_ast(left);
            free_ast(right);
            return NULL;
        }

        operator_node->data.binary.left = left; 
        operator_node->data.binary.right = right; 

        left = operator_node; 
    }

    return left;
}

// добавление элемента к результату
static int append_sequence(AstNode **result, AstNode *item) // Переменная result хранит адрес узла дерева, функция должна уметь изменить сам указатель, хранящий 
// корень дерева
{
    if (item == NULL) { // item — текущий элемент списка, который только что разобрали
        return 0;
    }

    if (*result == NULL) { // result — дерево элементов, которые уже обработали
        *result = item;
        return 0;
    }

    AstNode *node = new_node(AST_SEQUENCE);

    if (node == NULL) {
        return -1;
    }

    node->data.binary.left = *result; // помещаем узел, на который сейчас указывает переменная result, в левую часть нового AST_SEQUENCE
    node->data.binary.right = item;

    *result = node;

    return 0;
}

static AstNode *parse_list(Parser *parser)
{
    AstNode *result = NULL;
    AstNode *item = parse_and_or(parser);

    if (item == NULL) {
        return NULL;
    }

    while (current_token(parser)->type == TOKEN_SEMICOLON ||
           current_token(parser)->type == TOKEN_BACKGROUND) {

        TokenType operator_type = current_token(parser)->type;
        advance(parser);

        if (operator_type == TOKEN_BACKGROUND && item != NULL) {
            AstNode *background_node = new_node(AST_BACKGROUND);

            if (background_node == NULL) {
                free_ast(result);
                free_ast(item);
                return NULL;
            }

            background_node->data.background.child = item; // Подключаем к узлу фонового запуска текущий элемент
            item = background_node; // Теперь item указывает уже не на исходную команду, а на оборачивающий её узел AST_BACKGROUND
        }

        if (append_sequence(&result, item) != 0) {
            free_ast(result);
            free_ast(item);
            return NULL;
        }

        item = NULL;

        if (current_token(parser)->type == TOKEN_END ||
            current_token(parser)->type == TOKEN_RPAREN) {
            break;
        }

        if (current_token(parser)->type == TOKEN_SEMICOLON ||
            current_token(parser)->type == TOKEN_BACKGROUND) {
            continue;
        }

        item = parse_and_or(parser); // Если список продолжается, разбираем следующий элемент

        if (item == NULL) {
            free_ast(result);
            return NULL;
        }
    }

    if (append_sequence(&result, item) != 0) { // добавляем последний элемент в result
        free_ast(result);
        free_ast(item);
        return NULL;
    }

    return result;
} 

// определяет, какой тип команды
static AstNode *parse_command(Parser *parser)
{
    if (current_token(parser)->type == TOKEN_LPAREN) {
        return parse_subshell(parser);
    }

    return parse_simple(parser);
}

static int add_subshell_redirection(AstNode *node, TokenType type,
                                    const char *filename)
{
    Redirection *item = malloc(sizeof(*item));
    if (item == NULL)
        return -1;

    item->filename = malloc(strlen(filename) + 1);
    if (item->filename == NULL) {
        free(item);
        return -1;
    }
    strcpy(item->filename, filename);
    item->type = type;
    item->next = NULL;

    Redirection **tail = &node->data.subshell.redirections;
    while (*tail != NULL)
        tail = &(*tail)->next;
    *tail = item;
    return 0;
}

static AstNode *parse_subshell(Parser *parser)
{
    if (current_token(parser)->type != TOKEN_LPAREN) {
        return NULL;
    }

    advance(parser);

    AstNode *body = parse_list(parser);

    if (body == NULL) {
        return NULL;
    }

    if (current_token(parser)->type != TOKEN_RPAREN) {
        free_ast(body);
        return NULL;
    }

    advance(parser);

    AstNode *node = new_node(AST_SUBSHELL);

    if (node == NULL) {
        free_ast(body);
        return NULL;
    }

    node->data.subshell.body = body;

    while (current_token(parser)->type == TOKEN_INPUT ||
           current_token(parser)->type == TOKEN_OUTPUT ||
           current_token(parser)->type == TOKEN_APPEND) {
        TokenType redirection_type = current_token(parser)->type;
        advance(parser);

        if (current_token(parser)->type != TOKEN_WORD ||
            add_subshell_redirection(node, redirection_type,
                                     current_token(parser)->value) != 0) {
            free_ast(node);
            return NULL;
        }
        advance(parser);
    }

    return node;
}

AstNode *parse(TokenArray *tokens)
{
    if (tokens == NULL || tokens->tokens == NULL ||
        tokens->count == 0) {
        return NULL;
    }

    Parser parser = {
        .tokens = tokens,
        .pos = 0
    };

    AstNode *root = parse_list(&parser);

    if (root == NULL) {
        return NULL;
    }

    if (current_token(&parser)->type != TOKEN_END) {
        free_ast(root);
        return NULL;
    }

    return root;
}

static void free_words(Word *word)
{
    while (word != NULL) {
        Word *next = word->next;

        free(word->value);
        free(word);

        word = next;
    }
}

static void free_redirections(Redirection *redirection)
{
    while (redirection != NULL) {
        Redirection *next = redirection->next;

        free(redirection->filename);
        free(redirection);

        redirection = next;
    }
}

void free_ast(AstNode *node)
{
    if (node == NULL) {
        return;
    }

    switch (node->type) {
        case AST_SIMPLE:
            free_words(node->data.simple.words);
            free_redirections(node->data.simple.redirections);
            break;

        case AST_SUBSHELL:
            free_ast(node->data.subshell.body);
            free_redirections(node->data.subshell.redirections);
            break;

        case AST_PIPE:
        case AST_AND:
        case AST_OR:
        case AST_SEQUENCE:
            free_ast(node->data.binary.left);
            free_ast(node->data.binary.right);
            break;

        case AST_BACKGROUND:
            free_ast(node->data.background.child);
            break;
    }

    free(node);
}