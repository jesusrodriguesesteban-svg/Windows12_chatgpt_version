#include "w12_setup.h"
#include "w12_fat32.h"
#include "w12_pack.h"
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define DISK_SECTORS 133120U
static uint8_t *disk_image;
static uint8_t *pack_image;
static size_t pack_size;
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
int w12_ata_init(void) { return 1; }
int w12_ata_device_count(void) { return 1; }
const w12_ata_device_t *w12_ata_device(int i) { return i==0?&test_dev:NULL; }

static uint32_t get32(const uint8_t *p) { return (uint32_t)p[0]|((uint32_t)p[1]<<8)|((uint32_t)p[2]<<16)|((uint32_t)p[3]<<24); }
static uint64_t get64(const uint8_t *p) { return (uint64_t)get32(p)|((uint64_t)get32(p+4)<<32); }
int w12_pack_image(const uint8_t **data, uint32_t *size) {
    if (!pack_image || !data || !size || pack_size > 0xFFFFFFFFU) return 0;
    *data = pack_image;
    *size = (uint32_t)pack_size;
    return 1;
}
w12_blob_t w12_pack_find(const char *name) {
    w12_blob_t out={NULL,0}; uint32_t n,i;
    if(!pack_image || pack_size<16 || !name || memcmp(pack_image,"W12PACK1",8)) return out;
    n=get32(pack_image+12);
    if(n>4096 || 16ULL+(uint64_t)n*48ULL>pack_size) return out;
    for(i=0;i<n;i++) {
        const uint8_t *e=pack_image+16+i*48;
        char entry[33]; uint64_t off,sz;
        memcpy(entry,e,32);entry[32]=0;
        if(strcmp(entry,name)!=0) continue;
        off=get64(e+32);sz=get64(e+40);
        if(off>pack_size || sz>pack_size-off || sz>0xFFFFFFFFULL) return out;
        out.data=pack_image+off;out.size=(uint32_t)sz;return out;
    }
    return out;
}

#define CHECK(expr,msg) do { if(!(expr)){fprintf(stderr,"FAIL: %s\n",msg);return 1;} } while(0)

int main(void) {
    FILE *f; long len; uint8_t mbr[512], buf[512]; uint32_t part=0,sectors=0; char outpath[256];
    uint8_t saved_language=0,saved_keyboard=0,saved_region=0;
    char persisted_user[32], persisted_prefs[32], persisted_locale[64];
    uint32_t persisted_size=0;
    const char *must_have[] = {
        "/limine-bios.sys", "/LIMINE.CONF", "/WINDOWS12/BOOT/KERNEL.ELF",
        "/WINDOWS12/BOOT/W12PACK.DAT",
        "/EFI/BOOT/BOOTX64.EFI", "/WINDOWS12/SITES/HOME.W12",
        "/WINDOWS12/SITES/STORE.W12", "/WINDOWS12/SITES/DOWNLOADS.W12",
        "/WINDOWS12/APPS/CALC.EXR", "/WINDOWS12/APPS/NOTEPAD.EXR",
        "/WINDOWS12/APPS/CLEANER.EXR", "/WINDOWS12/APPS/FORMAT.EXR",
        "/SETUP/FORMAT.EXR"
    };
    unsigned i;
    f=fopen("build/W12PACK.DAT","rb");CHECK(f!=NULL,"open generated W12 pack");
    fseek(f,0,SEEK_END);len=ftell(f);rewind(f);CHECK(len>0,"pack nonempty");
    pack_image=(uint8_t*)malloc((size_t)len);CHECK(pack_image!=NULL,"allocate pack");
    CHECK(fread(pack_image,1,(size_t)len,f)==(size_t)len,"read pack");fclose(f);pack_size=(size_t)len;

    disk_image=(uint8_t*)calloc(DISK_SECTORS,512U);CHECK(disk_image!=NULL,"allocate virtual disk image");
    memset(&test_dev,0,sizeof(test_dev));test_dev.present=1;test_dev.lba28=1;test_dev.lba48=1;test_dev.sectors=DISK_SECTORS;
    strcpy(test_dev.model,"TEST IDE DISK - RAM BACKED");

    w12_setup_probe();
    w12_setup_set_locale(1,1,1);
    CHECK(w12_setup_has_disk(),"installer detects ATA disk");
    CHECK(!w12_setup_installed(),"blank disk not mistaken for installed system");
    CHECK(w12_setup_install(),"installer completes");
    CHECK(w12_setup_installed(),"installer marks success");
    CHECK(w12_fat32_find_partition(&test_dev,&part,&sectors),"partition found after installation");
    CHECK(part==2048 && sectors==131072,"installer creates 64 MiB FAT32 volume in minimum-size test disk");
    CHECK(w12_ata_read(&test_dev,0,1,mbr),"read final MBR");
    CHECK(mbr[510]==0x55 && mbr[511]==0xAA,"final MBR signature");
    CHECK(mbr[446]==0x80 && mbr[450]==0x0C,"active FAT32 LBA partition");
    CHECK(mbr[0]==0xEB && mbr[1]==0x3C,"Limine 12.11.3 MBR boot code installed");
    CHECK(get32(mbr+0x1A4)==0x1000,"Limine stage2 byte offset points to LBA 8");
    CHECK(w12_ata_read(&test_dev,8,1,buf),"read Limine stage2 beginning");
    CHECK(buf[0]==0xFC && buf[1]==0x8B,"Limine stage2 data installed at LBA 8");
    for(i=0;i<sizeof(must_have)/sizeof(must_have[0]);i++) CHECK(w12_fat32_exists(must_have[i]),must_have[i]);
    CHECK(!w12_setup_oobe_done(),"new installation starts OOBE once");
    CHECK(w12_setup_load_locale(&saved_language,&saved_keyboard,&saved_region),"load persisted setup locale");
    CHECK(saved_language==1 && saved_keyboard==1 && saved_region==1,"persisted PT-BR ABNT2 Brazil locale");
    w12_setup_set_locale(1,1,0);
    CHECK(w12_setup_finish_oobe("Esteban Test",0),"persist OOBE profile with offline option disabled");
    CHECK(w12_setup_oobe_done(),"OOBE completion marker persisted");
    CHECK(w12_setup_load_username(persisted_user,sizeof(persisted_user)),"read OOBE username on next boot");
    CHECK(strcmp(persisted_user,"Esteban_Test")==0,"username sanitization and persistence");
    CHECK(w12_fat32_read_file("/WINDOWS12/SYSTEM/PREFERENCES.CFG",persisted_prefs,sizeof(persisted_prefs),&persisted_size),"read OOBE preferences");
    CHECK(persisted_size==14 && memcmp(persisted_prefs,"LOCAL-ONLY=NO\n",14)==0,"offline preference exact file size");
    CHECK(w12_fat32_read_file("/WINDOWS12/SYSTEM/LOCALE.CFG",persisted_locale,sizeof(persisted_locale),&persisted_size),"read locale updated during OOBE");
    CHECK(persisted_size==sizeof("PT-BR\nABNT2\nUNITED STATES\n")-1U && memcmp(persisted_locale,"PT-BR\nABNT2\nUNITED STATES\n",persisted_size)==0,"OOBE locale changes persist to next boot");
    {
        uint8_t *installed_pack=(uint8_t*)malloc(pack_size);
        uint32_t installed_pack_size=0;
        CHECK(installed_pack!=NULL,"allocate installed W12PACK readback");
        CHECK(w12_fat32_read_file("/WINDOWS12/BOOT/W12PACK.DAT",installed_pack,(uint32_t)pack_size,&installed_pack_size),"read persistent W12PACK module");
        CHECK(installed_pack_size==pack_size && memcmp(installed_pack,pack_image,pack_size)==0,"persistent W12PACK matches live package");
        free(installed_pack);
        {
            w12_blob_t format_blob=w12_pack_find("FORMAT.EXR");
            CHECK(format_blob.data!=NULL && format_blob.size==14,"W12PACK contains FORMAT.EXR");
            CHECK(format_blob.data[5]==5,"FORMAT.EXR dispatch id is 5");
        }
        {
            char config[512]; uint32_t config_size=0;
            CHECK(w12_fat32_read_file("/LIMINE.CONF",config,sizeof(config)-1,&config_size),"read installed Limine config");
            config[config_size]=0;
            CHECK(strstr(config,"module_path: boot():/WINDOWS12/BOOT/W12PACK.DAT")!=NULL,"installed config loads persistent W12PACK module");
            CHECK(strstr(config,"cmdline: mode=installed")!=NULL,"installed boot selects desktop mode");
        }
    }

    snprintf(outpath,sizeof(outpath),"/tmp/Windows12_installer_test.img");
    f=fopen(outpath,"wb");CHECK(f!=NULL,"create disk image output");
    CHECK(fwrite(disk_image,512U,DISK_SECTORS,f)==DISK_SECTORS,"write installed disk image");fclose(f);
    printf("PASS: setup formats FAT32, copies OS/apps/W12 files, installs Limine MBR and stage2.\n");
    printf("PASS: PT-BR/ABNT2 locale, OOBE username, preferences and locale changes persist across boots.\n");
    printf("DISK_IMAGE=%s\n",outpath);

    CHECK(w12_setup_reset_installation(),"FORMAT.EXR clears Windows12 boot markers");
    CHECK(w12_ata_read(&test_dev,0,1,mbr),"read cleared MBR");
    for(i=0;i<512;i++) CHECK(mbr[i]==0,"FORMAT.EXR zeroes the MBR sector");
    CHECK(w12_ata_read(&test_dev,part,1,buf),"read cleared FAT32 boot marker");
    CHECK(buf[3]==0 && buf[510]==0 && buf[511]==0,"FORMAT.EXR clears the Windows12 volume marker/signature");
    CHECK(get32(buf+67)==0,"FORMAT.EXR clears the Windows12 volume serial");
    w12_setup_probe();
    CHECK(w12_setup_has_disk(),"format utility retains IDE disk detection");
    CHECK(!w12_setup_installed(),"cleared installation returns to uninstalled Setup state");
    CHECK(w12_setup_reset_installation(),"FORMAT.EXR can clear an already-unpartitioned IDE disk");
    CHECK(w12_ata_read(&test_dev,0,1,mbr),"read MBR after repeat reset");
    for(i=0;i<512;i++) CHECK(mbr[i]==0,"repeat FORMAT.EXR leaves MBR clear");
    printf("PASS: FORMAT.EXR clears Windows12 boot markers and resets the IDE disk to Setup state with one confirmation.\n");
    free(disk_image);free(pack_image);return 0;
}
