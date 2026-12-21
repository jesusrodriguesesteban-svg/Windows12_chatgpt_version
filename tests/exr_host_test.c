#include "w12_apps.h"
#include <stdint.h>
#include <stdio.h>

int main(void) {
    uint8_t data[64], id=0;
    uint32_t size=0;
    int app;
    for (app=1; app<=5; ++app) {
        if (!w12_exr_make_builtin((uint8_t)app,data,sizeof(data),&size)) {
            fprintf(stderr,"FAIL: build EXR id %d\n",app); return 1;
        }
        if (!w12_exr_validate(data,size,&id) || id!=(uint8_t)app) {
            fprintf(stderr,"FAIL: validate EXR id %d\n",app); return 1;
        }
    }
    if (w12_exr_make_builtin(6,data,sizeof(data),&size)) {
        fprintf(stderr,"FAIL: unexpected EXR id 6\n"); return 1;
    }
    if (!w12_exr_make_builtin(5,data,sizeof(data),&size)) return 1;
    data[12] = 0x02;
    if (w12_exr_validate(data,size,&id)) {
        fprintf(stderr,"FAIL: invalid format EXR payload accepted\n"); return 1;
    }
    puts("PASS: EXR1 validator and built-in dispatcher accept FORMAT.EXR id 5 and reject invalid ids/payloads.");
    return 0;
}
