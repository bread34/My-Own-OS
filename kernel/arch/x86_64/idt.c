#include <stdint.h>
#define SEL_KCODE      0x08
#define GATE_INTERRUPT 0x8E     
#define GATE_USER_INT  0xEE     
#define STUB_SIZE      16
#define IDT_ENTRIES    256
struct idt_entry {
    uint16_t off_lo;
    uint16_t sel;
    uint8_t  ist;
    uint8_t  type_attr;
    uint16_t off_mid;
    uint32_t off_hi;
    uint32_t zero;
} __attribute__((packed));
struct idtr {
    uint16_t limit;
    uint64_t base;
} __attribute__((packed));
extern char isr_stubs[];
static struct idt_entry idt[IDT_ENTRIES] __attribute__((aligned(16)));
void idt_set_gate(uint8_t vec, uint64_t handler, uint8_t ist, uint8_t type_attr)
{
    idt[vec].off_lo    = (uint16_t)(handler & 0xFFFF);
    idt[vec].sel       = SEL_KCODE;
    idt[vec].ist       = ist & 7;
    idt[vec].type_attr = type_attr;
    idt[vec].off_mid   = (uint16_t)((handler >> 16) & 0xFFFF);
    idt[vec].off_hi    = (uint32_t)(handler >> 32);
    idt[vec].zero      = 0;
}
void idt_load(void)
{
    struct idtr idtr = { (uint16_t)(sizeof(idt) - 1), (uint64_t)idt };
    __asm__ volatile("lidt %0" : : "m"(idtr) : "memory");
}
void idt_init(void)
{
    for (int vec = 0; vec < IDT_ENTRIES; vec++) {
        uint64_t handler = (uint64_t)isr_stubs + (uint64_t)vec * STUB_SIZE;
        uint8_t type = GATE_INTERRUPT;
        uint8_t ist = 0;
        if (vec == 3)            
            type = GATE_USER_INT;
        if (vec == 8)            
            ist = 1;
        idt_set_gate((uint8_t)vec, handler, ist, type);
    }
    idt_load();
}
