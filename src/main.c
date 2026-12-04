#include "commands.h"
#include "directory.h"
#include "fat32.h"
#include "lexer.h"
#include "open_files.h"

#include <errno.h>
#include <inttypes.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAX_PATH_DEPTH 64

//current directory state for the shell prompt
typedef struct {
    uint32_t current_cluster;
    char path[MAX_PATH_DEPTH][DIRECTORY_PRINT_NAME_SIZE];
    size_t depth;
} ShellState;

static const char *get_image_name(const char *path)
{
    const char *backslash;
    const char *forward_slash;
    const char *name;

    //remove the host path from the prompt image name
    backslash = strrchr(path, '\\');
    forward_slash = strrchr(path, '/');
    name = path;

    if (backslash != NULL && backslash + 1 > name) {
        name = backslash + 1;
    }
    if (forward_slash != NULL && forward_slash + 1 > name) {
        name = forward_slash + 1;
    }
    return name;
}

static int has_argument_count(const tokenlist *tokens, size_t expected)
{
    if (tokens->size == expected) {
        return 1;
    }

    fprintf(stderr, "error incorrect number of command arguments\n");
    return 0;
}

static void print_prompt(const char *image_name, const ShellState *state)
{
    size_t index;

    //build the prompt from the current path components
    printf("%s", image_name);
    for (index = 0; index < state->depth; index++) {
        printf("/%s", state->path[index]);
    }
    printf("/> ");
    fflush(stdout);
}

static int command_ls(Fat32 *file_system, const ShellState *state)
{
    char name[DIRECTORY_PRINT_NAME_SIZE];
    DirectoryEntry entry;
    DirectoryIterator iterator;
    int result;

    //print every visible short name entry
    directory_iterator_init(&iterator, state->current_cluster);
    while ((result = directory_iterator_next(file_system, &iterator,
                                              &entry)) == 1) {
        if (directory_entry_is_visible(&entry)) {
            directory_format_name(&entry, name);
            printf("%s\n", name);
        }
    }
    return result == 0;
}

static int parse_unsigned_value(const char *input, uint64_t *value)
{
    char *end;
    unsigned long long parsed;

    if (input[0] == '-' || input[0] == '\0') {
        return 0;
    }
    errno = 0;
    parsed = strtoull(input, &end, 10);
    if (errno != 0 || *end != '\0') {
        return 0;
    }
    *value = (uint64_t)parsed;
    return 1;
}

static int build_image_path(const ShellState *state, const char *name,
                            char output[OPEN_FILE_PATH_SIZE])
{
    size_t used;
    size_t index;
    size_t length;

    output[0] = '/';
    output[1] = '\0';
    used = 1;
    for (index = 0; index < state->depth; index++) {
        length = strlen(state->path[index]);
        if (used + length + 1 >= OPEN_FILE_PATH_SIZE) {
            return 0;
        }
        memcpy(output + used, state->path[index], length);
        used += length;
        output[used++] = '/';
        output[used] = '\0';
    }
    length = strlen(name);
    if (used + length >= OPEN_FILE_PATH_SIZE) {
        return 0;
    }
    memcpy(output + used, name, length + 1);
    return 1;
}

static int command_cd(Fat32 *file_system, ShellState *state,
                      const char *directory_name)
{
    char name[DIRECTORY_PRINT_NAME_SIZE];
    DirectoryEntry entry;
    uint32_t target_cluster;
    int result;

    //validate the target before updating shell state
    if (strcmp(directory_name, ".") == 0) {
        return 1;
    }
    //the root directory has no parent entry
    if (strcmp(directory_name, "..") == 0
        && state->current_cluster == file_system->root_cluster) {
        return 1;
    }
    if (strcmp(directory_name, "..") != 0
        && state->depth >= MAX_PATH_DEPTH) {
        fprintf(stderr, "error maximum directory depth reached\n");
        return 0;
    }

    result = directory_find_entry(file_system, state->current_cluster,
                                  directory_name, &entry);
    if (result == -2) {
        fprintf(stderr, "error invalid directory name %s\n",
                directory_name);
        return 0;
    }
    if (result < 0) {
        return 0;
    }
    if (result == 0) {
        fprintf(stderr, "error directory %s does not exist\n",
                directory_name);
        return 0;
    }
    if ((entry.attributes & ATTR_DIRECTORY) == 0) {
        fprintf(stderr, "error %s is not a directory\n", directory_name);
        return 0;
    }

    target_cluster = entry.first_cluster;
    //a zero parent cluster points to the fat32 root
    if (strcmp(directory_name, "..") == 0 && target_cluster == 0) {
        target_cluster = file_system->root_cluster;
    }
    if (!fat32_is_valid_cluster(file_system, target_cluster)) {
        fprintf(stderr, "error directory has an invalid first cluster\n");
        return 0;
    }

    //change state only after every check succeeds
    if (strcmp(directory_name, "..") == 0) {
        if (state->depth > 0) {
            state->depth--;
        }
    } else {
        directory_format_name(&entry, name);
        strcpy(state->path[state->depth], name);
        state->depth++;
    }
    state->current_cluster = target_cluster;
    return 1;
}

static int run_shell(Fat32 *file_system, const char *image_name)
{
    char *input;
    tokenlist *tokens;
    ShellState state;
    OpenFileTable open_files;
    char file_path[OPEN_FILE_PATH_SIZE];
    uint64_t numeric_value;
    int should_exit;

    //start navigation at the root cluster
    memset(&state, 0, sizeof(state));
    state.current_cluster = file_system->root_cluster;
    open_files_init(&open_files);
    should_exit = 0;

    while (!should_exit) {
        print_prompt(image_name, &state);

        input = get_input();
        if (input == NULL) {
            putchar('\n');
            break;
        }

        tokens = get_tokens(input);
        free(input);
        if (tokens == NULL) {
            fprintf(stderr, "error unable to parse command\n");
            return 0;
        }

        if (tokens->size == 0) {
            //return to the prompt after blank input
            free_tokens(tokens);
            continue;
        }

        //run the command named by the first token
        if (strcmp(tokens->items[0], "info") == 0) {
            if (has_argument_count(tokens, 1)) {
                fat32_print_info(file_system);
            }
        } else if (strcmp(tokens->items[0], "exit") == 0) {
            if (has_argument_count(tokens, 1)) {
                should_exit = 1;
            }
        } else if (strcmp(tokens->items[0], "ls") == 0) {
            if (has_argument_count(tokens, 1)) {
                command_ls(file_system, &state);
            }
        } else if (strcmp(tokens->items[0], "cd") == 0) {
            if (has_argument_count(tokens, 2)) {
                command_cd(file_system, &state, tokens->items[1]);
            }
        } else if (strcmp(tokens->items[0], "mkdir") == 0) {
            if (has_argument_count(tokens, 2)) {
                command_mkdir(file_system, state.current_cluster,
                              tokens->items[1]);
            }
        } else if (strcmp(tokens->items[0], "creat") == 0) {
            if (has_argument_count(tokens, 2)) {
                command_creat(file_system, state.current_cluster,
                              tokens->items[1]);
            }
        } else if (strcmp(tokens->items[0], "rm") == 0) {
            if (has_argument_count(tokens, 2)) {
                command_rm(file_system, &open_files, state.current_cluster,
                           tokens->items[1]);
            }
        } else if (strcmp(tokens->items[0], "rmdir") == 0) {
            if (has_argument_count(tokens, 2)) {
                command_rmdir(file_system, &open_files,
                              state.current_cluster, tokens->items[1]);
            }
        } else if (strcmp(tokens->items[0], "mv") == 0) {
            if (has_argument_count(tokens, 3)) {
                command_mv(file_system, &open_files, state.current_cluster,
                           tokens->items[1], tokens->items[2]);
            }
        } else if (strcmp(tokens->items[0], "write") == 0) {
            if (has_argument_count(tokens, 3)) {
                command_write(file_system, &open_files,
                              state.current_cluster, tokens->items[1],
                              tokens->items[2]);
            }
        } else if (strcmp(tokens->items[0], "open") == 0) {
            if (has_argument_count(tokens, 3)) {
                if (build_image_path(&state, tokens->items[1], file_path)) {
                    open_file_open(file_system, &open_files,
                                   state.current_cluster, tokens->items[1],
                                   file_path, tokens->items[2]);
                } else {
                    fprintf(stderr, "error file path is too long\n");
                }
            }
        } else if (strcmp(tokens->items[0], "close") == 0) {
            if (has_argument_count(tokens, 2)) {
                open_file_close(file_system, &open_files,
                                state.current_cluster, tokens->items[1]);
            }
        } else if (strcmp(tokens->items[0], "lsof") == 0) {
            if (has_argument_count(tokens, 1)) {
                open_file_list(&open_files);
            }
        } else if (strcmp(tokens->items[0], "lseek") == 0) {
            if (has_argument_count(tokens, 3)) {
                if (!parse_unsigned_value(tokens->items[2], &numeric_value)
                    || numeric_value > UINT32_MAX) {
                    fprintf(stderr, "error invalid file offset\n");
                } else {
                    open_file_seek(file_system, &open_files,
                                   state.current_cluster, tokens->items[1],
                                   (uint32_t)numeric_value);
                }
            }
        } else if (strcmp(tokens->items[0], "read") == 0) {
            if (has_argument_count(tokens, 3)) {
                if (!parse_unsigned_value(tokens->items[2], &numeric_value)) {
                    fprintf(stderr, "error invalid read size\n");
                } else {
                    open_file_read(file_system, &open_files,
                                   state.current_cluster, tokens->items[1],
                                   numeric_value);
                }
            }
        } else {
            fprintf(stderr, "error unknown command %s\n",
                    tokens->items[0]);
        }

        free_tokens(tokens);
    }
    return 1;
}

int main(int argc, char *argv[])
{
    Fat32 file_system;
    const char *image_name;
    int result;

    if (argc != 2) {
        fprintf(stderr, "usage %s fat32_image\n", argv[0]);
        return EXIT_FAILURE;
    }

    if (!fat32_open(&file_system, argv[1])) {
        return EXIT_FAILURE;
    }

    image_name = get_image_name(argv[1]);
    result = run_shell(&file_system, image_name);
    fat32_close(&file_system);
    return result ? EXIT_SUCCESS : EXIT_FAILURE;
}
