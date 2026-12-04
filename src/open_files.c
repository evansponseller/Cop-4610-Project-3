#include "open_files.h"

#include "directory.h"

#include <inttypes.h>
#include <limits.h>
#include <stdio.h>
#include <string.h>

#define ATTR_DIRECTORY 0x10
#define READ_BUFFER_SIZE 4096

static int find_open_file(const OpenFileTable *table,
                          uint32_t parent_cluster, const char *name)
{
    size_t index;

    //search the open-file table for a matching file in the given directory
    for (index = 0; index < OPEN_FILE_LIMIT; index++) {
        if (table->files[index].used
            && table->files[index].parent_cluster == parent_cluster
            && strcmp(table->files[index].name, name) == 0) {
            return (int)index;
        }
    }
    return -1;
}

static int find_directory_file(Fat32 *file_system,
                               uint32_t parent_cluster, const char *name,
                               DirectoryEntry *entry)
{
    int result;

    //lookup the file directory entry and verify it is not a directory
    result = directory_find_entry(file_system, parent_cluster, name, entry);
    if (result == -2) {
        fprintf(stderr, "error invalid file name %s\n", name);
        return 0;
    }
    if (result < 0) {
        fprintf(stderr, "error cannot search current directory\n");
        return 0;
    }
    if (result == 0) {
        fprintf(stderr, "error file %s does not exist\n", name);
        return 0;
    }
    if ((entry->attributes & ATTR_DIRECTORY) != 0) {
        fprintf(stderr, "error %s is a directory\n", name);
        return 0;
    }
    return 1;
}

static int parse_flags(const char *flags, int *can_read, int *can_write)
{
    //parse and validate read and write flag combinations
    if (strcmp(flags, "-r") == 0) {
        *can_read = 1;
        *can_write = 0;
        return 1;
    }
    if (strcmp(flags, "-w") == 0) {
        *can_read = 0;
        *can_write = 1;
        return 1;
    }
    if (strcmp(flags, "-rw") == 0 || strcmp(flags, "-wr") == 0) {
        *can_read = 1;
        *can_write = 1;
        return 1;
    }
    return 0;
}

static void mode_string(const OpenFile *file, char output[3])
{
    //format open file permissions for lsof listing
    if (file->can_read && file->can_write) {
        strcpy(output, "rw");
    } else if (file->can_read) {
        strcpy(output, "r");
    } else {
        strcpy(output, "w");
    }
}

void open_files_init(OpenFileTable *table)
{
    //zero out the open-file table
    memset(table, 0, sizeof(*table));
}

int open_file_open(Fat32 *file_system, OpenFileTable *table,
                   uint32_t parent_cluster, const char *name,
                   const char *path, const char *flags)
{
    DirectoryEntry entry;
    OpenFile *file;
    char printable_name[DIRECTORY_PRINT_NAME_SIZE];
    size_t index;
    int can_read;
    int can_write;

    //validate access mode flags
    if (!parse_flags(flags, &can_read, &can_write)) {
        fprintf(stderr, "error invalid open mode %s\n", flags);
        return 0;
    }
    //ensure the file exists in the directory
    if (!find_directory_file(file_system, parent_cluster, name, &entry)) {
        return 0;
    }
    directory_format_name(&entry, printable_name);
    //check if the file is already open in this directory
    if (find_open_file(table, parent_cluster, printable_name) >= 0) {
        fprintf(stderr, "error file %s is already open\n", printable_name);
        return 0;
    }

    //find the first available descriptor slot
    for (index = 0; index < OPEN_FILE_LIMIT; index++) {
        if (!table->files[index].used) {
            break;
        }
    }
    if (index == OPEN_FILE_LIMIT) {
        fprintf(stderr, "error open-file table is full\n");
        return 0;
    }
    if (strlen(path) >= OPEN_FILE_PATH_SIZE) {
        fprintf(stderr, "error file path is too long\n");
        return 0;
    }
    if (entry.image_offset > LONG_MAX) {
        fprintf(stderr, "error directory entry offset is too large\n");
        return 0;
    }

    //initialize the opened file record
    file = &table->files[index];
    memset(file, 0, sizeof(*file));
    file->used = 1;
    strcpy(file->name, printable_name);
    strcpy(file->path, path);
    file->parent_cluster = parent_cluster;
    file->directory_entry_offset = (long)entry.image_offset;
    file->offset = 0;
    file->can_read = can_read;
    file->can_write = can_write;
    return 1;
}

int open_file_close(Fat32 *file_system, OpenFileTable *table,
                    uint32_t parent_cluster, const char *name)
{
    DirectoryEntry entry;
    char printable_name[DIRECTORY_PRINT_NAME_SIZE];
    int index;

    //verify the file exists before closing
    if (!find_directory_file(file_system, parent_cluster, name, &entry)) {
        return 0;
    }
    directory_format_name(&entry, printable_name);
    index = find_open_file(table, parent_cluster, printable_name);
    if (index < 0) {
        fprintf(stderr, "error file %s is not open\n", printable_name);
        return 0;
    }

    //release the descriptor slot
    memset(&table->files[index], 0, sizeof(table->files[index]));
    return 1;
}

void open_file_list(const OpenFileTable *table)
{
    size_t index;
    int found;
    char mode[3];

    //print column headers for active descriptors
    found = 0;
    printf("%-8s %-16s %-8s %-12s %s\n",
           "Index", "Name", "Mode", "Offset", "Path");

    //display each allocated file entry
    for (index = 0; index < OPEN_FILE_LIMIT; index++) {
        if (table->files[index].used) {
            found = 1;
            mode_string(&table->files[index], mode);
            printf("%-8zu %-16s %-8s %-12" PRIu32 " %s\n",
                   index, table->files[index].name, mode,
                   table->files[index].offset, table->files[index].path);
        }
    }

    if (!found) {
        printf("no files are currently open\n");
    }
}

int open_file_seek(Fat32 *file_system, OpenFileTable *table,
                   uint32_t parent_cluster, const char *name,
                   uint32_t offset)
{
    DirectoryEntry entry;
    char printable_name[DIRECTORY_PRINT_NAME_SIZE];
    int index;

    //ensure the file exists and is currently open
    if (!find_directory_file(file_system, parent_cluster, name, &entry)) {
        return 0;
    }
    directory_format_name(&entry, printable_name);
    index = find_open_file(table, parent_cluster, printable_name);
    if (index < 0) {
        fprintf(stderr, "error file %s is not open\n", printable_name);
        return 0;
    }
    //disallow seeking past the end of the file
    if (offset > entry.file_size) {
        fprintf(stderr, "error offset exceeds file size\n");
        return 0;
    }

    //store the updated read/write position
    table->files[index].offset = offset;
    return 1;
}

static int read_file_data(Fat32 *file_system, const DirectoryEntry *entry,
                          uint64_t offset, uint64_t amount)
{
    unsigned char buffer[READ_BUFFER_SIZE];
    uint32_t cluster;
    uint32_t next_cluster;
    uint64_t cluster_index;
    uint64_t offset_in_cluster;
    uint64_t chunk;
    uint64_t visited;

    //succeed immediately if no bytes are requested or file is empty
    if (amount == 0 || entry->file_size == 0) {
        return 1;
    }
    //validate cluster bounds for non-empty files
    if (!fat32_is_valid_cluster(file_system, entry->first_cluster)) {
        fprintf(stderr, "error file has an invalid first cluster\n");
        return 0;
    }

    cluster = entry->first_cluster;
    cluster_index = offset / file_system->cluster_size;
    offset_in_cluster = offset % file_system->cluster_size;
    visited = 1;

    //traverse the cluster chain to reach the requested offset
    while (cluster_index > 0) {
        if (!fat32_get_next_cluster(file_system, cluster, &next_cluster)) {
            fprintf(stderr, "error cannot read file cluster chain\n");
            return 0;
        }
        if (fat32_is_end_of_chain(next_cluster)
            || !fat32_is_valid_cluster(file_system, next_cluster)
            || visited >= file_system->total_clusters) {
            fprintf(stderr, "error file cluster chain is incomplete or invalid\n");
            return 0;
        }
        cluster = next_cluster;
        cluster_index--;
        visited++;
    }

    //read and print file data across cluster boundaries
    while (amount > 0) {
        uint64_t available;
        size_t read_size;

        available = file_system->cluster_size - offset_in_cluster;
        chunk = amount < available ? amount : available;
        while (chunk > 0) {
            read_size = chunk > sizeof(buffer) ? sizeof(buffer) : (size_t)chunk;
            if (!fat32_read_at(file_system,
                               fat32_cluster_offset(file_system, cluster)
                                   + offset_in_cluster,
                               buffer, read_size)) {
                fprintf(stderr, "error cannot read file data\n");
                return 0;
            }
            if (fwrite(buffer, 1, read_size, stdout) != read_size) {
                fprintf(stderr, "error cannot write file data to terminal\n");
                return 0;
            }
            offset_in_cluster += read_size;
            amount -= read_size;
            chunk -= read_size;
        }
        if (amount > 0) {
            //advance to the next cluster in the chain
            if (!fat32_get_next_cluster(file_system, cluster, &next_cluster)) {
                fprintf(stderr, "error cannot read file cluster chain\n");
                return 0;
            }
            if (fat32_is_end_of_chain(next_cluster)
                || !fat32_is_valid_cluster(file_system, next_cluster)
                || visited >= file_system->total_clusters) {
                fprintf(stderr, "error file cluster chain ended before file size\n");
                return 0;
            }
            cluster = next_cluster;
            offset_in_cluster = 0;
            visited++;
        }
    }
    return 1;
}

int open_file_read(Fat32 *file_system, OpenFileTable *table,
                   uint32_t parent_cluster, const char *name,
                   uint64_t size)
{
    DirectoryEntry entry;
    char printable_name[DIRECTORY_PRINT_NAME_SIZE];
    OpenFile *file;
    uint64_t available;
    uint64_t amount;
    int index;

    //locate the file in the directory
    if (!find_directory_file(file_system, parent_cluster, name, &entry)) {
        return 0;
    }
    directory_format_name(&entry, printable_name);
    index = find_open_file(table, parent_cluster, printable_name);
    if (index < 0) {
        fprintf(stderr, "error file %s is not open\n", printable_name);
        return 0;
    }
    file = &table->files[index];
    //ensure the file was opened with read permission
    if (!file->can_read) {
        fprintf(stderr, "error file %s is not open for reading\n",
                printable_name);
        return 0;
    }
    if (file->offset > entry.file_size) {
        fprintf(stderr, "error file offset exceeds file size\n");
        return 0;
    }

    //clamp the requested read size to the remaining file bytes
    available = (uint64_t)entry.file_size - file->offset;
    amount = size < available ? size : available;
    if (!read_file_data(file_system, &entry, file->offset, amount)) {
        putchar('\n');
        return 0;
    }
    //advance the file offset by the number of bytes read
    file->offset += (uint32_t)amount;
    putchar('\n');
    return 1;
}

int open_file_is_open(const OpenFileTable *table, uint32_t parent_cluster,
                      const char *name)
{
    return find_open_file(table, parent_cluster, name) >= 0;
}

int open_file_in_directory(const OpenFileTable *table,
                           uint32_t directory_cluster)
{
    size_t index;

    for (index = 0; index < OPEN_FILE_LIMIT; index++) {
        if (table->files[index].used
            && table->files[index].parent_cluster == directory_cluster) {
            return 1;
        }
    }
    return 0;
}

static void undo_extension(Fat32 *file_system, uint32_t *first_cluster,
                           uint32_t original_first, uint32_t original_last,
                           uint32_t first_new)
{
    //release clusters added by a write that could not finish
    if (original_first == 0) {
        if (*first_cluster != 0) {
            fat32_free_cluster_chain(file_system, *first_cluster);
        }
        *first_cluster = 0;
        return;
    }
    if (first_new != 0) {
        fat32_set_fat_entry(file_system, original_last, FAT32_END_OF_CHAIN);
        fat32_free_cluster_chain(file_system, first_new);
    }
}

static int extend_chain(Fat32 *file_system, uint32_t *first_cluster,
                        uint64_t clusters_needed)
{
    uint32_t original_first;
    uint32_t original_last;
    uint32_t first_new;
    uint32_t cluster;
    uint32_t next_cluster;
    uint64_t count;

    //give an empty file its first cluster
    original_first = *first_cluster;
    original_last = 0;
    first_new = 0;
    if (*first_cluster == 0) {
        if (!fat32_allocate_cluster(file_system, first_cluster)) {
            return 0;
        }
    }

    //follow the chain and append clusters until it is long enough
    cluster = *first_cluster;
    for (count = 1; count < clusters_needed; count++) {
        if (!fat32_get_next_cluster(file_system, cluster, &next_cluster)) {
            fprintf(stderr, "error cannot read file cluster chain\n");
            undo_extension(file_system, first_cluster, original_first,
                           original_last, first_new);
            return 0;
        }
        if (fat32_is_end_of_chain(next_cluster)) {
            if (!fat32_allocate_cluster(file_system, &next_cluster)
                || !fat32_set_fat_entry(file_system, cluster,
                                        next_cluster)) {
                undo_extension(file_system, first_cluster, original_first,
                               original_last, first_new);
                return 0;
            }
            if (first_new == 0) {
                original_last = cluster;
                first_new = next_cluster;
            }
        } else if (!fat32_is_valid_cluster(file_system, next_cluster)) {
            fprintf(stderr, "error file has an invalid cluster chain\n");
            undo_extension(file_system, first_cluster, original_first,
                           original_last, first_new);
            return 0;
        }
        cluster = next_cluster;
    }
    return 1;
}

static int write_file_data(Fat32 *file_system, uint32_t first_cluster,
                           uint64_t offset, const char *data, size_t length)
{
    uint32_t cluster;
    uint64_t cluster_index;
    uint64_t offset_in_cluster;
    uint64_t chunk;

    //walk to the cluster holding the starting offset
    cluster = first_cluster;
    for (cluster_index = offset / file_system->cluster_size;
         cluster_index > 0; cluster_index--) {
        if (!fat32_get_next_cluster(file_system, cluster, &cluster)) {
            return 0;
        }
    }

    //write one cluster sized piece at a time
    offset_in_cluster = offset % file_system->cluster_size;
    while (length > 0) {
        chunk = file_system->cluster_size - offset_in_cluster;
        if (chunk > length) {
            chunk = length;
        }
        if (!fat32_write_at(file_system,
                            fat32_cluster_offset(file_system, cluster)
                                + offset_in_cluster,
                            data, (size_t)chunk)) {
            return 0;
        }
        data += chunk;
        length -= (size_t)chunk;
        offset_in_cluster = 0;
        if (length > 0
            && !fat32_get_next_cluster(file_system, cluster, &cluster)) {
            return 0;
        }
    }
    return 1;
}

int open_file_write(Fat32 *file_system, OpenFileTable *table,
                    uint32_t parent_cluster, const char *name,
                    const char *data, size_t length)
{
    DirectoryEntry entry;
    char printable_name[DIRECTORY_PRINT_NAME_SIZE];
    OpenFile *file;
    uint64_t end_offset;
    uint64_t clusters_needed;
    uint32_t first_cluster;
    uint32_t new_size;
    int index;

    //locate the file and check write permission
    if (!find_directory_file(file_system, parent_cluster, name, &entry)) {
        return 0;
    }
    directory_format_name(&entry, printable_name);
    index = find_open_file(table, parent_cluster, printable_name);
    if (index < 0) {
        fprintf(stderr, "error file %s is not open\n", printable_name);
        return 0;
    }
    file = &table->files[index];
    if (!file->can_write) {
        fprintf(stderr, "error file %s is not open for writing\n",
                printable_name);
        return 0;
    }
    if (length == 0) {
        return 1;
    }
    end_offset = (uint64_t)file->offset + length;
    if (end_offset > UINT32_MAX) {
        fprintf(stderr, "error write would exceed the maximum file size\n");
        return 0;
    }

    //make sure the cluster chain can hold every written byte
    first_cluster = entry.first_cluster;
    clusters_needed = (end_offset + file_system->cluster_size - 1)
                      / file_system->cluster_size;
    if (!extend_chain(file_system, &first_cluster, clusters_needed)) {
        return 0;
    }
    if (!write_file_data(file_system, first_cluster, file->offset, data,
                         length)) {
        fprintf(stderr, "error cannot write file data\n");
        return 0;
    }

    //grow the recorded size only when writing past the end
    new_size = entry.file_size;
    if (end_offset > new_size) {
        new_size = (uint32_t)end_offset;
    }
    if (!directory_update_file(file_system, entry.image_offset,
                               first_cluster, new_size)) {
        return 0;
    }
    file->offset = (uint32_t)end_offset;
    return 1;
}
