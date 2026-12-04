#pragma once

#include <stdint.h>
#include <stddef.h>
#include <stdio.h>

#define FAT32_END_OF_CHAIN 0x0fffffff
#define FAT32_FREE_CLUSTER 0x00000000

typedef struct {
    FILE *image;
    //values read from the boot sector
    uint16_t bytes_per_sector;
    uint8_t sectors_per_cluster;
    uint16_t reserved_sector_count;
    uint8_t number_of_fats;
    uint16_t root_entry_count;
    uint16_t total_sectors_16;
    uint16_t fat_size_16;
    uint32_t total_sectors_32;
    uint32_t fat_size_32;
    uint32_t root_cluster;
    uint16_t fs_info_sector;
    uint16_t backup_boot_sector;
    //values calculated while mounting the image
    uint64_t total_clusters;
    uint64_t entries_per_fat;
    uint64_t image_size;
    uint64_t first_data_sector;
    uint64_t cluster_size;
} Fat32;

int fat32_open(Fat32 *file_system, const char *path);
void fat32_close(Fat32 *file_system);
void fat32_print_info(const Fat32 *file_system);
int fat32_read_at(Fat32 *file_system, uint64_t offset,
                  void *buffer, size_t size);
int fat32_get_next_cluster(Fat32 *file_system, uint32_t cluster,
                           uint32_t *next_cluster);
int fat32_is_end_of_chain(uint32_t cluster);
int fat32_is_valid_cluster(const Fat32 *file_system, uint32_t cluster);
uint64_t fat32_cluster_offset(const Fat32 *file_system, uint32_t cluster);
int fat32_write_at(Fat32 *file_system, uint64_t offset,
                   const void *buffer, size_t size);
int fat32_set_fat_entry(Fat32 *file_system, uint32_t cluster,
                        uint32_t value);
int fat32_find_free_cluster(Fat32 *file_system, uint32_t *cluster);
int fat32_clear_cluster(Fat32 *file_system, uint32_t cluster);
int fat32_allocate_cluster(Fat32 *file_system, uint32_t *cluster);
int fat32_free_cluster_chain(Fat32 *file_system, uint32_t first_cluster);
