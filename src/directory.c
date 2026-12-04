#include "directory.h"

#include <ctype.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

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

static void write_u16_le(unsigned char *bytes, uint16_t value)
{
    //encode a two byte little endian value
    bytes[0] = (unsigned char)(value & 0xff);
    bytes[1] = (unsigned char)((value >> 8) & 0xff);
}

static void write_u32_le(unsigned char *bytes, uint32_t value)
{
    //encode a four byte little endian value
    write_u16_le(bytes, (uint16_t)(value & 0xffff));
    write_u16_le(&bytes[2], (uint16_t)(value >> 16));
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

static int find_slot_in_chain(Fat32 *file_system, uint32_t directory_cluster,
                              uint64_t *slot_offset, uint32_t *last_cluster)
{
    unsigned char first_byte;
    uint64_t clusters_visited;
    uint64_t offset;
    uint64_t position;
    uint32_t cluster;
    uint32_t next_cluster;

    //scan every entry for a free or deleted slot
    cluster = directory_cluster;
    clusters_visited = 0;
    while (fat32_is_valid_cluster(file_system, cluster)) {
        offset = fat32_cluster_offset(file_system, cluster);
        for (position = 0; position < file_system->cluster_size;
             position += DIRECTORY_ENTRY_SIZE) {
            if (!fat32_read_at(file_system, offset + position,
                               &first_byte, 1)) {
                return -1;
            }
            if (first_byte == FREE_ENTRY || first_byte == DELETED_ENTRY) {
                *slot_offset = offset + position;
                return 1;
            }
        }

        *last_cluster = cluster;
        clusters_visited++;
        if (clusters_visited >= file_system->total_clusters
            || !fat32_get_next_cluster(file_system, cluster,
                                       &next_cluster)) {
            return -1;
        }
        if (fat32_is_end_of_chain(next_cluster)) {
            return 0;
        }
        cluster = next_cluster;
    }
    return -1;
}

int directory_find_free_slot(Fat32 *file_system, uint32_t directory_cluster,
                             uint64_t *slot_offset)
{
    uint32_t last_cluster;
    uint32_t new_cluster;
    int result;

    result = find_slot_in_chain(file_system, directory_cluster,
                                slot_offset, &last_cluster);
    if (result < 0) {
        fprintf(stderr, "error cannot read directory cluster chain\n");
        return 0;
    }
    if (result == 1) {
        return 1;
    }

    //extend a full directory with one zeroed cluster
    if (!fat32_allocate_cluster(file_system, &new_cluster)) {
        return 0;
    }
    if (!fat32_set_fat_entry(file_system, last_cluster, new_cluster)) {
        fprintf(stderr, "error cannot extend directory\n");
        fat32_free_cluster_chain(file_system, new_cluster);
        return 0;
    }
    *slot_offset = fat32_cluster_offset(file_system, new_cluster);
    return 1;
}

static void current_fat_time(uint16_t *fat_date, uint16_t *fat_time)
{
    time_t now;
    struct tm *local;

    //pack the local time into fat date and time fields
    now = time(NULL);
    local = localtime(&now);
    if (local == NULL || local->tm_year < 80) {
        *fat_date = (uint16_t)((1 << 5) | 1);
        *fat_time = 0;
        return;
    }
    *fat_date = (uint16_t)(((local->tm_year - 80) << 9)
                           | ((local->tm_mon + 1) << 5)
                           | local->tm_mday);
    *fat_time = (uint16_t)((local->tm_hour << 11)
                           | (local->tm_min << 5)
                           | (local->tm_sec / 2));
}

int directory_write_entry(Fat32 *file_system, uint64_t slot_offset,
                          const unsigned char name[DIRECTORY_NAME_SIZE],
                          uint8_t attributes, uint32_t first_cluster,
                          uint32_t file_size)
{
    unsigned char raw[DIRECTORY_ENTRY_SIZE];
    uint16_t fat_date;
    uint16_t fat_time;

    //build a complete short name entry before writing it
    memset(raw, 0, sizeof(raw));
    memcpy(raw, name, DIRECTORY_NAME_SIZE);
    raw[11] = attributes;
    current_fat_time(&fat_date, &fat_time);
    write_u16_le(&raw[14], fat_time);
    write_u16_le(&raw[16], fat_date);
    write_u16_le(&raw[18], fat_date);
    write_u16_le(&raw[20], (uint16_t)(first_cluster >> 16));
    write_u16_le(&raw[22], fat_time);
    write_u16_le(&raw[24], fat_date);
    write_u16_le(&raw[26], (uint16_t)(first_cluster & 0xffff));
    write_u32_le(&raw[28], file_size);

    if (!fat32_write_at(file_system, slot_offset, raw, sizeof(raw))) {
        fprintf(stderr, "error cannot write directory entry\n");
        return 0;
    }
    return 1;
}

#define MAX_LONG_NAME_ENTRIES 20

static int mark_deleted(Fat32 *file_system, uint64_t offset)
{
    unsigned char marker = DELETED_ENTRY;

    return fat32_write_at(file_system, offset, &marker, 1);
}

static int delete_long_name(Fat32 *file_system, uint32_t directory_cluster,
                            uint64_t entry_offset)
{
    uint64_t long_name_offsets[MAX_LONG_NAME_ENTRIES];
    size_t long_name_count;
    size_t index;
    DirectoryEntry entry;
    DirectoryIterator iterator;
    int result;

    //remember the long name entries directly before each short entry
    long_name_count = 0;
    directory_iterator_init(&iterator, directory_cluster);
    while ((result = directory_iterator_next(file_system, &iterator,
                                              &entry)) == 1) {
        if (entry.image_offset == entry_offset) {
            break;
        }
        if (entry.name[0] != DELETED_ENTRY
            && entry.attributes == ATTR_LONG_NAME
            && long_name_count < MAX_LONG_NAME_ENTRIES) {
            long_name_offsets[long_name_count++] = entry.image_offset;
        } else {
            long_name_count = 0;
        }
    }
    if (result != 1) {
        fprintf(stderr, "error cannot locate directory entry\n");
        return 0;
    }

    //the long name parts no longer match the short entry
    for (index = 0; index < long_name_count; index++) {
        mark_deleted(file_system, long_name_offsets[index]);
    }
    return 1;
}

int directory_delete_entry(Fat32 *file_system, uint32_t directory_cluster,
                           uint64_t entry_offset)
{
    if (!delete_long_name(file_system, directory_cluster, entry_offset)
        || !mark_deleted(file_system, entry_offset)) {
        fprintf(stderr, "error cannot delete directory entry\n");
        return 0;
    }
    return 1;
}

static void set_first_cluster(unsigned char raw[DIRECTORY_ENTRY_SIZE],
                              uint32_t cluster)
{
    write_u16_le(&raw[20], (uint16_t)(cluster >> 16));
    write_u16_le(&raw[26], (uint16_t)(cluster & 0xffff));
}

int directory_update_file(Fat32 *file_system, uint64_t entry_offset,
                          uint32_t first_cluster, uint32_t file_size)
{
    unsigned char raw[DIRECTORY_ENTRY_SIZE];
    uint16_t fat_date;
    uint16_t fat_time;

    //record new file data in its existing directory entry
    if (!fat32_read_at(file_system, entry_offset, raw, sizeof(raw))) {
        fprintf(stderr, "error cannot read directory entry\n");
        return 0;
    }
    raw[11] |= ATTR_ARCHIVE;
    current_fat_time(&fat_date, &fat_time);
    write_u16_le(&raw[18], fat_date);
    write_u16_le(&raw[22], fat_time);
    write_u16_le(&raw[24], fat_date);
    set_first_cluster(raw, first_cluster);
    write_u32_le(&raw[28], file_size);

    if (!fat32_write_at(file_system, entry_offset, raw, sizeof(raw))) {
        fprintf(stderr, "error cannot write directory entry\n");
        return 0;
    }
    return 1;
}

int directory_rename_entry(Fat32 *file_system, uint32_t directory_cluster,
                           uint64_t entry_offset,
                           const unsigned char name[DIRECTORY_NAME_SIZE])
{
    //drop the old long name and store the new short name
    if (!delete_long_name(file_system, directory_cluster, entry_offset)
        || !fat32_write_at(file_system, entry_offset, name,
                           DIRECTORY_NAME_SIZE)) {
        fprintf(stderr, "error cannot rename directory entry\n");
        return 0;
    }
    return 1;
}

int directory_move_entry(Fat32 *file_system, uint32_t source_directory,
                         uint64_t entry_offset,
                         uint32_t destination_directory)
{
    unsigned char raw[DIRECTORY_ENTRY_SIZE];
    uint64_t slot_offset;

    if (!fat32_read_at(file_system, entry_offset, raw, sizeof(raw))) {
        fprintf(stderr, "error cannot read directory entry\n");
        return 0;
    }
    if (!directory_find_free_slot(file_system, destination_directory,
                                  &slot_offset)) {
        return 0;
    }

    //copy before deleting so a failure never loses the entry
    if (!fat32_write_at(file_system, slot_offset, raw, sizeof(raw))) {
        fprintf(stderr, "error cannot write directory entry\n");
        return 0;
    }
    return directory_delete_entry(file_system, source_directory,
                                  entry_offset);
}

int directory_set_parent(Fat32 *file_system, uint32_t directory_cluster,
                         uint32_t parent_cluster)
{
    unsigned char raw[DIRECTORY_ENTRY_SIZE];
    uint64_t dot_dot_offset;

    //the dot dot entry is the second entry of a directory
    dot_dot_offset = fat32_cluster_offset(file_system, directory_cluster)
                     + DIRECTORY_ENTRY_SIZE;
    if (!fat32_read_at(file_system, dot_dot_offset, raw, sizeof(raw))) {
        fprintf(stderr, "error cannot read parent entry\n");
        return 0;
    }
    if (raw[0] != '.' || raw[1] != '.') {
        return 1;
    }

    //fat32 stores the root as cluster zero in a dot dot entry
    if (parent_cluster == file_system->root_cluster) {
        parent_cluster = 0;
    }
    set_first_cluster(raw, parent_cluster);
    if (!fat32_write_at(file_system, dot_dot_offset, raw, sizeof(raw))) {
        fprintf(stderr, "error cannot update parent entry\n");
        return 0;
    }
    return 1;
}
