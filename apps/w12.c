#include "w12_apps.h"
#include "w12_pack.h"
#include "w12_fat32.h"
#include <stddef.h>

static void copy(char*d,uint32_t cap,const char*s){uint32_t i=0;if(!cap)return;while(s[i]&&i<cap-1){d[i]=s[i];i++;}d[i]=0;}
static int ends_w12(const char*s){uint32_t n=0;while(s[n])n++;return n>=4 && s[n-4]=='.' && ((s[n-3]=='w'||s[n-3]=='W')&&(s[n-2]=='1')&&(s[n-1]=='2'));}
static w12_blob_t get_blob(const char *name) { return w12_pack_find(name); }
int w12_w12_load_page(const char *domain,char *title,uint32_t title_cap,char *body,uint32_t body_cap,char *link,uint32_t link_cap,char *link_label,uint32_t label_cap) {
    char filename[32],path[64];uint8_t data[1024];uint32_t size=0,i=0,bi=0;w12_blob_t blob;int got=0;
    if(!domain||!title||!body||!link||!link_label) return 0;
    copy(filename,sizeof(filename),domain);
    if(!ends_w12(filename)) {
        uint32_t n=0;while(filename[n])n++;
        if(n>25) return 0;
        filename[n++]='.';filename[n++]='W';filename[n++]='1';filename[n++]='2';filename[n]=0;
    }
    for(i=0;filename[i];i++) if(filename[i]>='a'&&filename[i]<='z')filename[i]-=32;
    path[0]='/';path[1]='W';path[2]='I';path[3]='N';path[4]='D';path[5]='O';path[6]='W';path[7]='S';path[8]='1';path[9]='2';path[10]='/';path[11]='S';path[12]='I';path[13]='T';path[14]='E';path[15]='S';path[16]='/';copy(path+17,sizeof(path)-17,filename);
    /* The Live/installed boot package is cached in RAM at boot. Prefer it so
       navigation never blocks on synchronous ATA reads for built-in pages. */
    blob=get_blob(filename);
    if(blob.data&&blob.size<sizeof(data)){for(i=0;i<blob.size;i++)data[i]=blob.data[i];size=blob.size;got=1;}
    if(!got && w12_fat32_is_mounted()) got=w12_fat32_read_file(path,data,sizeof(data)-1,&size);
    if(!got)return 0;
    data[size]=0;
    copy(title,title_cap,"W12 PAGE");copy(body,body_cap,"");copy(link,link_cap,"");copy(link_label,label_cap,"");
    i=0;
    while(i<size) {
        char line[180];uint32_t n=0;
        while(i<size&&data[i]!='\n'&&n<sizeof(line)-1)line[n++]=(char)data[i++];
        if(i<size&&data[i]=='\n')i++;
        line[n]=0;
        if(line[0]=='T'&&line[1]=='I'&&line[2]=='T'&&line[3]=='L'&&line[4]=='E'&&line[5]=='=') copy(title,title_cap,line+6);
        else if(line[0]=='L'&&line[1]=='I'&&line[2]=='N'&&line[3]=='K'&&line[4]=='=') {
            uint32_t k=5;while(line[k]&&line[k]!='|')k++;
            if(line[k]=='|') {line[k]=0;copy(link,link_cap,line+5);copy(link_label,label_cap,line+k+1);}
        } else if(line[0] && line[0]!='#') {
            uint32_t j=0;while(line[j]&&bi+1<body_cap)body[bi++]=line[j++];
            if(bi+1<body_cap)body[bi++]='\n';
        }
    }
    if(body_cap)body[bi<body_cap?bi:body_cap-1]=0;
    return 1;
}
