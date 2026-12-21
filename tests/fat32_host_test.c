#include "w12_fat32.h"
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define TEST_SECTORS 140000U
static uint8_t *disk_image;
static w12_ata_device_t test_dev;

int w12_ata_read(const w12_ata_device_t *dev, uint64_t lba, uint16_t count, void *buffer) {
    if (dev != &test_dev || !buffer || lba >= dev->sectors || count > dev->sectors-lba) return 0;
    memcpy(buffer, disk_image + (size_t)lba*512U, (size_t)count*512U);
    return 1;
}
int w12_ata_write(const w12_ata_device_t *dev, uint64_t lba, uint16_t count, const void *buffer) {
    if (dev != &test_dev || !buffer || lba >= dev->sectors || count > dev->sectors-lba) return 0;
    memcpy(disk_image + (size_t)lba*512U, buffer, (size_t)count*512U);
    return 1;
}
int w12_ata_flush(const w12_ata_device_t *dev) { return dev == &test_dev; }

#define CHECK(expr, msg) do { if (!(expr)) { fprintf(stderr,"FAIL: %s\n",msg); return 1; } } while(0)

int main(void) {
    static const char kernel_data[]="KERNEL-ELF-TEST-IMAGE";
    static const char limine_data[]="LIMINE-BIOS-SYS-LFN-TEST";
    char readback[128]; uint32_t read_size=0, part=0, count=0;
    uint8_t mbr[512];

    disk_image=(uint8_t*)calloc(TEST_SECTORS,512U);
    CHECK(disk_image!=NULL,"allocate memory disk");
    memset(&test_dev,0,sizeof(test_dev));
    test_dev.present=1; test_dev.lba28=1; test_dev.lba48=1; test_dev.sectors=TEST_SECTORS;
    strcpy(test_dev.model,"HOST RAM DISK FAT32 TEST");

    CHECK(w12_fat32_format(&test_dev,2048,131072),"format FAT32 volume");
    CHECK(w12_fat32_is_mounted(),"volume mounted after format");
    CHECK(w12_ata_read(&test_dev,0,1,mbr),"read MBR");
    CHECK(mbr[510]==0x55 && mbr[511]==0xAA,"MBR signature");
    CHECK(mbr[450]==0x0C,"MBR FAT32 LBA partition type");
    CHECK(w12_fat32_find_partition(&test_dev,&part,&count),"locate FAT32 partition");
    CHECK(part==2048 && count==131072,"partition bounds");

    CHECK(w12_fat32_mkdir("/WINDOWS12"),"mkdir long WINDOWS12 dir");
    CHECK(w12_fat32_mkdir("/WINDOWS12/BOOT"),"mkdir BOOT dir");
    CHECK(w12_fat32_mkdir("/WINDOWS12/APPS"),"mkdir APPS dir");
    CHECK(w12_fat32_mkdir("/WINDOWS12/SITES"),"mkdir SITES dir");
    CHECK(w12_fat32_mkdir("/WINDOWS12/DOWNLOADS"),"mkdir long DOWNLOADS dir");

    CHECK(w12_fat32_write_file("/limine-bios.sys",limine_data,sizeof(limine_data)),"write long LIMINE-BIOS.SYS name");
    CHECK(w12_fat32_write_file("/WINDOWS12/BOOT/KERNEL.ELF",kernel_data,sizeof(kernel_data)),"write installed kernel");
    CHECK(w12_fat32_write_file("/WINDOWS12/SITES/HOME.W12","TITLE=Home\nHello\n",17),"write W12 page");

    memset(readback,0,sizeof(readback));
    CHECK(w12_fat32_read_file("/limine-bios.sys",readback,sizeof(readback),&read_size),"read long LIMINE-BIOS.SYS name");
    CHECK(read_size==sizeof(limine_data) && memcmp(readback,limine_data,read_size)==0,"compare long-name file contents");
    memset(readback,0,sizeof(readback));
    CHECK(w12_fat32_read_file("/WINDOWS12/BOOT/KERNEL.ELF",readback,sizeof(readback),&read_size),"read installed kernel");
    CHECK(read_size==sizeof(kernel_data) && memcmp(readback,kernel_data,read_size)==0,"compare kernel contents");
    CHECK(w12_fat32_exists("/WINDOWS12/DOWNLOADS"),"exists long directory");

    w12_fat32_unmount();
    CHECK(!w12_fat32_is_mounted(),"unmount volume");
    CHECK(w12_fat32_mount(&test_dev,2048),"remount volume");
    memset(readback,0,sizeof(readback));
    CHECK(w12_fat32_read_file("/WINDOWS12/SITES/HOME.W12",readback,sizeof(readback),&read_size),"read W12 page after remount");
    CHECK(read_size==17 && memcmp(readback,"TITLE=Home\nHello\n",17)==0,"persistent W12 page contents");

    free(disk_image);

    /* Exercise the restored Build 05 formatter on a 512 MiB RAM-backed disk.
       It keeps 1-sector clusters at this size and preserves free data sectors. */
    {
        const uint32_t large_total=1048576U;
        const uint32_t large_disk_sectors=large_total+2048U;
        const uint32_t marker_lba=2048U+50000U;
        uint8_t marker[512], after[512], bpb[512];
        unsigned j;
        disk_image=(uint8_t*)calloc(large_disk_sectors,512U);
        CHECK(disk_image!=NULL,"allocate lazy large virtual disk");
        test_dev.sectors=large_disk_sectors;
        for(j=0;j<512;j++) marker[j]=(uint8_t)(0xA5U^(j&0xFFU));
        memcpy(disk_image+(size_t)marker_lba*512U,marker,512U);
        CHECK(w12_fat32_format(&test_dev,2048,large_total),"format 512 MiB FAT32 volume");
        CHECK(w12_ata_read(&test_dev,2048+0,1,bpb),"read large FAT32 boot sector");
        CHECK(bpb[13]==1,"Build 05 formatter keeps 1-sector clusters at 512 MiB");
        CHECK(w12_ata_read(&test_dev,marker_lba,1,after),"read free data area marker");
        CHECK(memcmp(marker,after,512U)==0,"format does not wipe free data area");
        w12_fat32_unmount();
        free(disk_image);
    }

    printf("PASS: FAT32 format, MBR, VFAT long names, directories, files, remount persistence.\n");
    printf("PASS: Build 05 FAT32 geometry and free data area preservation.\n");
    return 0;
}
