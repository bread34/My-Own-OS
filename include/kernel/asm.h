#ifndef KERNEL_ASM_H
#define KERNEL_ASM_H
#include <kernel/types.h>
#define RFLAGS_IF  (1ULL << 9)
void     outb(uint16_t port, uint8_t val);
uint8_t  inb(uint16_t port);
void     outw(uint16_t port, uint16_t val);
uint16_t inw(uint16_t port);
void     outl(uint16_t port, uint32_t val);
uint32_t inl(uint16_t port);
void     io_wait(void);
uint64_t rdmsr(uint32_t msr);
void     wrmsr(uint32_t msr, uint64_t val);
uint64_t read_cr0(void);
uint64_t read_cr2(void);
uint64_t read_cr3(void);
uint64_t read_cr4(void);
void     write_cr0(uint64_t v);
void     write_cr3(uint64_t v);
void     write_cr4(uint64_t v);
void     invlpg(uintptr_t va);
void     tlb_flush_all(void);
void     cpuid(uint32_t leaf, uint32_t sub, uint32_t *a, uint32_t *b, uint32_t *c, uint32_t *d);
uint64_t rdtsc(void);
void     cli(void);
void     sti(void);
void     hlt(void);
void     pause(void);
uint64_t read_rflags(void);
uint64_t irq_save(void);                 
void     irq_restore(uint64_t flags);    
void     halt_forever(void) NORETURN;
#endif 
