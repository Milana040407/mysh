#include "lexer.h"

#include <stdlib.h>
#include <string.h>
#include <ctype.h>

/*Она принимает тип токена и возвращает его название в виде строки. Это нужно для удобной проверки работы лексера.*/
const char *token_type_name(TokenType type)
{
    switch (type) {
        case TOKEN_WORD:
            return "WORD";

        case TOKEN_PIPE:
            return "PIPE";

        case TOKEN_BACKGROUND:
            return "BACKGROUND";

        case TOKEN_SEMICOLON:
            return "SEMICOLON";

        case TOKEN_AND:
            return "AND";

        case TOKEN_OR:
            return "OR";

        case TOKEN_LPAREN:
            return "LPAREN";

        case TOKEN_RPAREN:
            return "RPAREN";

        case TOKEN_INPUT:
            return "INPUT";

        case TOKEN_OUTPUT:
            return "OUTPUT";

        case TOKEN_APPEND:
            return "APPEND";

        case TOKEN_END:
            return "END";
        default:
            return "UNKNOWN";
    }
}

/*Лексер будет выделять память под строки токенов и сам массив токенов. Когда они больше не нужны, эту память необходимо освободить.*/
void free_tokens(TokenArray *array)
{
    if (array == NULL) {
        return;
    }

    for (size_t i = 0; i < array->count; i++) {
        free(array->tokens[i].value);
    }

    free(array->tokens);

    array->tokens = NULL;
    array->count = 0;
    array->capacity = 0;
}

/*Мы будем добавлять токены в динамический массив, который при необходимости увеличивается*/
static int add_token(
    TokenArray *array,
    TokenType type,
    const char *value
)
{
    /* Если места не хватает, увеличиваем массив. */
    if (array->count == array->capacity) {
        size_t new_capacity;

        if (array->capacity == 0) {
            new_capacity = 4;
        } else {
            new_capacity = array->capacity * 2;
        }

        Token *temp = realloc(array->tokens, new_capacity * sizeof(Token));

        if (temp == NULL) {
            return -1;
        }

        array->tokens = temp;
        array->capacity = new_capacity;
    }

    /* Выбираем место для нового токена. */
    Token *token = &array->tokens[array->count]; //получает адрес следующего свободного элемента

    token->type = type;
    token->value = NULL; //Чтобы указатель имел безопасное начальное значение. Например, у TOKEN_END строкового значения не будет, 
    // поэтому value останется NULL.

    /* Если строка передана, копируем её в отдельную память. */
    if (value != NULL) {
        size_t length = strlen(value);

        token->value = malloc(length + 1);

        if (token->value == NULL) {
            return -1;
        }

        memcpy(token->value, value, length + 1);
    }

    array->count++; //токен считается добавленным, только если мы успешно подготовили все его данные. Если не удалось выделить 
    // память под строку, количество готовых токенов увеличивать нельзя
    // а это - для добавления TOKEN_END

    return 0;
}

/* Проверяет, начинается ли оператор в текущей позиции. */
static int get_operator(
    const char *input, 
    TokenType *type, 
    size_t *length 
)
{
    /* Сначала проверяем двухсимвольные операторы. */
    if (input[0] == '&' && input[1] == '&') {
        *type = TOKEN_AND;
        *length = 2;
        return 1;
    }

    if (input[0] == '|' && input[1] == '|') {
        *type = TOKEN_OR;
        *length = 2;
        return 1;
    }

    if (input[0] == '>' && input[1] == '>') {
        *type = TOKEN_APPEND;
        *length = 2;
        return 1;
    }

    /* Теперь проверяем односимвольные операторы. */
    switch (input[0]) {
        case '|':
            *type = TOKEN_PIPE;
            break;

        case '&':
            *type = TOKEN_BACKGROUND;
            break;

        case ';':
            *type = TOKEN_SEMICOLON;
            break;

        case '(':
            *type = TOKEN_LPAREN;
            break;

        case ')':
            *type = TOKEN_RPAREN;
            break;

        case '<':
            *type = TOKEN_INPUT;
            break;

        case '>':
            *type = TOKEN_OUTPUT;
            break;

        default:
            return 0;
    }

    *length = 1;
    return 1;
}

// добавляет символы в динамический буфер
static int append_char(char **buffer, size_t *length, size_t *capacity, char c)
{ 
/*функция может вызвать realloc(), который иногда перемещает буфер в другое место памяти
Если адрес изменился, нам необходимо обновить переменную buffer в вызывающем коде.
Поэтому мы передаём адрес указателя — char **buffer. Тогда функция сможет изменить исходный указатель.
Поскольку buffer имеет тип char *, адрес этой переменной имеет тип char **
Указатели на length и capacity нужно, чтобы функция могла изменить длину строки и размер буфера, а изменения сохранились 
после её завершения.*/

    //Проверяем, хватает ли памяти
    if (*length + 1 >= *capacity) {
        size_t new_capacity;

        if (*capacity == 0) {
            new_capacity = 16;
        } else {
            new_capacity = *capacity * 2;
        }

        char *new_buffer = realloc(*buffer, new_capacity); //realloc() пытается изменить размер уже выделенной области памяти.

        if (new_buffer == NULL) {
            return -1;
        }

        *buffer = new_buffer;
        *capacity = new_capacity;
    }

    (*buffer)[*length] = c;
    (*length)++;

    (*buffer)[*length] = '\0';

    return 0;
}

int lex(const char *input, TokenArray *result)
{
    result->tokens = NULL;
    result->count = 0;
    result->capacity = 0;

    size_t i = 0;

    while (input[i] != '\0') {

        // 1. Пропускаем пробельные символы
        if (isspace((unsigned char)input[i])) {
            i++;
            continue;
        }

        // 2. Комментарий в начале слова
        if (input[i] == '#') {
            break;
        }

        // 3. Проверяем, не встретился ли оператор
        TokenType type;
        size_t op_len;

        if (get_operator(input + i, &type, &op_len)) {
            char op[3];

            memcpy(op, input + i, op_len);
            op[op_len] = '\0';

            if (add_token(result, type, op) != 0) {
                goto error; 
            }

            i += op_len;
            continue;
        }

        // 4. Начинаем собирать слово
        char *buffer = NULL;
        size_t length = 0;
        size_t capacity = 0;
        int word_started = 0; //показывает, начали ли мы формировать слово, даже если пока не добавили в буфер ни одного символа

        while (input[i] != '\0') { 
            /*Он заканчивается, когда:
            - встретился пробел вне кавычек;
            - встретился оператор вне кавычек;
            - достигнут конец строки.*/

            // Пробел вне кавычек завершает слово
            if (isspace((unsigned char)input[i])) {
                break;
            }

            // Оператор вне кавычек завершает слово
            if (get_operator(input + i, &type, &op_len)) {
                break;
            }

            // 5. Обрабатываем обратный слеш вне кавычек
            if (input[i] == '\\') { 

                // Обратный слеш в самом конце строки — ошибка, потому что
                // Наш лексер не может выполнить правило «экранировать следующий символ», ведь следующего символа не существует
                if (input[i + 1] == '\0') {
                    free(buffer);
                    goto error;
                }

                // Продолжение строки: удаляем '\' и '\n'
                if (input[i + 1] == '\n') { 
                    i += 2;
                    continue; 
                }

                // Экранированный символ добавляется в буфер как обычный
                if (append_char(&buffer, &length,
                                &capacity, input[i + 1]) != 0) {
                    free(buffer);
                    goto error;
                }

                word_started = 1;
                i += 2; 
                continue;
            }

            // 6. Обрабатываем одинарные кавычки
            if (input[i] == '\'') {
                word_started = 1;
                i++;
                
                while (input[i] != '\0' && input[i] != '\'') {

                    if (append_char(&buffer, &length,
                                    &capacity, input[i]) != 0) {
                        free(buffer);
                        goto error;
                    }

                    i++;
                }

                // Закрывающая кавычка не найдена
                if (input[i] == '\0') {
                    free(buffer);
                    goto error;
                }

                i++; 
                continue;
            }

            // 7. Обрабатываем двойные кавычки
            if (input[i] == '"') {
                word_started = 1;
                i++;

                while (input[i] != '\0' && input[i] != '"') {

                    if (input[i] == '\\') {

                        char next = input[i + 1];

                        // Обратный слеш в конце незакрытой двойной кавычки — ошибка
                        if (next == '\0') {
                            free(buffer);
                            goto error;
                        }

                        if (next == '\n') {
                            i += 2;
                            continue;
                        }

                        // В двойных кавычках '\' экранирует только '"' и '\'
                        if (next == '"' || next == '\\') {

                            if (append_char(&buffer, &length,
                                            &capacity, next) != 0) {
                                free(buffer);
                                goto error;
                            }

                            i += 2;
                            continue;
                        }

                        // Перед другими символами '\' сохраняется
                        if (append_char(&buffer, &length,
                                        &capacity, '\\') != 0) {
                            free(buffer);
                            goto error;
                        }

                        i++;
                        continue;
                    }

                    if (append_char(&buffer, &length,
                                    &capacity, input[i]) != 0) {
                        free(buffer);
                        goto error;
                    }

                    i++;
                }

                // Закрывающая двойная кавычка не найдена
                if (input[i] == '\0') {
                    free(buffer);
                    goto error;
                }

                i++; 
                continue;
            }

            // 8. Обычный символ
            if (append_char(&buffer, &length,
                            &capacity, input[i]) != 0) {
                free(buffer);
                goto error;
            }

            word_started = 1;
            i++;
        }

        // 9. Сохраняем собранное слово
        if (word_started) {
            const char *word = buffer != NULL ? buffer : "";

            if (add_token(result, TOKEN_WORD, word) != 0) {
                free(buffer);
                goto error;
            }
        }

        free(buffer);
    }

    // 10. Добавляем завершающий токен
    if (add_token(result, TOKEN_END, NULL) != 0) {
        goto error;
    }

    return 0;

error:
    free_tokens(result);
    return -1;
}

/*Без кавычек: Пробелы разделяют слова, операторы распознаются, обратная косая черта \ позволяет экранировать следующий символ.
Внутри одинарных кавычек почти все символы воспринимаются буквально. Пробелы не разделяют слово, а обратная косая черта не имеет 
специального значения.
Внутри двойных кавычек пробелы тоже не разделяют слово, но у обратной косой черты есть особые правила: согласно заданию, внутри 
двойных кавычек она экранирует ", \ и перевод строки. Перед другими символами обратная косая черта сохраняется. */