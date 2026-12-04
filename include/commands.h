#pragma once

#include "fat32.h"
#include "open_files.h"

#include <stdint.h>

//create an empty file in the given directory
int command_creat(Fat32 *file_system, uint32_t directory_cluster,
                  const char *file_name);

//create an empty directory in the given directory
int command_mkdir(Fat32 *file_system, uint32_t directory_cluster,
                  const char *directory_name);

//delete a closed file and release its clusters
int command_rm(Fat32 *file_system, const OpenFileTable *open_files,
               uint32_t directory_cluster, const char *file_name);

//delete an empty directory and release its clusters
int command_rmdir(Fat32 *file_system, const OpenFileTable *open_files,
                  uint32_t directory_cluster, const char *directory_name);

//rename an entry or move it into a directory
int command_mv(Fat32 *file_system, const OpenFileTable *open_files,
               uint32_t directory_cluster, const char *source_name,
               const char *destination_name);

//write a quoted string to an open file
int command_write(Fat32 *file_system, OpenFileTable *open_files,
                  uint32_t directory_cluster, const char *file_name,
                  const char *quoted_text);
