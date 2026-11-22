#include "lexer.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define INPUT_START_SIZE 128

char *get_input(void)
{
    char *buffer;
    char *larger_buffer;
    size_t capacity;
    size_t length;
    int character;

    //read one complete command line
    capacity = INPUT_START_SIZE;
    length = 0;
    buffer = malloc(capacity);
    if (buffer == NULL) {
        return NULL;
    }

    while ((character = getchar()) != '\n' && character != EOF) {
        //grow the input buffer as needed
        if (length + 1 >= capacity) {
            capacity *= 2;
            larger_buffer = realloc(buffer, capacity);
            if (larger_buffer == NULL) {
                free(buffer);
                return NULL;
            }
            buffer = larger_buffer;
        }
        buffer[length] = (char)character;
        length++;
    }

    if (character == EOF && length == 0) {
        free(buffer);
        return NULL;
    }

    buffer[length] = '\0';
    return buffer;
}

tokenlist *new_tokenlist(void)
{
    tokenlist *tokens;

    //create an empty null terminated token list
    tokens = malloc(sizeof(*tokens));
    if (tokens == NULL) {
        return NULL;
    }

    tokens->items = malloc(sizeof(*tokens->items));
    if (tokens->items == NULL) {
        free(tokens);
        return NULL;
    }

    tokens->items[0] = NULL;
    tokens->size = 0;
    return tokens;
}

bool add_token(tokenlist *tokens, const char *item)
{
    char **larger_items;
    char *copy;
    size_t next;

    //copy one token into the list
    next = tokens->size;
    larger_items = realloc(tokens->items,
                           (next + 2) * sizeof(*tokens->items));
    if (larger_items == NULL) {
        return false;
    }
    tokens->items = larger_items;

    copy = malloc(strlen(item) + 1);
    if (copy == NULL) {
        return false;
    }
    strcpy(copy, item);

    tokens->items[next] = copy;
    tokens->items[next + 1] = NULL;
    tokens->size++;
    return true;
}

tokenlist *get_tokens(const char *input)
{
    char *copy;
    char *token;
    tokenlist *tokens;

    //split the input on spaces and tabs
    copy = malloc(strlen(input) + 1);
    if (copy == NULL) {
        return NULL;
    }
    strcpy(copy, input);

    tokens = new_tokenlist();
    if (tokens == NULL) {
        free(copy);
        return NULL;
    }

    token = strtok(copy, " \t");
    while (token != NULL) {
        if (!add_token(tokens, token)) {
            free(copy);
            free_tokens(tokens);
            return NULL;
        }
        token = strtok(NULL, " \t");
    }

    free(copy);
    return tokens;
}

void free_tokens(tokenlist *tokens)
{
    size_t index;

    //release every token and the list
    if (tokens == NULL) {
        return;
    }

    for (index = 0; index < tokens->size; index++) {
        free(tokens->items[index]);
    }
    free(tokens->items);
    free(tokens);
}
