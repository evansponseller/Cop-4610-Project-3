#pragma once

#include "fat32.h"

#include <stdint.h>

//create an empty file in the given directory
int command_creat(Fat32 *file_system, uint32_t directory_cluster,
                  const char *file_name);

//create an empty directory in the given directory
int command_mkdir(Fat32 *file_system, uint32_t directory_cluster,
                  const char *directory_name);
