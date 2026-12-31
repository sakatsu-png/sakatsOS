#ifndef IDT_H
#define IDT_H

#include <stdint.h>

void pic_init(void);
void timer_init(uint32_t frequency);
void idt_init(void);

#endif

