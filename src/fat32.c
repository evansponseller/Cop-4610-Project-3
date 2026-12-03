#include "fat32.h"

#include <inttypes.h>
#include <limits.h>
#include <string.h>

#define BOOT_SECTOR_SIZE 512
#define FAT32_ENTRY_SIZE 4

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

static int valid_bytes_per_sector(uint16_t bytes_per_sector)
{
    return bytes_per_sector == 512
           || bytes_per_sector == 1024
           || bytes_per_sector == 2048
           || bytes_per_sector == 4096;
}

static int valid_sectors_per_cluster(uint8_t sectors_per_cluster)
{
    return sectors_per_cluster != 0
           && (sectors_per_cluster & (sectors_per_cluster - 1)) == 0
           && sectors_per_cluster <= 128;
}

static int read_image_size(Fat32 *file_system)
{
    long size;

    //measure the image and reset the file position
    if (fseek(file_system->image, 0, SEEK_END) != 0) {
        return 0;
    }

    size = ftell(file_system->image);
    if (size < 0) {
        return 0;
    }

    file_system->image_size = (uint64_t)size;
    return fseek(file_system->image, 0, SEEK_SET) == 0;
}

static int calculate_geometry(Fat32 *file_system)
{
    uint64_t data_sectors;
    uint64_t fat_size;
    uint64_t root_directory_sectors;
    uint64_t total_sectors;
    uint64_t used_sectors;

    //calculate locations and counts from the boot sector
    total_sectors = file_system->total_sectors_16 != 0
                        ? file_system->total_sectors_16
                        : file_system->total_sectors_32;
    fat_size = file_system->fat_size_16 != 0
                   ? file_system->fat_size_16
                   : file_system->fat_size_32;

    root_directory_sectors =
        ((uint64_t)file_system->root_entry_count * 32
         + file_system->bytes_per_sector - 1)
        / file_system->bytes_per_sector;

    //skip the reserved region and every fat copy
    used_sectors = file_system->reserved_sector_count
                   + (uint64_t)file_system->number_of_fats * fat_size
                   + root_directory_sectors;
    if (total_sectors <= used_sectors) {
        return 0;
    }

    data_sectors = total_sectors - used_sectors;
    file_system->total_clusters =
        data_sectors / file_system->sectors_per_cluster;
    file_system->entries_per_fat =
        fat_size * file_system->bytes_per_sector / FAT32_ENTRY_SIZE;
    file_system->first_data_sector = used_sectors;
    file_system->cluster_size =
        (uint64_t)file_system->bytes_per_sector
        * file_system->sectors_per_cluster;
    return file_system->total_clusters != 0;
}

static int parse_boot_sector(Fat32 *file_system,
                             const unsigned char *boot_sector)
{
    //decode the boot sector without packed structs
    file_system->bytes_per_sector = read_u16_le(&boot_sector[11]);
    file_system->sectors_per_cluster = boot_sector[13];
    file_system->reserved_sector_count = read_u16_le(&boot_sector[14]);
    file_system->number_of_fats = boot_sector[16];
    file_system->root_entry_count = read_u16_le(&boot_sector[17]);
    file_system->total_sectors_16 = read_u16_le(&boot_sector[19]);
    file_system->fat_size_16 = read_u16_le(&boot_sector[22]);
    file_system->total_sectors_32 = read_u32_le(&boot_sector[32]);
    file_system->fat_size_32 = read_u32_le(&boot_sector[36]);
    file_system->root_cluster = read_u32_le(&boot_sector[44]);
    file_system->fs_info_sector = read_u16_le(&boot_sector[48]);
    file_system->backup_boot_sector = read_u16_le(&boot_sector[50]);

    if (boot_sector[510] != 0x55 || boot_sector[511] != 0xaa) {
        fprintf(stderr, "error invalid boot sector signature\n");
        return 0;
    }
    if (!valid_bytes_per_sector(file_system->bytes_per_sector)) {
        fprintf(stderr, "error invalid bytes per sector\n");
        return 0;
    }
    if (!valid_sectors_per_cluster(file_system->sectors_per_cluster)) {
        fprintf(stderr, "error invalid sectors per cluster\n");
        return 0;
    }
    if (file_system->reserved_sector_count == 0
        || file_system->number_of_fats == 0) {
        fprintf(stderr, "error invalid fat32 region sizes\n");
        return 0;
    }
    if (file_system->root_entry_count != 0
        || file_system->fat_size_16 != 0
        || file_system->fat_size_32 == 0
        || file_system->root_cluster < 2) {
        fprintf(stderr, "error image is not a valid fat32 volume\n");
        return 0;
    }
    if (file_system->total_sectors_16 == 0
        && file_system->total_sectors_32 == 0) {
        fprintf(stderr, "error image has no sectors\n");
        return 0;
    }
    if (!calculate_geometry(file_system)) {
        fprintf(stderr, "error invalid fat32 geometry\n");
        return 0;
    }
    return 1;
}

int fat32_open(Fat32 *file_system, const char *path)
{
    unsigned char boot_sector[BOOT_SECTOR_SIZE];

    //open the image for current and future commands
    memset(file_system, 0, sizeof(*file_system));
    file_system->image = fopen(path, "r+b");
    if (file_system->image == NULL) {
        fprintf(stderr, "error cannot open image %s\n", path);
        return 0;
    }

    if (!read_image_size(file_system)) {
        fprintf(stderr, "error cannot determine image size\n");
        fat32_close(file_system);
        return 0;
    }

    if (fread(boot_sector, 1, sizeof(boot_sector), file_system->image)
        != sizeof(boot_sector)) {
        fprintf(stderr, "error cannot read boot sector\n");
        fat32_close(file_system);
        return 0;
    }

    if (!parse_boot_sector(file_system, boot_sector)) {
        fat32_close(file_system);
        return 0;
    }

    if (fseek(file_system->image, 0, SEEK_SET) != 0) {
        fprintf(stderr, "error cannot reset image position\n");
        fat32_close(file_system);
        return 0;
    }
    return 1;
}

void fat32_close(Fat32 *file_system)
{
    if (file_system->image != NULL) {
        fclose(file_system->image);
        file_system->image = NULL;
    }
}

void fat32_print_info(const Fat32 *file_system)
{
    printf("position of root cluster (in cluster #): %" PRIu32 "\n",
           file_system->root_cluster);
    printf("bytes per sector: %" PRIu16 "\n",
           file_system->bytes_per_sector);
    printf("sectors per cluster: %" PRIu8 "\n",
           file_system->sectors_per_cluster);
    printf("total # of clusters in data region: %" PRIu64 "\n",
           file_system->total_clusters);
    printf("# of entries in one FAT: %" PRIu64 "\n",
           file_system->entries_per_fat);
    printf("size of image (in bytes): %" PRIu64 "\n",
           file_system->image_size);
}

int fat32_read_at(Fat32 *file_system, uint64_t offset,
                  void *buffer, size_t size)
{
    //read bytes from an absolute image offset
    if (offset > LONG_MAX) {
        return 0;
    }
    if (fseek(file_system->image, (long)offset, SEEK_SET) != 0) {
        return 0;
    }
    return fread(buffer, 1, size, file_system->image) == size;
}

int fat32_get_next_cluster(Fat32 *file_system, uint32_t cluster,
                           uint32_t *next_cluster)
{
    unsigned char entry[FAT32_ENTRY_SIZE];
    uint64_t fat_offset;

    //find the next cluster through the first fat
    if (!fat32_is_valid_cluster(file_system, cluster)) {
        return 0;
    }

    fat_offset = (uint64_t)file_system->reserved_sector_count
                 * file_system->bytes_per_sector
                 + (uint64_t)cluster * FAT32_ENTRY_SIZE;
    if (!fat32_read_at(file_system, fat_offset, entry, sizeof(entry))) {
        return 0;
    }

    //fat32 uses only the lower twenty eight bits
    *next_cluster = read_u32_le(entry) & 0x0fffffff;
    return 1;
}

int fat32_is_end_of_chain(uint32_t cluster)
{
    //recognize every valid fat32 end of chain marker
    return cluster >= 0x0ffffff8 && cluster <= 0x0fffffff;
}

int fat32_is_valid_cluster(const Fat32 *file_system, uint32_t cluster)
{
    //data cluster numbering begins at two
    return cluster >= 2
           && (uint64_t)cluster <= file_system->total_clusters + 1;
}

uint64_t fat32_cluster_offset(const Fat32 *file_system, uint32_t cluster)
{
    uint64_t sector;

    //convert a data cluster number to a byte offset
    sector = file_system->first_data_sector
             + (uint64_t)(cluster - 2)
               * file_system->sectors_per_cluster;
    return sector * file_system->bytes_per_sector;
}
