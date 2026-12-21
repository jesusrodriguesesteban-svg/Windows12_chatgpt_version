#ifndef W12_APPS_H
#define W12_APPS_H
#include <stdint.h>
int w12_exr_validate(const void *data, uint32_t size, uint8_t *app_id);
int w12_exr_make_builtin(uint8_t app_id, uint8_t *out, uint32_t capacity, uint32_t *size);
int w12_w12_load_page(const char *domain, char *title, uint32_t title_cap, char *body, uint32_t body_cap, char *link, uint32_t link_cap, char *link_label, uint32_t label_cap);
#endif
