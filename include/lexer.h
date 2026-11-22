#pragma once

#include <stdbool.h>
#include <stddef.h>

//dynamic list of command tokens
typedef struct {
    char **items;
    size_t size;
} tokenlist;

char *get_input(void);
tokenlist *get_tokens(const char *input);
tokenlist *new_tokenlist(void);
bool add_token(tokenlist *tokens, const char *item);
void free_tokens(tokenlist *tokens);
