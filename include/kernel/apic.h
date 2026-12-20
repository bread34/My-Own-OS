#ifndef KERNEL_APIC_H
#define KERNEL_APIC_H
#include <kernel/types.h>
int      apic_init(void);            
void     apic_init_ap(void);         
uint32_t lapic_id(void);
void     lapic_eoi(void);
void     lapic_send_init(uint32_t apic_id);
void     lapic_send_sipi(uint32_t apic_id, uint8_t vector);
void     lapic_timer_periodic(uint32_t hz, uint8_t vec);
void     lapic_timer_oneshot(uint64_t us, uint8_t vec);
void     lapic_timer_stop(void);
int      ioapic_route(uint8_t irq, uint8_t vec, uint32_t dest);
int      ioapic_mask(uint8_t irq);
#endif 
