#include "w12_setup.h"
#include "w12_disk.h"
#include "w12_fat32.h"
#include "w12_pack.h"
#include <stdint.h>
#include <stddef.h>
#include "../limine-binary/limine-bios-hdd.h"

static const w12_ata_device_t *target;
static char status_text[112]="No ATA disk detected";
static int installed;
static uint8_t selected_language;
static uint8_t selected_keyboard;
static uint8_t selected_region;
static uint8_t sector[512];
static uint8_t stage_buffer[16U * 512U];
static w12_setup_progress_fn progress_callback;
static void copy_name(char *dst,const char *src);

static void report_progress(uint8_t percent,const char *text) {
    copy_name(status_text,text);
    if(progress_callback) progress_callback(percent,text);
}
void w12_setup_set_progress_callback(w12_setup_progress_fn callback) {
    progress_callback=callback;
    w12_fat32_set_progress_callback(report_progress);
}

static void copy_name(char *dst,const char *src) { unsigned i=0;while(src[i]&&i<110){dst[i]=src[i];i++;}dst[i]=0; }
static int write_file_from_pack(const char *path,const char *name) {
    w12_blob_t b=w12_pack_find(name);
    if(!b.data||!b.size) return 0;
    return w12_fat32_write_file(path,b.data,b.size);
}
static int write_bios_boot(void) {
    uint64_t image_size=(uint64_t)sizeof(binary_limine_hdd_bin_data);
    uint32_t sectors=(uint32_t)((image_size-512+511)/512);
    uint32_t i=0;
    uint64_t stage2=0x1000; /* Limine 12.11.3 BIOS stage-2 byte offset: LBA 8. */
    if(image_size<512 || sectors>500 || target->sectors<8ULL+sectors) return 0;
    if(!w12_ata_read(target,0,1,sector)) return 0;
    {
        uint8_t table[70];
        uint32_t j;
        for(j=0;j<70;j++) table[j]=sector[440+j];
        for(j=0;j<512;j++) sector[j]=binary_limine_hdd_bin_data[j];
        for(j=0;j<70;j++) sector[440+j]=table[j];
        sector[510]=0x55;sector[511]=0xAA;
        for(j=0;j<8;j++) sector[0x1A4+j]=(uint8_t)(stage2>>(8*j));
        if(!w12_ata_write(target,0,1,sector)) return 0;
    }
    for(i=0;i<sectors;) {
        uint16_t count=(uint16_t)((sectors-i)>16U?16U:(sectors-i));
        uint32_t j;
        for(j=0;j<(uint32_t)count*512U;j++) {
            uint64_t off=512ULL+(uint64_t)i*512ULL+j;
            stage_buffer[j]=(off<image_size)?binary_limine_hdd_bin_data[off]:0;
        }
        if(!w12_ata_write(target,8U+i,count,stage_buffer)) return 0;
        i+=count;
    }
    return w12_ata_flush(target);
}
void w12_setup_probe(void) {
    int count=w12_ata_device_count();
    target=NULL;installed=0;
    if(count<=0) { copy_name(status_text,"No supported ATA/IDE disk found. Add an IDE disk to this VM.");return; }
    target=w12_ata_device(0);
    if(!target||!target->present) { copy_name(status_text,"ATA disk is unavailable.");target=NULL;return; }
    if(target->sectors>0x10000000ULL) copy_name(status_text,"ATA disk detected; install uses a 1 GiB FAT32 system partition.");
    else copy_name(status_text,"ATA disk detected. Installation will erase this virtual disk.");
    {
        uint32_t p,n;
        if(w12_fat32_find_partition(target,&p,&n) && w12_fat32_mount(target,p)) {
            if(w12_fat32_exists("/WINDOWS12/BOOT/KERNEL.ELF")) {
                installed=1;
                copy_name(status_text,"Existing Windows12 installation detected.");
            } else {
                w12_fat32_unmount();
                copy_name(status_text,"ATA disk detected. Installation will erase this virtual disk.");
            }
        }
    }
}
int w12_setup_has_disk(void) { return target!=NULL; }
const char *w12_setup_disk_model(void) { return target?target->model:"No ATA disk"; }
uint64_t w12_setup_disk_mib(void) { return target?(target->sectors*512ULL)/(1024ULL*1024ULL):0; }
const char *w12_setup_status(void) { return status_text; }
int w12_setup_installed(void) { return installed; }
void w12_setup_set_locale(uint8_t language, uint8_t keyboard, uint8_t region) {
    selected_language = language ? 1U : 0U;
    selected_keyboard = keyboard ? 1U : 0U;
    selected_region = region ? 1U : 0U;
}
int w12_setup_load_locale(uint8_t *language, uint8_t *keyboard, uint8_t *region) {
    char cfg[48];
    uint32_t size = 0;
    if (!language || !keyboard || !region || !w12_fat32_is_mounted()) return 0;
    if (!w12_fat32_read_file("/WINDOWS12/SYSTEM/LOCALE.CFG", cfg, sizeof(cfg)-1U, &size)) return 0;
    if (size < 13U) return 0;
    cfg[size] = 0;
    *language = (cfg[0] == 'P') ? 1U : 0U;
    *keyboard = (cfg[6] == 'A') ? 1U : 0U;
    *region = (cfg[12] == 'B') ? 1U : 0U;
    selected_language = *language;
    selected_keyboard = *keyboard;
    selected_region = *region;
    return 1;
}
int w12_setup_oobe_done(void) {
    return w12_fat32_is_mounted() && w12_fat32_exists("/WINDOWS12/SYSTEM/OOBE.DONE");
}
int w12_setup_load_username(char *dst, uint32_t capacity) {
    char cfg[48];
    uint32_t size = 0, i;
    if (!dst || capacity < 2U || !w12_fat32_is_mounted()) return 0;
    if (!w12_fat32_read_file("/WINDOWS12/SYSTEM/USER.CFG", cfg, sizeof(cfg)-1U, &size)) return 0;
    while (size && (cfg[size-1U] == '\r' || cfg[size-1U] == '\n')) size--;
    if (size == 0U) return 0;
    if (size >= capacity) size = capacity - 1U;
    for (i=0;i<size;i++) dst[i]=cfg[i];
    dst[size]=0;
    return 1;
}
int w12_setup_finish_oobe(const char *username, uint8_t local_only) {
    char user_cfg[48];
    const char done[] = "WINDOWS12 OOBE COMPLETE\n";
    const char *prefs = local_only ? "LOCAL-ONLY=YES\n" : "LOCAL-ONLY=NO\n";
    const char *locale_cfg;
    uint32_t prefs_size;
    uint32_t locale_size;
    uint32_t i = 0;
    if (!w12_fat32_is_mounted() || !username) return 0;
    while (username[i] && i < 24U) {
        char c = username[i];
        if (!((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
              (c >= '0' && c <= '9') || c == '_' || c == '-')) c = '_';
        user_cfg[i] = c;
        i++;
    }
    if (i == 0) { user_cfg[0] = 'U'; user_cfg[1] = 'S'; user_cfg[2] = 'E'; user_cfg[3] = 'R'; i = 4; }
    user_cfg[i++] = '\r'; user_cfg[i++] = '\n';
    prefs_size = local_only ? (uint32_t)(sizeof("LOCAL-ONLY=YES\n")-1U) :
                              (uint32_t)(sizeof("LOCAL-ONLY=NO\n")-1U);
    locale_cfg = selected_language ?
        (selected_region ? "PT-BR\nABNT2\nBRASIL\n" : "PT-BR\nABNT2\nUNITED STATES\n") :
        (selected_region ? "EN-US\nUS\nBRASIL\n" : "EN-US\nUS\nUNITED STATES\n");
    locale_size = selected_language ?
        (selected_region ? (uint32_t)(sizeof("PT-BR\nABNT2\nBRASIL\n")-1U) : (uint32_t)(sizeof("PT-BR\nABNT2\nUNITED STATES\n")-1U)) :
        (selected_region ? (uint32_t)(sizeof("EN-US\nUS\nBRASIL\n")-1U) : (uint32_t)(sizeof("EN-US\nUS\nUNITED STATES\n")-1U));
    if (!w12_fat32_write_file("/WINDOWS12/SYSTEM/USER.CFG", user_cfg, i)) return 0;
    if (!w12_fat32_write_file("/WINDOWS12/SYSTEM/PREFERENCES.CFG", prefs, prefs_size)) return 0;
    if (!w12_fat32_write_file("/WINDOWS12/SYSTEM/LOCALE.CFG", locale_cfg, locale_size)) return 0;
    if (!w12_fat32_write_file("/WINDOWS12/SYSTEM/OOBE.DONE", done, (uint32_t)(sizeof(done)-1U))) return 0;
    return target ? w12_ata_flush(target) : 0;
}

static uint32_t read_le32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
static int is_windows12_volume_boot(const uint8_t *b) {
    static const char oem[8] = {'W','1','2','O','S',' ',' ',' '};
    static const char label[11] = {'W','1','2','O','S',' ',' ',' ',' ',' ',' '};
    unsigned i;
    if (!b || b[510] != 0x55 || b[511] != 0xAA) return 0;
    for (i=0;i<8;i++) if ((char)b[3+i] != oem[i]) return 0;
    if (read_le32(b+67) != 0x1234ABCDU) return 0;
    for (i=0;i<11;i++) if ((char)b[71+i] != label[i]) return 0;
    return 1;
}
static void clear_windows12_volume_marker(uint8_t *b) {
    unsigned i;
    for (i=3;i<11;i++) b[i]=0;
    for (i=67;i<82;i++) b[i]=0;
    b[510]=0;
    b[511]=0;
}

/* format.exr clears only the boot record and W12 identity marker. The data
   clusters are deliberately left untouched; the live kernel then switches
   directly into its already-resident Setup wizard. */
int w12_setup_reset_installation(void) {
    uint32_t part=0, sectors=0;
    uint8_t boot[512], backup[512], blank_mbr[512];
    int have_partition;
    unsigned i;

    if (!target || !target->present) {
        copy_name(status_text,"No IDE/ATA disk detected.");
        return 0;
    }

    /* If this disk has a Windows12 FAT32 volume, remove its primary and
       backup boot markers. A missing marker does not block the MBR reset. */
    have_partition = w12_fat32_find_partition(target,&part,&sectors);
    if (have_partition && part < target->sectors && sectors != 0) {
        if (w12_ata_read(target,part,1,boot) && is_windows12_volume_boot(boot)) {
            clear_windows12_volume_marker(boot);
            if (!w12_ata_write(target,part,1,boot)) {
                copy_name(status_text,"Could not clear the Windows12 volume boot marker.");
                return 0;
            }
        }
        if ((uint64_t)part + 6ULL < target->sectors &&
            w12_ata_read(target,(uint64_t)part+6ULL,1,backup) &&
            is_windows12_volume_boot(backup)) {
            clear_windows12_volume_marker(backup);
            if (!w12_ata_write(target,(uint64_t)part+6ULL,1,backup)) {
                copy_name(status_text,"Could not clear the backup Windows12 boot marker.");
                return 0;
            }
        }
    }

    /* One confirmed action clears the selected IDE disk's MBR. Setup can
       then create a fresh partition table and FAT32 system volume. */
    for (i=0;i<sizeof(blank_mbr);i++) blank_mbr[i]=0;
    if (!w12_ata_write(target,0,1,blank_mbr) || !w12_ata_flush(target)) {
        copy_name(status_text,"Could not clear the IDE disk MBR.");
        return 0;
    }

    w12_fat32_unmount();
    installed=0;
    copy_name(status_text,"Disk boot records cleared. Windows12 Setup is ready.");
    return 1;
}
int w12_setup_install(void) {
    uint32_t part=2048,total,pack_size=0;
    w12_blob_t kernel;
    const uint8_t *pack_data=NULL;
    static const char conf[]=
        "timeout: 3\ndefault_entry: 1\nverbose: yes\n\n"
        "/Windows12_chatgpt_version\n"
        "    protocol: limine\n"
        "    path: boot():/WINDOWS12/BOOT/KERNEL.ELF\n"
        "    module_path: boot():/WINDOWS12/BOOT/W12PACK.DAT\n"
        "    cmdline: mode=installed\n";
    if(!target) { copy_name(status_text,"Install failed: no ATA disk detected.");return 0; }
    if(target->sectors<131072ULL+part) { copy_name(status_text,"Install failed: disk needs at least 64 MiB.");return 0; }
    total=(uint32_t)(target->sectors-part);
    if(total>2097152U) total=2097152U;
    if(total>0x0FFFFFFFU) total=0x0FFFFFFFU;

    report_progress(1,"Preparing selected IDE disk...");
    if(!w12_fat32_format(target,part,total)) { copy_name(status_text,"FAT32 format failed. Check IDE disk/controller.");return 0; }

    report_progress(38,"Creating Windows12 directories...");
    if(!w12_fat32_mkdir("/WINDOWS12") || !w12_fat32_mkdir("/WINDOWS12/BOOT") ||
       !w12_fat32_mkdir("/WINDOWS12/APPS") || !w12_fat32_mkdir("/WINDOWS12/SITES") ||
       !w12_fat32_mkdir("/WINDOWS12/DOWNLOADS") || !w12_fat32_mkdir("/WINDOWS12/SYSTEM") ||
       !w12_fat32_mkdir("/SETUP") || !w12_fat32_mkdir("/EFI") || !w12_fat32_mkdir("/EFI/BOOT")) {
        copy_name(status_text,"Directory creation failed.");return 0;
    }
    {
        const char *locale_cfg = selected_language ?
            (selected_region ? "PT-BR\nABNT2\nBRASIL\n" : "PT-BR\nABNT2\nUNITED STATES\n") :
            (selected_region ? "EN-US\nUS\nBRASIL\n" : "EN-US\nUS\nUNITED STATES\n");
        report_progress(40,"Saving language and keyboard settings...");
        if (!w12_fat32_write_file("/WINDOWS12/SYSTEM/LOCALE.CFG", locale_cfg,
                                  (uint32_t)(selected_language ?
                                  (selected_region ? sizeof("PT-BR\nABNT2\nBRASIL\n")-1U : sizeof("PT-BR\nABNT2\nUNITED STATES\n")-1U) :
                                  (selected_region ? sizeof("EN-US\nUS\nBRASIL\n")-1U : sizeof("EN-US\nUS\nUNITED STATES\n")-1U)))) {
            copy_name(status_text,"Could not save language settings.");return 0;
        }
    }

    kernel=w12_pack_find("KERNEL.ELF");
    if(!kernel.data || !kernel.size) { copy_name(status_text,"Kernel package is unavailable.");return 0; }
    report_progress(43,"Copying Windows12 kernel...");
    w12_fat32_set_write_progress(43,50,"Copying Windows12 kernel...");
    if(!w12_fat32_write_file("/WINDOWS12/BOOT/KERNEL.ELF",kernel.data,kernel.size)) {
        w12_fat32_set_write_progress(0,0,NULL);
        copy_name(status_text,"Kernel copy failed.");return 0;
    }
    w12_fat32_set_write_progress(0,0,NULL);
    report_progress(50,"Copying W12PACK.DAT cache...");
    if(!w12_pack_image(&pack_data,&pack_size)) { copy_name(status_text,"Live package cache is unavailable.");return 0; }
    w12_fat32_set_write_progress(50,58,"Copying W12PACK.DAT cache...");
    if(!w12_fat32_write_file("/WINDOWS12/BOOT/W12PACK.DAT",pack_data,pack_size)) {
        w12_fat32_set_write_progress(0,0,NULL);
        copy_name(status_text,"W12PACK copy failed.");return 0;
    }
    w12_fat32_set_write_progress(0,0,NULL);

#define COPY_PACKED(pct,path,name,label) do { \
    report_progress((uint8_t)(pct),(label)); \
    if(!write_file_from_pack((path),(name))) { copy_name(status_text,"Copy failed: " name);return 0; } \
} while(0)
    COPY_PACKED(59,"/LIMINE-BIOS.SYS","LIMINE-BIOS.SYS","Copying Limine BIOS stage...");
    COPY_PACKED(62,"/EFI/BOOT/BOOTX64.EFI","BOOTX64.EFI","Copying UEFI boot application...");
    COPY_PACKED(65,"/WINDOWS12/BOOT/README.TXT","README.TXT","Copying system documentation...");
    COPY_PACKED(68,"/WINDOWS12/SITES/HOME.W12","HOME.W12","Copying W12 home page...");
    COPY_PACKED(70,"/WINDOWS12/SITES/ABOUT.W12","ABOUT.W12","Copying W12 about page...");
    COPY_PACKED(72,"/WINDOWS12/SITES/DOCS.W12","DOCS.W12","Copying W12 documentation...");
    COPY_PACKED(74,"/WINDOWS12/SITES/WELCOME.W12","WELCOME.W12","Copying W12 welcome page...");
    COPY_PACKED(76,"/WINDOWS12/SITES/STORE.W12","STORE.W12","Copying W12 store page...");
    COPY_PACKED(78,"/WINDOWS12/SITES/DOWNLOADS.W12","DOWNLOADS.W12","Copying W12 downloads page...");
    COPY_PACKED(80,"/WINDOWS12/SITES/BOUNCE.W12","BOUNCE.W12","Copying W12 bounce page...");
    COPY_PACKED(82,"/WINDOWS12/SITES/STOP.W12","STOP.W12","Copying W12 stop page...");
    COPY_PACKED(84,"/WINDOWS12/APPS/SETUP.EXR","SETUP.EXR","Copying Setup application...");
    COPY_PACKED(86,"/WINDOWS12/APPS/CALC.EXR","CALC.EXR","Copying Calculator application...");
    COPY_PACKED(88,"/WINDOWS12/APPS/NOTEPAD.EXR","NOTEPAD.EXR","Copying Notepad application...");
    COPY_PACKED(90,"/WINDOWS12/APPS/CLEANER.EXR","CLEANER.EXR","Copying Cleaner application...");
    COPY_PACKED(92,"/SETUP/FORMAT.EXR","FORMAT.EXR","Copying Setup format utility...");
    COPY_PACKED(93,"/WINDOWS12/APPS/FORMAT.EXR","FORMAT.EXR","Installing format utility...");
#undef COPY_PACKED

    report_progress(94,"Writing installed Limine configuration...");
    if(!w12_fat32_write_file("/LIMINE.CONF",conf,(uint32_t)(sizeof(conf)-1))) {
        copy_name(status_text,"Could not write Limine configuration.");return 0;
    }
    report_progress(97,"Installing Limine BIOS boot stages...");
    if(!write_bios_boot()) { copy_name(status_text,"Limine BIOS installation failed.");return 0; }
    installed=1;
    report_progress(100,"Installation complete. Remove the ISO and restart the VM.");
    return 1;
}
