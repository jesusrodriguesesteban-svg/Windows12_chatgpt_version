#include "w12_apps.h"
#include <stddef.h>

static uint32_t fnv1a(const uint8_t *p,uint32_t n) {
    uint32_t h=2166136261U,i;
    for(i=0;i<n;i++){h^=p[i];h*=16777619U;}
    return h;
}
int w12_exr_validate(const void *data,uint32_t size,uint8_t *app_id) {
    const uint8_t *p=(const uint8_t*)data;uint32_t payload,check;
    if(!p||size<12||p[0]!='E'||p[1]!='X'||p[2]!='R'||p[3]!='1'||p[4]!=1) return 0;
    payload=(uint32_t)p[6]|((uint32_t)p[7]<<8);
    check=(uint32_t)p[8]|((uint32_t)p[9]<<8)|((uint32_t)p[10]<<16)|((uint32_t)p[11]<<24);
    if(payload>size-12 || payload==0 || fnv1a(p+12,payload)!=check) return 0;
    if(p[5]<1||p[5]>5) return 0;
    /* Current EXR bytecode is a constrained builtin-dispatch ABI: opcode 0x01 + END. */
    if(payload!=2 || p[12]!=0x01 || p[13]!=0xFF) return 0;
    if(app_id)*app_id=p[5];
    return 1;
}
int w12_exr_make_builtin(uint8_t id,uint8_t *out,uint32_t cap,uint32_t *size) {
    uint32_t h=2166136261U;
    if(!out||cap<14||id<1||id>5)return 0;
    h^=0x01;h*=16777619U;h^=0xFF;h*=16777619U;
    out[0]='E';out[1]='X';out[2]='R';out[3]='1';out[4]=1;out[5]=id;out[6]=2;out[7]=0;
    out[8]=(uint8_t)h;out[9]=(uint8_t)(h>>8);out[10]=(uint8_t)(h>>16);out[11]=(uint8_t)(h>>24);out[12]=0x01;out[13]=0xFF;
    if(size) *size=14;
    return 1;
}
