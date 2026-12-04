#pragma once

#include "fat32.h"

#include <stdint.h>

#define DIRECTORY_NAME_SIZE 11
#define DIRECTORY_PRINT_NAME_SIZE 13

#define ATTR_VOLUME_ID 0x08
#define ATTR_DIRECTORY 0x10
#define ATTR_ARCHIVE 0x20
#define ATTR_LONG_NAME 0x0f

//decoded short directory entry
typedef struct {
    unsigned char name[DIRECTORY_NAME_SIZE];
    uint8_t attributes;
    uint32_t first_cluster;
    uint32_t file_size;
    uint64_t image_offset;
} DirectoryEntry;

//position within a directory cluster chain
typedef struct {
    uint32_t current_cluster;
    uint64_t offset_in_cluster;
    uint64_t clusters_visited;
    int finished;
} DirectoryIterator;

void directory_iterator_init(DirectoryIterator *iterator,
                             uint32_t first_cluster);
int directory_iterator_next(Fat32 *file_system,
                            DirectoryIterator *iterator,
                            DirectoryEntry *entry);
int directory_entry_is_visible(const DirectoryEntry *entry);
void directory_format_name(const DirectoryEntry *entry,
                           char output[DIRECTORY_PRINT_NAME_SIZE]);
int directory_make_short_name(const char *input,
                              unsigned char output[DIRECTORY_NAME_SIZE]);
int directory_find_entry(Fat32 *file_system, uint32_t directory_cluster,
                         const char *name, DirectoryEntry *entry);
int directory_find_free_slot(Fat32 *file_system, uint32_t directory_cluster,
                             uint64_t *slot_offset);
int directory_write_entry(Fat32 *file_system, uint64_t slot_offset,
                          const unsigned char name[DIRECTORY_NAME_SIZE],
                          uint8_t attributes, uint32_t first_cluster,
                          uint32_t file_size);
int directory_delete_entry(Fat32 *file_system, uint32_t directory_cluster,
                           uint64_t entry_offset);
int directory_update_file(Fat32 *file_system, uint64_t entry_offset,
                          uint32_t first_cluster, uint32_t file_size);
int directory_rename_entry(Fat32 *file_system, uint32_t directory_cluster,
                           uint64_t entry_offset,
                           const unsigned char name[DIRECTORY_NAME_SIZE]);
int directory_move_entry(Fat32 *file_system, uint32_t source_directory,
                         uint64_t entry_offset,
                         uint32_t destination_directory);
int directory_set_parent(Fat32 *file_system, uint32_t directory_cluster,
                         uint32_t parent_cluster);
