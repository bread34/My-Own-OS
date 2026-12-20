#ifndef KERNEL_IDT_H
#define KERNEL_IDT_H
#include <kernel/types.h>
#define IDT_ENTRIES      256
#define GATE_INTERRUPT   0x8E     
#define GATE_USER_INT    0xEE     
void idt_set_gate(uint8_t vec, uint64_t handler, uint8_t ist, uint8_t type_attr);
void idt_init(void);
void idt_load(void);              
#endif 
