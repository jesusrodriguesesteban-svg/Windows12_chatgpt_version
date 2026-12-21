#ifndef W12_FAT32_H
#define W12_FAT32_H
#include <stdint.h>
#include "w12_disk.h"
typedef void (*w12_fat32_progress_fn)(uint8_t percent, const char *status);
void w12_fat32_set_progress_callback(w12_fat32_progress_fn callback);
void w12_fat32_set_write_progress(uint8_t start, uint8_t end, const char *status);
int w12_fat32_mount(const w12_ata_device_t *dev, uint32_t partition_lba);
void w12_fat32_unmount(void);
int w12_fat32_find_partition(const w12_ata_device_t *dev, uint32_t *partition_lba, uint32_t *partition_sectors);
int w12_fat32_format(const w12_ata_device_t *dev, uint32_t partition_lba, uint32_t partition_sectors);
int w12_fat32_mkdir(const char *path);
int w12_fat32_write_file(const char *path, const void *data, uint32_t size);
int w12_fat32_read_file(const char *path, void *data, uint32_t capacity, uint32_t *out_size);
int w12_fat32_exists(const char *path);
int w12_fat32_list(const char *path, char names[][13], uint8_t *attributes, int max_entries);
int w12_fat32_is_mounted(void);
uint32_t w12_fat32_free_clusters(void);
#endif
