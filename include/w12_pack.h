#ifndef W12_PACK_H
#define W12_PACK_H
#include <stdint.h>
typedef struct { const uint8_t *data; uint32_t size; } w12_blob_t;
struct limine_file;
struct limine_module_response;
void w12_pack_init(struct limine_module_response *response);
w12_blob_t w12_pack_find(const char *name);
int w12_pack_image(const uint8_t **data, uint32_t *size);
int w12_pack_ready(void);
#endif
