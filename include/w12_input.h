#ifndef W12_INPUT_H
#define W12_INPUT_H
#include <stdint.h>
typedef struct { uint8_t source; uint8_t data; } w12_input_event_t;
void w12_input_init(void);
int w12_input_pop(w12_input_event_t *event);
uint64_t w12_input_ticks(void);
int w12_input_mouse_present(void);
#endif
