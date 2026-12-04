#pragma once

#include "fat32.h"

#include <stdint.h>

#define OPEN_FILE_LIMIT 10
#define OPEN_FILE_NAME_SIZE 13
#define OPEN_FILE_PATH_SIZE 256

//state of an opened file in the user space shell
typedef struct {
    int used;
    char name[OPEN_FILE_NAME_SIZE];
    char path[OPEN_FILE_PATH_SIZE];
    uint32_t parent_cluster;
    long directory_entry_offset;
    uint32_t offset;
    int can_read;
    int can_write;
} OpenFile;

//global table tracking all concurrently opened files
typedef struct {
    OpenFile files[OPEN_FILE_LIMIT];
} OpenFileTable;

//clear and initialize the open-file table
void open_files_init(OpenFileTable *table);

//add an opened file entry to the table with access modes
int open_file_open(Fat32 *file_system, OpenFileTable *table,
                   uint32_t parent_cluster, const char *name,
                   const char *path, const char *flags);

//remove an open file entry from the table
int open_file_close(Fat32 *file_system, OpenFileTable *table,
                    uint32_t parent_cluster, const char *name);

//print all open file descriptors to stdout
void open_file_list(const OpenFileTable *table);

//update the internal read/write offset of an open file
int open_file_seek(Fat32 *file_system, OpenFileTable *table,
                   uint32_t parent_cluster, const char *name,
                   uint32_t offset);

//read data starting from the stored offset up to size bytes
int open_file_read(Fat32 *file_system, OpenFileTable *table,
                   uint32_t parent_cluster, const char *name,
                   uint64_t size);

//report whether a file in the given directory is open
int open_file_is_open(const OpenFileTable *table, uint32_t parent_cluster,
                      const char *name);

//report whether any open file lives in the given directory
int open_file_in_directory(const OpenFileTable *table,
                           uint32_t directory_cluster);

//write data starting at the stored offset and grow the file as needed
int open_file_write(Fat32 *file_system, OpenFileTable *table,
                    uint32_t parent_cluster, const char *name,
                    const char *data, size_t length);
