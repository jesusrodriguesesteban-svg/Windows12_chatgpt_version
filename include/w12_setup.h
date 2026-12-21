#ifndef W12_SETUP_H
#define W12_SETUP_H
#include <stdint.h>
typedef void (*w12_setup_progress_fn)(uint8_t percent, const char *status);
void w12_setup_set_progress_callback(w12_setup_progress_fn callback);
void w12_setup_probe(void);
int w12_setup_has_disk(void);
const char *w12_setup_disk_model(void);
uint64_t w12_setup_disk_mib(void);
int w12_setup_install(void);
int w12_setup_reset_installation(void);
const char *w12_setup_status(void);
int w12_setup_installed(void);
void w12_setup_set_locale(uint8_t language, uint8_t keyboard, uint8_t region);
int w12_setup_load_locale(uint8_t *language, uint8_t *keyboard, uint8_t *region);
int w12_setup_oobe_done(void);
int w12_setup_load_username(char *dst, uint32_t capacity);
int w12_setup_finish_oobe(const char *username, uint8_t local_only);
#endif
