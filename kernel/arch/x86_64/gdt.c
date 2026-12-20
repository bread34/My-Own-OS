#include <stddef.h>
#include <stdint.h>
extern void kpanic(const char *fmt, ...) __attribute__((noreturn));
#define MAX_CPUS        16
#define IST_STACK_SIZE  8192
#define SEL_KCODE  0x08
#define SEL_KDATA  0x10
#define SEL_TSS    0x30
#define GDT_ENTRIES 8   
struct tss {
    uint32_t reserved0;
    uint64_t rsp[3];
    uint64_t reserved1;
    uint64_t ist[7];
    uint64_t reserved2;
    uint16_t reserved3;
    uint16_t iomap_base;
} __attribute__((packed));
struct gdtr {
    uint16_t limit;
    uint64_t base;
} __attribute__((packed));
static uint64_t gdt[MAX_CPUS][GDT_ENTRIES] __attribute__((aligned(16)));
static struct tss tss[MAX_CPUS] __attribute__((aligned(16)));
static uint8_t df_stack[MAX_CPUS][IST_STACK_SIZE] __attribute__((aligned(16)));
static void make_tss_desc(uint64_t base, uint32_t limit, uint64_t *lo, uint64_t *hi)
{
    *lo = (uint64_t)(limit & 0xFFFF)
        | ((base & 0xFFFFFF) << 16)
        | (0x89ULL << 40)                         
        | ((uint64_t)((limit >> 16) & 0xF) << 48)
        | (((base >> 24) & 0xFF) << 56);
    *hi = base >> 32;
}
void gdt_init(uint32_t cpu)
{
    if (cpu >= MAX_CPUS)
        kpanic("gdt_init: cpu index %u out of range", cpu);
    uint64_t *g = gdt[cpu];
    struct tss *t = &tss[cpu];
    g[0] = 0;
    g[1] = 0x00AF9A000000FFFFULL;   
    g[2] = 0x00CF92000000FFFFULL;   
    g[3] = 0x00CFFA000000FFFFULL;   
    g[4] = 0x00CFF2000000FFFFULL;   
    g[5] = 0x00AFFA000000FFFFULL;   
    for (size_t i = 0; i < sizeof(*t); i++)
        ((uint8_t *)t)[i] = 0;
    t->ist[0] = (uint64_t)&df_stack[cpu][IST_STACK_SIZE];
    t->iomap_base = sizeof(*t);     
    make_tss_desc((uint64_t)t, sizeof(*t) - 1, &g[6], &g[7]);
    struct gdtr gdtr = { (uint16_t)(sizeof(gdt[0]) - 1), (uint64_t)g };
    __asm__ volatile(
        "lgdt %0\n\t"
        "pushq %1\n\t"                  
        "leaq 1f(%%rip), %%rax\n\t"
        "pushq %%rax\n\t"               
        "lretq\n"                       
        "1:\n\t"
        "movw %2, %%ax\n\t"
        "movw %%ax, %%ds\n\t"
        "movw %%ax, %%es\n\t"
        "movw %%ax, %%ss\n\t"
        "movw %3, %%ax\n\t"
        "ltr %%ax"
        :
        : "m"(gdtr), "i"(SEL_KCODE), "i"(SEL_KDATA), "i"(SEL_TSS)
        : "rax", "memory");
}
void gdt_set_rsp0(uint32_t cpu, uint64_t rsp0)
{
    if (cpu < MAX_CPUS)
        tss[cpu].rsp[0] = rsp0;
}
