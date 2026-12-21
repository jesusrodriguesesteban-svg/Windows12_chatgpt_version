#include "w12_input.h"
#include <stdint.h>
#include <stddef.h>

struct idt_entry { uint16_t off_lo, selector; uint8_t ist, type; uint16_t off_mid; uint32_t off_hi, zero; } __attribute__((packed));
struct idt_ptr { uint16_t limit; uint64_t base; } __attribute__((packed));
static struct idt_entry idt[256] __attribute__((aligned(16)));
extern void *w12_isr_table[256];

#define QSIZE 256U
static volatile w12_input_event_t queue[QSIZE];
static volatile uint32_t qhead, qtail;
static volatile uint64_t timer_ticks;
static int mouse_present;

static inline uint8_t inb(uint16_t p) { uint8_t v; __asm__ volatile("inb %1,%0":"=a"(v):"Nd"(p)); return v; }
static inline void outb(uint16_t p,uint8_t v) { __asm__ volatile("outb %0,%1"::"a"(v),"Nd"(p)); }
static void io_wait(void) { outb(0x80,0); }
static void lidt(void *p) { __asm__ volatile("lidt (%0)"::"r"(p)); }
static void queue_push(uint8_t src,uint8_t val) {
    uint32_t n=(qhead+1U)&(QSIZE-1U);
    if(n==qtail) return;
    queue[qhead].source=src;queue[qhead].data=val;qhead=n;
}
static int wait_input_clear(void) { unsigned i;for(i=0;i<100000;i++)if(!(inb(0x64)&2))return 1;return 0; }
static int wait_output_full(void) { unsigned i;for(i=0;i<100000;i++)if(inb(0x64)&1)return 1;return 0; }
static void kbc_cmd(uint8_t c) { if(wait_input_clear()) outb(0x64,c); }
static void kbc_data(uint8_t d) { if(wait_input_clear()) outb(0x60,d); }
static int mouse_write(uint8_t d) {
    if(!wait_input_clear())return 0;outb(0x64,0xD4);
    if(!wait_input_clear())return 0;outb(0x60,d);
    if(!wait_output_full())return 0;return inb(0x60)==0xFA;
}
static void pic_remap(void) {
    uint8_t a=inb(0x21),b=inb(0xA1);
    outb(0x20,0x11);io_wait();outb(0xA0,0x11);io_wait();
    outb(0x21,0x20);io_wait();outb(0xA1,0x28);io_wait();
    outb(0x21,0x04);io_wait();outb(0xA1,0x02);io_wait();
    outb(0x21,0x01);io_wait();outb(0xA1,0x01);io_wait();
    (void)a;(void)b;
    outb(0x21,0xF8); /* IRQ0 timer, IRQ1 keyboard, IRQ2 cascade */
    outb(0xA1,0xEF); /* IRQ12 PS/2 mouse */
}
static void pit_init(void) {
    uint16_t divisor=(uint16_t)(1193182U/100U);
    outb(0x43,0x36);outb(0x40,(uint8_t)divisor);outb(0x40,(uint8_t)(divisor>>8));
}
static void ps2_init(void) {
    uint8_t cfg=0;
    kbc_cmd(0xAD);kbc_cmd(0xA7);
    while(inb(0x64)&1)(void)inb(0x60);
    kbc_cmd(0x20);
    if(wait_output_full()) cfg=inb(0x60);
    cfg=(uint8_t)((cfg|0x03U)&~0x30U); /* IRQs on; both PS/2 clocks enabled */
    kbc_cmd(0x60);kbc_data(cfg);
    kbc_cmd(0xAE);kbc_cmd(0xA8);
    if(wait_input_clear()) { outb(0x60,0xF6); if(wait_output_full()) (void)inb(0x60); }
    mouse_present=mouse_write(0xF4);
}
void w12_isr_dispatch(uint64_t vector,uint64_t error,uint64_t rip) {
    (void)error;(void)rip;
    if(vector<32) {
        /* Fatal CPU exception: stop cleanly instead of returning into a fault loop. */
        __asm__ volatile("cli");
        for(;;) __asm__ volatile("hlt");
    }
    if(vector==32) timer_ticks++;
    else if(vector==33) queue_push(1,inb(0x60));
    else if(vector==44) queue_push(2,inb(0x60));
    if(vector>=40&&vector<=47) outb(0xA0,0x20);
    if(vector>=32&&vector<=47) outb(0x20,0x20);
}
void w12_input_init(void) {
    struct idt_ptr ptr;unsigned i;uint16_t cs;
    qhead=qtail=0;timer_ticks=0;mouse_present=0;
    __asm__ volatile("mov %%cs,%0" : "=r"(cs));
    for(i=0;i<256;i++) {
        uint64_t a=(uint64_t)w12_isr_table[i];
        idt[i].off_lo=(uint16_t)a;idt[i].selector=cs;idt[i].ist=0;idt[i].type=0x8E;
        idt[i].off_mid=(uint16_t)(a>>16);idt[i].off_hi=(uint32_t)(a>>32);idt[i].zero=0;
    }
    ptr.limit=(uint16_t)(sizeof(idt)-1);ptr.base=(uint64_t)&idt[0];
    __asm__ volatile("cli");lidt(&ptr);pic_remap();pit_init();ps2_init();
    __asm__ volatile("sti");
}
int w12_input_pop(w12_input_event_t *e) {
    uint32_t t;
    if(!e) return 0;
    t=qtail;if(t==qhead)return 0;
    e->source=queue[t].source;e->data=queue[t].data;qtail=(t+1U)&(QSIZE-1U);return 1;
}
uint64_t w12_input_ticks(void) { return timer_ticks; }
int w12_input_mouse_present(void) { return mouse_present; }
