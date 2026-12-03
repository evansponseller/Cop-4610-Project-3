#include "directory.h"

#include <ctype.h>
#include <stdio.h>
#include <string.h>

#define DIRECTORY_ENTRY_SIZE 32
#define DELETED_ENTRY 0xe5
#define FREE_ENTRY 0x00

static uint16_t read_u16_le(const unsigned char *bytes)
{
    //decode a two byte little endian value
    return (uint16_t)bytes[0] | ((uint16_t)bytes[1] << 8);
}

static uint32_t read_u32_le(const unsigned char *bytes)
{
    //decode a four byte little endian value
    return (uint32_t)bytes[0]
           | ((uint32_t)bytes[1] << 8)
           | ((uint32_t)bytes[2] << 16)
           | ((uint32_t)bytes[3] << 24);
}

static void parse_entry(DirectoryEntry *entry,
                        const unsigned char raw[DIRECTORY_ENTRY_SIZE],
                        uint64_t image_offset)
{
    uint16_t cluster_high;
    uint16_t cluster_low;

    //decode one raw thirty two byte directory entry
    memcpy(entry->name, raw, DIRECTORY_NAME_SIZE);
    entry->attributes = raw[11];
    cluster_high = read_u16_le(&raw[20]);
    cluster_low = read_u16_le(&raw[26]);
    entry->first_cluster = ((uint32_t)cluster_high << 16) | cluster_low;
    entry->file_size = read_u32_le(&raw[28]);
    entry->image_offset = image_offset;
}

void directory_iterator_init(DirectoryIterator *iterator,
                             uint32_t first_cluster)
{
    //start at the first cluster in the directory chain
    iterator->current_cluster = first_cluster;
    iterator->offset_in_cluster = 0;
    iterator->clusters_visited = 1;
    iterator->finished = 0;
}

static int move_to_next_cluster(Fat32 *file_system,
                                DirectoryIterator *iterator)
{
    uint32_t next_cluster;

    //follow the fat when the current cluster is full
    if (iterator->clusters_visited >= file_system->total_clusters) {
        fprintf(stderr, "error directory cluster chain contains a cycle\n");
        return -1;
    }
    if (!fat32_get_next_cluster(file_system, iterator->current_cluster,
                                &next_cluster)) {
        fprintf(stderr, "error cannot read directory cluster chain\n");
        return -1;
    }
    if (fat32_is_end_of_chain(next_cluster)) {
        iterator->finished = 1;
        return 0;
    }
    if (!fat32_is_valid_cluster(file_system, next_cluster)) {
        fprintf(stderr, "error directory has an invalid cluster chain\n");
        return -1;
    }
    if (next_cluster == iterator->current_cluster) {
        fprintf(stderr, "error directory cluster chain contains a cycle\n");
        return -1;
    }

    iterator->current_cluster = next_cluster;
    iterator->offset_in_cluster = 0;
    iterator->clusters_visited++;
    return 1;
}

int directory_iterator_next(Fat32 *file_system,
                            DirectoryIterator *iterator,
                            DirectoryEntry *entry)
{
    unsigned char raw[DIRECTORY_ENTRY_SIZE];
    uint64_t image_offset;
    int result;

    if (iterator->finished) {
        return 0;
    }
    if (!fat32_is_valid_cluster(file_system, iterator->current_cluster)) {
        fprintf(stderr, "error directory starts at an invalid cluster\n");
        iterator->finished = 1;
        return -1;
    }

    //move through every cluster in a fragmented directory
    if (iterator->offset_in_cluster >= file_system->cluster_size) {
        result = move_to_next_cluster(file_system, iterator);
        if (result <= 0) {
            return result;
        }
    }

    image_offset = fat32_cluster_offset(file_system,
                                        iterator->current_cluster)
                   + iterator->offset_in_cluster;
    if (!fat32_read_at(file_system, image_offset, raw, sizeof(raw))) {
        fprintf(stderr, "error cannot read directory entry\n");
        iterator->finished = 1;
        return -1;
    }
    iterator->offset_in_cluster += DIRECTORY_ENTRY_SIZE;

    //zero marks the end of all used directory entries
    if (raw[0] == FREE_ENTRY) {
        iterator->finished = 1;
        return 0;
    }

    parse_entry(entry, raw, image_offset);
    return 1;
}

int directory_entry_is_visible(const DirectoryEntry *entry)
{
    //skip deleted long name and volume label entries
    if (entry->name[0] == DELETED_ENTRY) {
        return 0;
    }
    if (entry->attributes == ATTR_LONG_NAME) {
        return 0;
    }
    if ((entry->attributes & ATTR_VOLUME_ID) != 0) {
        return 0;
    }
    return 1;
}

void directory_format_name(const DirectoryEntry *entry,
                           char output[DIRECTORY_PRINT_NAME_SIZE])
{
    size_t base_length;
    size_t extension_length;
    size_t index;
    size_t output_length;

    //convert the stored name to printable form
    if (entry->name[0] == '.') {
        output[0] = '.';
        if (entry->name[1] == '.') {
            output[1] = '.';
            output[2] = '\0';
        } else {
            output[1] = '\0';
        }
        return;
    }

    base_length = 8;
    while (base_length > 0 && entry->name[base_length - 1] == ' ') {
        base_length--;
    }
    extension_length = 3;
    while (extension_length > 0
           && entry->name[8 + extension_length - 1] == ' ') {
        extension_length--;
    }

    output_length = 0;
    for (index = 0; index < base_length; index++) {
        output[output_length++] = (char)entry->name[index];
    }
    if (extension_length > 0) {
        output[output_length++] = '.';
        for (index = 0; index < extension_length; index++) {
            output[output_length++] = (char)entry->name[8 + index];
        }
    }
    output[output_length] = '\0';
}

static int valid_name_character(unsigned char character)
{
    if (character < 0x20 || character == ' ' || character == '"') {
        return 0;
    }

    return strchr("*+,./:;<=>?[\\]|", character) == NULL;
}

int directory_make_short_name(const char *input,
                              unsigned char output[DIRECTORY_NAME_SIZE])
{
    const char *dot;
    size_t base_length;
    size_t extension_length;
    size_t index;

    //convert user input to the stored eight dot three format
    memset(output, ' ', DIRECTORY_NAME_SIZE);
    if (strcmp(input, ".") == 0 || strcmp(input, "..") == 0) {
        output[0] = '.';
        if (input[1] == '.') {
            output[1] = '.';
        }
        return 1;
    }

    dot = strchr(input, '.');
    if (dot == NULL) {
        base_length = strlen(input);
        extension_length = 0;
    } else {
        if (strchr(dot + 1, '.') != NULL) {
            return 0;
        }
        base_length = (size_t)(dot - input);
        extension_length = strlen(dot + 1);
    }

    if (base_length == 0 || base_length > 8 || extension_length > 3) {
        return 0;
    }

    for (index = 0; index < base_length; index++) {
        if (!valid_name_character((unsigned char)input[index])) {
            return 0;
        }
        output[index] = (unsigned char)toupper((unsigned char)input[index]);
    }
    for (index = 0; index < extension_length; index++) {
        if (!valid_name_character((unsigned char)dot[index + 1])) {
            return 0;
        }
        output[8 + index] =
            (unsigned char)toupper((unsigned char)dot[index + 1]);
    }
    return 1;
}

int directory_find_entry(Fat32 *file_system, uint32_t directory_cluster,
                         const char *name, DirectoryEntry *entry)
{
    unsigned char short_name[DIRECTORY_NAME_SIZE];
    DirectoryEntry current;
    DirectoryIterator iterator;
    int result;

    //if it cannot be formatted into 8.3, it cannot exist in short-name FAT32
    if (!directory_make_short_name(name, short_name)) {
        return 0;
    }

    directory_iterator_init(&iterator, directory_cluster);
    while ((result = directory_iterator_next(file_system, &iterator,
                                              &current)) == 1) {
        if (directory_entry_is_visible(&current)
            && memcmp(current.name, short_name, DIRECTORY_NAME_SIZE) == 0) {
            *entry = current;
            return 1;
        }
    }

    return result;
}
