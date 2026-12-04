#include "commands.h"

#include "directory.h"

#include <stdio.h>
#include <string.h>

static int validate_new_name(Fat32 *file_system, uint32_t directory_cluster,
                             const char *name,
                             unsigned char short_name[DIRECTORY_NAME_SIZE])
{
    DirectoryEntry existing;
    int result;

    //reject names that cannot be stored or already exist
    if (strcmp(name, ".") == 0 || strcmp(name, "..") == 0
        || !directory_make_short_name(name, short_name)) {
        fprintf(stderr, "error invalid name %s\n", name);
        return 0;
    }

    result = directory_find_entry(file_system, directory_cluster, name,
                                  &existing);
    if (result < 0) {
        fprintf(stderr, "error cannot search current directory\n");
        return 0;
    }
    if (result == 1) {
        fprintf(stderr, "error %s already exists\n", name);
        return 0;
    }
    return 1;
}

int command_creat(Fat32 *file_system, uint32_t directory_cluster,
                  const char *file_name)
{
    unsigned char short_name[DIRECTORY_NAME_SIZE];
    uint64_t slot_offset;

    if (!validate_new_name(file_system, directory_cluster, file_name,
                           short_name)) {
        return 0;
    }
    if (!directory_find_free_slot(file_system, directory_cluster,
                                  &slot_offset)) {
        return 0;
    }

    //an empty file owns no data cluster until its first write
    return directory_write_entry(file_system, slot_offset, short_name,
                                 ATTR_ARCHIVE, 0, 0);
}

static int write_dot_entries(Fat32 *file_system, uint32_t new_cluster,
                             uint32_t parent_cluster)
{
    unsigned char dot_name[DIRECTORY_NAME_SIZE];
    unsigned char dot_dot_name[DIRECTORY_NAME_SIZE];
    uint64_t cluster_offset;

    directory_make_short_name(".", dot_name);
    directory_make_short_name("..", dot_dot_name);

    //fat32 stores the root as cluster zero in a dot dot entry
    if (parent_cluster == file_system->root_cluster) {
        parent_cluster = 0;
    }

    cluster_offset = fat32_cluster_offset(file_system, new_cluster);
    return directory_write_entry(file_system, cluster_offset, dot_name,
                                 ATTR_DIRECTORY, new_cluster, 0)
           && directory_write_entry(file_system, cluster_offset + 32,
                                    dot_dot_name, ATTR_DIRECTORY,
                                    parent_cluster, 0);
}

int command_mkdir(Fat32 *file_system, uint32_t directory_cluster,
                  const char *directory_name)
{
    unsigned char short_name[DIRECTORY_NAME_SIZE];
    uint64_t slot_offset;
    uint32_t new_cluster;

    if (!validate_new_name(file_system, directory_cluster, directory_name,
                           short_name)) {
        return 0;
    }

    //reserve the parent slot first so a full parent can grow
    if (!directory_find_free_slot(file_system, directory_cluster,
                                  &slot_offset)) {
        return 0;
    }
    if (!fat32_allocate_cluster(file_system, &new_cluster)) {
        return 0;
    }

    //roll back the allocation if the directory cannot be finished
    if (!write_dot_entries(file_system, new_cluster, directory_cluster)
        || !directory_write_entry(file_system, slot_offset, short_name,
                                  ATTR_DIRECTORY, new_cluster, 0)) {
        fat32_free_cluster_chain(file_system, new_cluster);
        return 0;
    }
    return 1;
}
