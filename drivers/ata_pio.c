#include "w12_disk.h"
#include <stddef.h>

#define ATA_SR_ERR  0x01
#define ATA_SR_DRQ  0x08
#define ATA_SR_DF   0x20
#define ATA_SR_BSY  0x80
#define ATA_CMD_IDENTIFY       0xEC
#define ATA_CMD_READ_PIO       0x20
#define ATA_CMD_WRITE_PIO      0x30
#define ATA_CMD_READ_PIO_EXT   0x24
#define ATA_CMD_WRITE_PIO_EXT  0x34
#define ATA_CMD_FLUSH          0xE7
#define ATA_CMD_FLUSH_EXT      0xEA

static w12_ata_device_t devices[4];
static int device_count;

static inline uint8_t inb(uint16_t p) {
    uint8_t v; __asm__ volatile("inb %1,%0":"=a"(v):"Nd"(p)); return v;
}
static inline uint16_t inw(uint16_t p) {
    uint16_t v; __asm__ volatile("inw %1,%0":"=a"(v):"Nd"(p)); return v;
}
static inline void outb(uint16_t p,uint8_t v) {
    __asm__ volatile("outb %0,%1"::"a"(v),"Nd"(p));
}
static inline void outw(uint16_t p,uint16_t v) {
    __asm__ volatile("outw %0,%1"::"a"(v),"Nd"(p));
}
static void io_delay(void) {
    (void)inb(0x80); (void)inb(0x80); (void)inb(0x80); (void)inb(0x80);
}
static uint8_t ata_status(uint16_t base) { return inb((uint16_t)(base+7)); }

/* All waits are bounded: a missing or failed device must never hang the kernel. */
static int wait_not_busy(uint16_t base) {
    uint32_t i;
    for(i=0;i<1000000U;i++) {
        uint8_t s=ata_status(base);
        if(s==0x00 || s==0xFF) return 0;
        if(!(s&ATA_SR_BSY)) return !(s&(ATA_SR_ERR|ATA_SR_DF));
        __asm__ volatile("pause");
    }
    return 0;
}
static int wait_drq(uint16_t base) {
    uint32_t i;
    for(i=0;i<1000000U;i++) {
        uint8_t s=ata_status(base);
        if(s==0x00 || s==0xFF || (s&(ATA_SR_ERR|ATA_SR_DF))) return 0;
        if(!(s&ATA_SR_BSY) && (s&ATA_SR_DRQ)) return 1;
        __asm__ volatile("pause");
    }
    return 0;
}
static int wait_command_complete(uint16_t base) {
    uint32_t i;
    for(i=0;i<1000000U;i++) {
        uint8_t s=ata_status(base);
        if(s==0x00 || s==0xFF || (s&(ATA_SR_ERR|ATA_SR_DF))) return 0;
        if(!(s&ATA_SR_BSY) && !(s&ATA_SR_DRQ)) return 1;
        __asm__ volatile("pause");
    }
    return 0;
}
static void select_lba28(const w12_ata_device_t *d,uint32_t lba) {
    outb((uint16_t)(d->io_base+6),(uint8_t)(0xE0U|d->drive_select|((lba>>24)&0x0FU)));
    io_delay();
}
static void select_lba48(const w12_ata_device_t *d) {
    outb((uint16_t)(d->io_base+6),(uint8_t)(0xE0U|d->drive_select));
    io_delay();
}
static int identify(w12_ata_device_t *d) {
    uint16_t id[256];
    unsigned i;
    uint8_t s;

    outb((uint16_t)(d->io_base+6),(uint8_t)(0xA0U|d->drive_select));
    io_delay();
    outb((uint16_t)(d->io_base+2),0);
    outb((uint16_t)(d->io_base+3),0);
    outb((uint16_t)(d->io_base+4),0);
    outb((uint16_t)(d->io_base+5),0);
    outb((uint16_t)(d->io_base+7),ATA_CMD_IDENTIFY);
    s=ata_status(d->io_base);
    if(s==0x00 || s==0xFF) return 0;
    if(!wait_not_busy(d->io_base)) return 0;
    /* ATAPI devices report non-zero LBA mid/high after IDENTIFY. */
    if(inb((uint16_t)(d->io_base+4))!=0 || inb((uint16_t)(d->io_base+5))!=0) return 0;
    if(!wait_drq(d->io_base)) return 0;
    for(i=0;i<256;i++) id[i]=inw(d->io_base);

    if(!(id[49]&(1U<<9))) return 0;
    d->sectors=(uint64_t)id[60]|((uint64_t)id[61]<<16);
    d->lba28=1;
    d->lba48=(uint8_t)(((id[83]&(1U<<10))!=0) && ((id[86]&(1U<<10))!=0));
    if(d->lba48) {
        uint64_t count=(uint64_t)id[100] | ((uint64_t)id[101]<<16) |
                       ((uint64_t)id[102]<<32) | ((uint64_t)id[103]<<48);
        count &= 0x0000FFFFFFFFFFFFULL;
        if(count) d->sectors=count;
        else d->lba48=0;
    }
    if(!d->sectors) return 0;

    for(i=0;i<20;i++) {
        d->model[i*2]=(char)(id[27+i]>>8);
        d->model[i*2+1]=(char)(id[27+i]&0xFF);
    }
    d->model[40]=0;
    for(i=40;i>0 && d->model[i-1]==' ';i--) d->model[i-1]=0;
    d->present=1;
    return 1;
}

int w12_ata_init(void) {
    static const uint16_t bases[4]={0x1F0,0x1F0,0x170,0x170};
    static const uint16_t ctrls[4]={0x3F6,0x3F6,0x376,0x376};
    static const uint8_t selects[4]={0x00,0x10,0x00,0x10};
    int i;
    device_count=0;
    for(i=0;i<4;i++) {
        w12_ata_device_t d;
        unsigned j;
        d.io_base=bases[i]; d.ctrl_base=ctrls[i]; d.drive_select=selects[i];
        d.present=0; d.lba28=0; d.lba48=0; d.sectors=0;
        for(j=0;j<sizeof(d.model);j++) d.model[j]=0;
        if(identify(&d)) devices[device_count++]=d;
    }
    return device_count;
}
int w12_ata_device_count(void) { return device_count; }
const w12_ata_device_t *w12_ata_device(int index) {
    return (index>=0 && index<device_count)?&devices[index]:NULL;
}

static int transfer_sector(const w12_ata_device_t *d,uint64_t lba,uint8_t *buffer,int write) {
    unsigned w;
    int use48=(lba>=0x10000000ULL);
    if(use48 && !d->lba48) return 0;
    if(!use48 && lba>0x0FFFFFFFULL) return 0;

    if(use48) {
        select_lba48(d);
        /* ATA LBA48 requires high-order task-file bytes before low-order bytes. */
        outb((uint16_t)(d->io_base+1),0);
        outb((uint16_t)(d->io_base+2),0);
        outb((uint16_t)(d->io_base+3),(uint8_t)(lba>>24));
        outb((uint16_t)(d->io_base+4),(uint8_t)(lba>>32));
        outb((uint16_t)(d->io_base+5),(uint8_t)(lba>>40));
        outb((uint16_t)(d->io_base+1),0);
        outb((uint16_t)(d->io_base+2),1);
        outb((uint16_t)(d->io_base+3),(uint8_t)lba);
        outb((uint16_t)(d->io_base+4),(uint8_t)(lba>>8));
        outb((uint16_t)(d->io_base+5),(uint8_t)(lba>>16));
        outb((uint16_t)(d->io_base+7),write?ATA_CMD_WRITE_PIO_EXT:ATA_CMD_READ_PIO_EXT);
    } else {
        select_lba28(d,(uint32_t)lba);
        outb((uint16_t)(d->io_base+1),0);
        outb((uint16_t)(d->io_base+2),1);
        outb((uint16_t)(d->io_base+3),(uint8_t)lba);
        outb((uint16_t)(d->io_base+4),(uint8_t)(lba>>8));
        outb((uint16_t)(d->io_base+5),(uint8_t)(lba>>16));
        outb((uint16_t)(d->io_base+7),write?ATA_CMD_WRITE_PIO:ATA_CMD_READ_PIO);
    }

    if(!wait_drq(d->io_base)) return 0;
    if(write) {
        for(w=0;w<256;w++) {
            uint16_t v=(uint16_t)buffer[w*2] | ((uint16_t)buffer[w*2+1]<<8);
            outw(d->io_base,v);
        }
        if(!wait_not_busy(d->io_base)) return 0;
    } else {
        for(w=0;w<256;w++) {
            uint16_t v=inw(d->io_base);
            buffer[w*2]=(uint8_t)v;
            buffer[w*2+1]=(uint8_t)(v>>8);
        }
        if(!wait_command_complete(d->io_base)) return 0;
    }
    return 1;
}

int w12_ata_read(const w12_ata_device_t *d,uint64_t lba,uint16_t count,void *buffer) {
    uint16_t i; uint8_t *p=(uint8_t*)buffer;
    if(!d||!d->present||!d->lba28||!buffer||!count||lba>=d->sectors || (uint64_t)count>d->sectors-lba) return 0;
    for(i=0;i<count;i++) if(!transfer_sector(d,lba+i,p+(uint64_t)i*512U,0)) return 0;
    return 1;
}
int w12_ata_write(const w12_ata_device_t *d,uint64_t lba,uint16_t count,const void *buffer) {
    uint16_t i; const uint8_t *p=(const uint8_t*)buffer;
    if(!d||!d->present||!d->lba28||!buffer||!count||lba>=d->sectors || (uint64_t)count>d->sectors-lba) return 0;
    for(i=0;i<count;i++) if(!transfer_sector(d,lba+i,(uint8_t*)p+(uint64_t)i*512U,1)) return 0;
    return 1;
}
int w12_ata_flush(const w12_ata_device_t *d) {
    uint8_t cmd;
    if(!d||!d->present||!wait_not_busy(d->io_base)) return 0;
    if(d->lba48) { select_lba48(d); cmd=ATA_CMD_FLUSH_EXT; }
    else { select_lba28(d,0); cmd=ATA_CMD_FLUSH; }
    outb((uint16_t)(d->io_base+7),cmd);
    return wait_command_complete(d->io_base);
}
