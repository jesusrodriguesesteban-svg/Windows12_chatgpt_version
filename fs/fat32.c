#include "w12_fat32.h"
#include <stddef.h>

#define FAT_EOC 0x0FFFFFFFU
#define FAT_MASK 0x0FFFFFFFU
#define ATTR_DIR 0x10
#define ATTR_LFN 0x0F
#define SECTOR_SIZE 512U

typedef struct {
    const w12_ata_device_t *dev;
    uint32_t part_lba, part_sectors;
    uint32_t reserved, fats, fat_sectors, sectors_per_cluster;
    uint32_t root_cluster, data_lba, cluster_count;
    uint32_t next_free;
    int mounted;
} fat32_volume_t;
static fat32_volume_t vol;
static uint8_t sector_buf[512];
static uint8_t zero_batch[16U * 512U];
static uint8_t cluster_io_buf[128U * 512U];
static w12_fat32_progress_fn progress_callback;
static uint8_t write_progress_start;
static uint8_t write_progress_end;
static const char *write_progress_status;


void w12_fat32_set_progress_callback(w12_fat32_progress_fn callback) {
    progress_callback = callback;
}
void w12_fat32_set_write_progress(uint8_t start, uint8_t end, const char *status) {
    write_progress_start = start;
    write_progress_end = end;
    write_progress_status = status;
}
static void report_progress(uint8_t percent, const char *status) {
    if (progress_callback) progress_callback(percent, status);
}

static uint16_t rd16(const uint8_t *p) { return (uint16_t)p[0]|((uint16_t)p[1]<<8); }
static uint32_t rd32(const uint8_t *p) { return (uint32_t)p[0]|((uint32_t)p[1]<<8)|((uint32_t)p[2]<<16)|((uint32_t)p[3]<<24); }
static void wr16(uint8_t *p,uint16_t v) { p[0]=(uint8_t)v;p[1]=(uint8_t)(v>>8); }
static void wr32(uint8_t *p,uint32_t v) { p[0]=(uint8_t)v;p[1]=(uint8_t)(v>>8);p[2]=(uint8_t)(v>>16);p[3]=(uint8_t)(v>>24); }
static int disk_read(uint32_t lba,uint8_t n,void *buf) { return w12_ata_read(vol.dev,lba,n,buf); }
static int disk_write(uint32_t lba,uint8_t n,const void *buf) { return w12_ata_write(vol.dev,lba,n,buf); }
static uint32_t cluster_lba(uint32_t c) { return vol.data_lba+(c-2U)*vol.sectors_per_cluster; }
static uint32_t fat_get(uint32_t c) {
    uint32_t off=c*4U, lba=vol.part_lba+vol.reserved+(off/512U), v;
    if(!disk_read(lba,1,sector_buf)) return 0;
    v=rd32(sector_buf+(off%512U))&FAT_MASK;
    return v;
}
static int fat_set_one(uint32_t fat_index,uint32_t c,uint32_t value) {
    uint32_t off=c*4U, lba=vol.part_lba+vol.reserved+fat_index*vol.fat_sectors+(off/512U);
    if(!disk_read(lba,1,sector_buf)) return 0;
    wr32(sector_buf+(off%512U),value);
    return disk_write(lba,1,sector_buf);
}
static int fat_set(uint32_t c,uint32_t value) {
    uint32_t i;
    for(i=0;i<vol.fats;i++) if(!fat_set_one(i,c,value)) return 0;
    return 1;
}
static uint32_t alloc_cluster(void) {
    uint32_t n, c=vol.next_free;
    for(n=0;n<vol.cluster_count;n++) {
        if(c<2 || c>=vol.cluster_count+2) c=2;
        if(fat_get(c)==0) {
            if(!fat_set(c,FAT_EOC)) return 0;
            vol.next_free=c+1;
            return c;
        }
        c++;
    }
    return 0;
}
static void free_chain(uint32_t c) {
    uint32_t next, guard=0;
    while(c>=2 && c<vol.cluster_count+2 && guard++<vol.cluster_count) {
        next=fat_get(c);
        if(!fat_set(c,0)) return;
        if(next>=0x0FFFFFF8U || next<2) break;
        c=next;
    }
}
static unsigned str_len(const char *s) { unsigned n=0; while(s && s[n]) n++; return n; }
static char upper_ascii(char c) { return (c>='a'&&c<='z')?(char)(c-'a'+'A'):c; }
static int legal_sfn(char c) {
    c=upper_ascii(c);
    return (c>='A'&&c<='Z') || (c>='0'&&c<='9') || c=='_' || c=='-' || c=='$' || c=='~';
}
/* Generate a deterministic 8.3 alias. Long names also get a VFAT LFN entry. */
static int short_name(const char *src,uint8_t out[11]) {
    char base[64],ext[16]; unsigned i=0,b=0,e=0; int after=0, long_name=0;
    for(i=0;i<11;i++) out[i]=' ';
    if(!src || !*src) return 0;
    i=0;
    while(src[i] && src[i]!='/') {
        char c=upper_ascii(src[i++]);
        if(c=='.') { if(after) return 0; after=1; continue; }
        if(c==' ' || c=='+' || c==',' || c==';' || c=='=' || c=='[' || c==']') {
            long_name=1;
            continue;
        }
        if(!legal_sfn(c)) return 0;
        if(!after) { if(b>=sizeof(base)-1) return 0; base[b++]=c; }
        else { if(e>=sizeof(ext)-1) return 0; ext[e++]=c; }
    }
    if(b==0) return 0;
    base[b]=0; ext[e]=0;
    if(b>8 || e>3 || long_name) {
        unsigned n=0;
        for(i=0;i<b && n<6;i++) out[n++]=(uint8_t)base[i];
        while(n<6) out[n++]='_';
        out[6]='~'; out[7]='1';
        for(i=0;i<e && i<3;i++) out[8+i]=(uint8_t)ext[i];
    } else {
        for(i=0;i<b;i++) out[i]=(uint8_t)base[i];
        for(i=0;i<e;i++) out[8+i]=(uint8_t)ext[i];
    }
    return 1;
}
static int needs_lfn(const char *name) {
    unsigned i=0,b=0,e=0; int dot=0;
    while(name && name[i]) {
        if(name[i]=='.') { dot=1; i++; continue; }
        if(dot)e++;else b++;
        i++;
    }
    return b>8 || e>3;
}
static int find_free_slot(uint32_t dir,uint32_t *slot_lba,uint16_t *slot_off);
static uint8_t lfn_checksum(const uint8_t name[11]) {
    uint8_t sum=0; unsigned i;
    for(i=0;i<11;i++) sum=(uint8_t)(((sum&1U)?0x80U:0U)+(sum>>1)+name[i]);
    return sum;
}
static int write_directory_entry(uint32_t dir,const uint8_t entry[32]) {
    uint32_t lba; uint16_t off; unsigned i;
    if(!find_free_slot(dir,&lba,&off) || !disk_read(lba,1,sector_buf)) return 0;
    for(i=0;i<32;i++) sector_buf[off+i]=entry[i];
    return disk_write(lba,1,sector_buf);
}
static int write_lfn_chain(uint32_t dir,const uint8_t shortname[11],const char *longname) {
    unsigned length=str_len(longname), count, seq;
    uint8_t checksum=lfn_checksum(shortname);
    if(!needs_lfn(longname)) return 1;
    if(length==0 || length>63) return 0;
    count=(length+12U)/13U;
    for(seq=count;seq>0;seq--) {
        uint8_t e[32]; unsigned j;
        for(j=0;j<32;j++) e[j]=0xFF;
        e[0]=(uint8_t)(seq | (seq==count?0x40:0));
        e[11]=ATTR_LFN; e[12]=0; e[13]=checksum; e[26]=0; e[27]=0;
        for(j=0;j<13;j++) {
            unsigned pos=(seq-1U)*13U+j;
            uint16_t ch;
            if(pos<length) ch=(uint8_t)longname[pos];
            else if(pos==length) ch=0;
            else ch=0xFFFF;
            if(j<5) { e[1+j*2]=(uint8_t)ch; e[2+j*2]=(uint8_t)(ch>>8); }
            else if(j<11) { unsigned k=j-5; e[14+k*2]=(uint8_t)ch; e[15+k*2]=(uint8_t)(ch>>8); }
            else { unsigned k=j-11; e[28+k*2]=(uint8_t)ch; e[29+k*2]=(uint8_t)(ch>>8); }
        }
        if(!write_directory_entry(dir,e)) return 0;
    }
    return 1;
}
static uint32_t dir_first_cluster(const uint8_t *e) { return ((uint32_t)rd16(e+20)<<16)|rd16(e+26); }
static void dir_set_cluster(uint8_t *e,uint32_t c) { wr16(e+20,(uint16_t)(c>>16));wr16(e+26,(uint16_t)c); }
static int find_entry(uint32_t dir,const uint8_t name[11],uint8_t out[32],uint32_t *where_lba,uint16_t *where_off) {
    uint32_t c=dir, guard=0;
    while(c>=2 && c<vol.cluster_count+2 && guard++<vol.cluster_count) {
        uint32_t s;
        for(s=0;s<vol.sectors_per_cluster;s++) {
            uint32_t lba=cluster_lba(c)+s;
            unsigned off;
            if(!disk_read(lba,1,sector_buf)) return 0;
            for(off=0;off<512;off+=32) {
                uint8_t *e=sector_buf+off;
                if(e[0]==0x00) return -1;
                if(e[0]==0xE5 || e[11]==ATTR_LFN) continue;
                if((e[11]&0x08)!=0) continue;
                { unsigned j; int same=1; for(j=0;j<11;j++) if(e[j]!=name[j]) {same=0;break;} if(same) { for(j=0;j<32;j++)out[j]=e[j]; if(where_lba)*where_lba=lba;if(where_off)*where_off=(uint16_t)off; return 1; } }
            }
        }
        { uint32_t next=fat_get(c); if(next>=0x0FFFFFF8U || next<2) break; c=next; }
    }
    return -1;
}
static int find_free_slot(uint32_t dir,uint32_t *slot_lba,uint16_t *slot_off) {
    uint32_t c=dir, guard=0;
    while(c>=2 && c<vol.cluster_count+2 && guard++<vol.cluster_count) {
        uint32_t s;
        for(s=0;s<vol.sectors_per_cluster;s++) {
            uint32_t lba=cluster_lba(c)+s;
            unsigned off;
            if(!disk_read(lba,1,sector_buf)) return 0;
            for(off=0;off<512;off+=32) if(sector_buf[off]==0 || sector_buf[off]==0xE5) { *slot_lba=lba;*slot_off=(uint16_t)off;return 1; }
        }
        { uint32_t next=fat_get(c); if(next>=0x0FFFFFF8U || next<2) break; c=next; }
    }
    { uint32_t newc=alloc_cluster(); if(!newc||!fat_set(c,newc)||!fat_set(newc,FAT_EOC)) return 0; *slot_lba=cluster_lba(newc);*slot_off=0;return 1; }
}
static int resolve_parent(const char *path,uint32_t *parent,uint8_t leaf[11],char leaf_long[64]) {
    char comp[64]; unsigned i=0; uint32_t dir=vol.root_cluster;
    if(!path||path[0]!='/') return 0;
    path++;
    if(!*path) return 0;
    while(*path) {
        int found;
        i=0;
        while(path[i] && path[i]!='/') { if(i>=sizeof(comp)-1) return 0; comp[i]=path[i]; i++; }
        comp[i]=0;
        if(!short_name(comp,leaf)) return 0;
        path+=i;
        if(*path=='/') {
            uint8_t e[32]; uint32_t n;
            path++;
            found=find_entry(dir,leaf,e,NULL,NULL);
            if(found!=1 || !(e[11]&ATTR_DIR)) return 0;
            n=dir_first_cluster(e); if(n<2) return 0; dir=n;
            if(!*path) return 0;
        } else {
            unsigned j; if(!leaf_long) return 0;
            for(j=0;j<=i;j++) leaf_long[j]=comp[j];
            break;
        }
    }
    *parent=dir;
    return 1;
}
static int resolve_dir(const char *path,uint32_t *out) {
    char comp[64]; uint8_t name[11],e[32]; const char *p;
    uint32_t dir=vol.root_cluster;
    if(!path||path[0]!='/') return 0;
    p=path+1;
    while(*p) {
        unsigned i=0; int found;
        while(p[i]&&p[i]!='/'){if(i>=sizeof(comp)-1)return 0;comp[i]=p[i];i++;}
        comp[i]=0;
        if(!short_name(comp,name)) return 0;
        found=find_entry(dir,name,e,NULL,NULL);
        if(found!=1 || !(e[11]&ATTR_DIR)) return 0;
        dir=dir_first_cluster(e); if(dir<2) return 0;
        p+=i; if(*p=='/') p++;
    }
    *out=dir; return 1;
}
int w12_fat32_find_partition(const w12_ata_device_t *dev,uint32_t *start,uint32_t *count) {
    uint8_t mbr[512]; unsigned i;
    if(!dev||!start||!count||!w12_ata_read(dev,0,1,mbr)||mbr[510]!=0x55||mbr[511]!=0xAA) return 0;
    for(i=0;i<4;i++) {
        uint8_t *p=mbr+446+i*16;
        if((p[4]==0x0B||p[4]==0x0C) && rd32(p+8)>0 && rd32(p+12)>0) { *start=rd32(p+8);*count=rd32(p+12);return 1; }
    }
    return 0;
}
int w12_fat32_mount(const w12_ata_device_t *dev,uint32_t part) {
    uint8_t b[512]; uint32_t total,fat_size;
    vol.mounted=0;
    if(!dev||!w12_ata_read(dev,part,1,b)||rd16(b+510)!=0xAA55||rd16(b+11)!=512) return 0;
    if(b[13]==0 || (b[13]&(b[13]-1))!=0 || rd16(b+14)==0 || b[16]==0 || rd16(b+22)!=0) return 0;
    total=rd32(b+32); fat_size=rd32(b+36);
    if(total==0 || fat_size==0 || (uint64_t)part+total>dev->sectors) return 0;
    vol.dev=dev;vol.part_lba=part;vol.part_sectors=total;vol.reserved=rd16(b+14);vol.fats=b[16];vol.fat_sectors=fat_size;vol.sectors_per_cluster=b[13];vol.root_cluster=rd32(b+44);
    if(vol.reserved>=total || vol.fats>4 || (uint64_t)vol.reserved+(uint64_t)vol.fats*vol.fat_sectors>=total) return 0;
    vol.data_lba=part+vol.reserved+vol.fats*vol.fat_sectors;
    if(vol.data_lba>=part+total) return 0;
    vol.cluster_count=(part+total-vol.data_lba)/vol.sectors_per_cluster;
    if(vol.cluster_count<65525U || vol.cluster_count>0x0FFFFFF5U || vol.root_cluster<2 || vol.root_cluster>=vol.cluster_count+2) return 0;
    if((uint64_t)(vol.cluster_count+2U)*4ULL>(uint64_t)vol.fat_sectors*512ULL) return 0;
    if(vol.data_lba+(vol.cluster_count*vol.sectors_per_cluster)>part+total) return 0;
    vol.next_free=3;vol.mounted=1;
    return 1;
}
void w12_fat32_unmount(void) { vol.mounted=0; vol.dev=NULL; }
int w12_fat32_format(const w12_ata_device_t *dev,uint32_t part,uint32_t total) {
    uint8_t b[512],boot[512],mbr[512],zero[512]={0}; uint32_t spc=1,reserved=32,fats=2,fat_size=1,clusters; uint32_t i; uint64_t max_sector;
    vol.mounted=0;
    if(!dev||!dev->present||part<2048||total<131072U||(uint64_t)part+total>dev->sectors) return 0;
    max_sector=(uint64_t)part+total; if(max_sector>0x10000000ULL) return 0;
    if(total>2U*1024U*1024U) spc=8;
    for(i=0;i<16;i++) {
        uint32_t data,needed;
        if((uint64_t)reserved+(uint64_t)fats*fat_size>=total) return 0;
        data=total-reserved-fats*fat_size;
        clusters=data/spc;
        needed=((clusters+2U)*4U+511U)/512U;
        if(needed<=fat_size) break;
        fat_size=needed;
    }
    clusters=(total-reserved-fats*fat_size)/spc;
    if((uint64_t)(clusters+2U)*4ULL>(uint64_t)fat_size*512ULL) return 0;
    if(clusters<65525U || clusters>0x0FFFFFF5U) return 0;
    report_progress(2,"Preparando setor de boot FAT32...");
    for(i=0;i<512;i++) b[i]=0;
    b[0]=0xEB;b[1]=0x58;b[2]=0x90;b[3]='W';b[4]='1';b[5]='2';b[6]='O';b[7]='S';b[8]=' ';b[9]=' ';b[10]=' ';
    wr16(b+11,512);b[13]=(uint8_t)spc;wr16(b+14,(uint16_t)reserved);b[16]=(uint8_t)fats;wr16(b+17,0);wr16(b+19,0);b[21]=0xF8;wr16(b+22,0);wr16(b+24,63);wr16(b+26,255);wr32(b+28,part);wr32(b+32,total);wr32(b+36,fat_size);wr16(b+40,0);wr16(b+42,0);wr32(b+44,2);wr16(b+48,1);wr16(b+50,6);b[64]=0x80;b[66]=0x29;wr32(b+67,0x1234ABCD);b[71]='W';b[72]='1';b[73]='2';b[74]='O';b[75]='S';b[76]=' ';b[77]=' ';b[78]=' ';b[79]=' ';b[80]=' ';b[81]=' ';b[82]='F';b[83]='A';b[84]='T';b[85]='3';b[86]='2';b[87]=' ';b[88]=' ';b[89]=' ';b[510]=0x55;b[511]=0xAA;
    for(i=0;i<512;i++) boot[i]=b[i];
    if(!w12_ata_write(dev,part,1,boot)) return 0;
    for(i=0;i<512;i++) b[i]=0;
    wr32(b,0x41615252);wr32(b+484,0x61417272);wr32(b+488,0xFFFFFFFFU);wr32(b+492,0xFFFFFFFFU);b[510]=0x55;b[511]=0xAA;
    if(!w12_ata_write(dev,part+1,1,b)) return 0;
    if(!w12_ata_write(dev,part+6,1,boot)) return 0;
    if(!w12_ata_write(dev,part+7,1,b)) return 0;
    report_progress(8,"Inicializando tabelas FAT32...");
    for(i=0;i<fat_size*fats;i++) {
        uint8_t zero[512]={0};
        if(!w12_ata_write(dev,part+reserved+i,1,zero)) return 0;
        if((i & 31U)==0U || i+1U==fat_size*fats)
            report_progress((uint8_t)(8U+(uint64_t)(i+1U)*24U/(fat_size*fats)),"Inicializando tabelas FAT32...");
    }
    for(i=0;i<fats;i++) {
        uint8_t first[512]={0};wr32(first,0x0FFFFFF8);wr32(first+4,0xFFFFFFFF);wr32(first+8,0x0FFFFFFF);
        if(!w12_ata_write(dev,part+reserved+i*fat_size,1,first)) return 0;
    }
    report_progress(34,"Inicializando diretorio raiz...");
    /* Initialize the root directory cluster to zero. */
    for(i=0;i<spc;i++) if(!w12_ata_write(dev,part+reserved+fats*fat_size+i,1,zero)) return 0;
    /* Create a conventional MBR primary FAT32 LBA partition. */
    if(!w12_ata_read(dev,0,1,mbr)) return 0;
    for(i=0;i<440;i++) mbr[i]=0;
    for(i=446;i<510;i++) mbr[i]=0;
    mbr[446]=0x80;mbr[450]=0x0C;mbr[451]=0xFE;mbr[452]=0xFF;mbr[453]=0xFF;mbr[454]=0xFF;
    wr32(mbr+454,part);wr32(mbr+458,total);mbr[510]=0x55;mbr[511]=0xAA;
    report_progress(36,"Finalizando volume FAT32...");
    if(!w12_ata_write(dev,0,1,mbr)||!w12_ata_flush(dev)) return 0;
    report_progress(38,"Volume FAT32 pronto.");
    return w12_fat32_mount(dev,part);
}
static int add_dir_entry(uint32_t dir,const uint8_t name[11],uint8_t attr,uint32_t cluster,uint32_t size) {
    uint32_t lba;uint16_t off;uint8_t e[32];
    if(!find_free_slot(dir,&lba,&off)||!disk_read(lba,1,sector_buf)) return 0;
    { unsigned i; for(i=0;i<32;i++)e[i]=0; }
    { unsigned i; for(i=0;i<11;i++)e[i]=name[i]; }
    e[11]=attr;dir_set_cluster(e,cluster);wr32(e+28,size);
    for(unsigned i=0;i<32;i++)sector_buf[off+i]=e[i];
    return disk_write(lba,1,sector_buf);
}
int w12_fat32_mkdir(const char *path) {
    uint32_t parent,cluster;uint8_t name[11],found[32];char longname[64];int fr;
    if(!vol.mounted||!resolve_parent(path,&parent,name,longname)) return 0;
    fr=find_entry(parent,name,found,NULL,NULL);
    if(fr==1) return (found[11]&ATTR_DIR)!=0;
    if(fr==0) return 0;
    cluster=alloc_cluster();if(!cluster) return 0;
    /* FAT directory convention: write '.' and '..' entries in the first sector. */
    {
        uint8_t buf[512]={0}, dot[11], dotdot[11];
        unsigned i;
        for(i=0;i<11;i++){dot[i]=' ';dotdot[i]=' ';}
        dot[0]='.';dotdot[0]='.';dotdot[1]='.';
        for(i=0;i<11;i++){buf[i]=dot[i];buf[32+i]=dotdot[i];}
        buf[11]=ATTR_DIR;dir_set_cluster(buf,cluster);
        buf[43]=ATTR_DIR;dir_set_cluster(buf+32,parent);
        if(!w12_ata_write(vol.dev,cluster_lba(cluster),(uint16_t)vol.sectors_per_cluster,zero_batch)) return 0;
        if(!disk_write(cluster_lba(cluster),1,buf)) return 0;
    }
    if(!write_lfn_chain(parent,name,longname)) return 0;
    if(!add_dir_entry(parent,name,ATTR_DIR,cluster,0)) return 0;
    return w12_ata_flush(vol.dev);
}
int w12_fat32_write_file(const char *path,const void *data,uint32_t size) {
    uint32_t parent,old_lba=0,cluster=0,first=0,remaining=size;uint16_t old_off=0;uint8_t name[11],e[32];char longname[64];const uint8_t *src=(const uint8_t*)data;int exists;
    uint32_t bytes_written=0, clusters_written=0;
    if(!vol.mounted||!data||!resolve_parent(path,&parent,name,longname)) return 0;
    exists=find_entry(parent,name,e,&old_lba,&old_off);
    if(exists==0) return 0;
    if(exists>0) { if(e[11]&ATTR_DIR) return 0; }
    while(remaining>0 || (size==0 && first==0)) {
        uint32_t c=alloc_cluster(),take=remaining;
        uint8_t *cluster_buffer=cluster_io_buf;
        uint32_t j;
        if(!c) return 0;
        if(!first) first=c; else if(!fat_set(cluster,c)) return 0;
        cluster=c;
        if(take>vol.sectors_per_cluster*512U) take=vol.sectors_per_cluster*512U;
        for(j=0;j<vol.sectors_per_cluster*512U;j++) cluster_buffer[j]=0;
        for(j=0;j<take;j++) cluster_buffer[j]=src[j];
        if(!disk_write(cluster_lba(c),(uint8_t)vol.sectors_per_cluster,cluster_buffer)) return 0;
        src+=take;remaining-=take;
        bytes_written+=take;
        clusters_written++;
        if(size && write_progress_status && write_progress_end>write_progress_start &&
           ((clusters_written&3U)==0U || bytes_written>=size)) {
            uint64_t span=(uint64_t)(write_progress_end-write_progress_start);
            uint8_t pct=(uint8_t)(write_progress_start+(bytes_written*span)/size);
            if(pct>write_progress_end) pct=write_progress_end;
            report_progress(pct,write_progress_status);
        }
        if(size==0) break;
    }
    if(exists>0) {
        if(!disk_read(old_lba,1,sector_buf)) return 0;
        for(unsigned i=0;i<32;i++) e[i]=sector_buf[old_off+i];
        { uint32_t old_cluster=dir_first_cluster(e);
          dir_set_cluster(e,first);wr32(e+28,size);
          for(unsigned i=0;i<32;i++) sector_buf[old_off+i]=e[i];
          if(!disk_write(old_lba,1,sector_buf)) return 0;
          free_chain(old_cluster);
        }
        return w12_ata_flush(vol.dev);
    }
    if(!write_lfn_chain(parent,name,longname)) return 0;
    if(!add_dir_entry(parent,name,0x20,first,size)) return 0;
    return w12_ata_flush(vol.dev);
}
int w12_fat32_read_file(const char *path,void *data,uint32_t cap,uint32_t *out_size) {
    uint32_t parent,c;uint8_t name[11],e[32];char longname[64];uint32_t size,first,remaining;uint8_t *dst=(uint8_t*)data;
    if(out_size)*out_size=0;
    if(!vol.mounted||!data||!resolve_parent(path,&parent,name,longname)||find_entry(parent,name,e,NULL,NULL)!=1||(e[11]&ATTR_DIR)) return 0;
    size=rd32(e+28);if(size>cap) return 0;first=dir_first_cluster(e);remaining=size;c=first;
    while(remaining>0) {
        uint32_t s; if(c<2||c>=vol.cluster_count+2) return 0;
        for(s=0;s<vol.sectors_per_cluster&&remaining>0;s++) {
            uint32_t take=remaining>512?512:remaining;
            if(!disk_read(cluster_lba(c)+s,1,sector_buf)) return 0;
            for(unsigned j=0;j<take;j++) dst[j]=sector_buf[j];
            dst+=take;remaining-=take;
        }
        if(remaining) { c=fat_get(c); if(c>=0x0FFFFFF8U||c<2) return 0; }
    }
    if(out_size) *out_size=size;
    return 1;
}
int w12_fat32_exists(const char *path) {
    uint32_t parent;uint8_t name[11],e[32];char longname[64];
    return vol.mounted&&resolve_parent(path,&parent,name,longname)&&find_entry(parent,name,e,NULL,NULL)==1;
}
int w12_fat32_list(const char *path,char names[][13],uint8_t *attrs,int max) {
    uint32_t dir,c,guard=0;int count=0;
    if(!vol.mounted||!resolve_dir(path,&dir)||!names||max<=0) return -1;
    c=dir;
    while(c>=2&&c<vol.cluster_count+2&&guard++<vol.cluster_count&&count<max) {
        uint32_t s;
        for(s=0;s<vol.sectors_per_cluster&&count<max;s++) {
            if(!disk_read(cluster_lba(c)+s,1,sector_buf)) return -1;
            for(unsigned off=0;off<512&&count<max;off+=32) {
                uint8_t *e=sector_buf+off;int n=0,j;
                if(e[0]==0) return count;
                if(e[0]==0xE5||e[11]==ATTR_LFN||(e[11]&0x08)||(e[0]=='.')) continue;
                for(j=0;j<8&&e[j]!=' ';j++) names[count][n++]=(char)e[j];
                if(e[8]!=' ') { names[count][n++]='.';for(j=8;j<11&&e[j]!=' ';j++)names[count][n++]=(char)e[j]; }
                names[count][n]=0;if(attrs)attrs[count]=e[11];count++;
            }
        }
        c=fat_get(c);if(c>=0x0FFFFFF8U||c<2)break;
    }
    return count;
}
int w12_fat32_is_mounted(void) { return vol.mounted; }
uint32_t w12_fat32_free_clusters(void) { uint32_t c,n=0; if(!vol.mounted)return 0;for(c=2;c<vol.cluster_count+2;c++)if(fat_get(c)==0)n++;return n; }
