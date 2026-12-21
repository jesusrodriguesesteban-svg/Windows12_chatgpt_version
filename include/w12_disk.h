#ifndef W12_DISK_H
#define W12_DISK_H
#include <stdint.h>
typedef struct {
    uint16_t io_base;
    uint16_t ctrl_base;
    uint8_t drive_select;
    uint8_t present;
    uint8_t lba28;
    uint8_t lba48;
    uint64_t sectors;
    char model[41];
} w12_ata_device_t;
int w12_ata_init(void);
int w12_ata_device_count(void);
const w12_ata_device_t *w12_ata_device(int index);
int w12_ata_read(const w12_ata_device_t *dev, uint64_t lba, uint16_t count, void *buffer);
int w12_ata_write(const w12_ata_device_t *dev, uint64_t lba, uint16_t count, const void *buffer);
int w12_ata_flush(const w12_ata_device_t *dev);
#endif
