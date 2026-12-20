#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
extern void klog(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
extern void kpanic(const char *fmt, ...) __attribute__((format(printf, 1, 2), noreturn));
extern void *memcpy(void *dst, const void *src, size_t n);
extern void *phys_to_virt(uint64_t pa);
extern void mminit_lowmap(int enable);
extern uint64_t mminit_kernel_pml4_phys(void);
extern void gdt_init(uint32_t cpu);
extern void gdt_set_rsp0(uint32_t cpu, uint64_t rsp0);
extern void idt_load(void);
extern uint32_t acpi_madt_cpu_count(void);
extern int acpi_madt_cpu(uint32_t i, uint32_t *apic_id);
extern uint32_t lapic_id(void);
extern void apic_init_ap(void);
extern void lapic_send_init(uint32_t apic_id);
extern void lapic_send_sipi(uint32_t apic_id, uint8_t vector);
extern void hpet_delay_us(uint64_t us);
extern uint64_t rdmsr(uint32_t msr);
extern void wrmsr(uint32_t msr, uint64_t val);
extern void hlt(void);
extern void syscall_entry(void);
#define MAX_CPUS        16
#define CPU_STACK_SIZE  16384
#define MSR_EFER            0xC0000080
#define MSR_STAR            0xC0000081
#define MSR_LSTAR           0xC0000082
#define MSR_SFMASK          0xC0000084
#define MSR_GS_BASE         0xC0000101
#define MSR_KERNEL_GS_BASE  0xC0000102
#define EFER_SCE   (1ULL << 0)
#define EFER_LME   (1ULL << 8)
#define EFER_NXE   (1ULL << 11)
#define SYSCALL_FMASK  0x44700ULL
struct percpu {
    uint64_t self;              
    uint64_t kernel_rsp;        
    uint64_t user_rsp;          
    uint32_t cpu_index;         
    uint32_t apic_id;           
    uint64_t current_thread;    
    uint64_t reserved[3];       
};
_Static_assert(offsetof(struct percpu, kernel_rsp) == 8, "syscall_entry.asm depends on this");
_Static_assert(offsetof(struct percpu, user_rsp) == 16, "syscall_entry.asm depends on this");
_Static_assert(offsetof(struct percpu, cpu_index) == 24, "smp_current_cpu() depends on this");
static struct percpu percpu[MAX_CPUS] __attribute__((aligned(64)));
static uint8_t cpu_stacks[MAX_CPUS][CPU_STACK_SIZE] __attribute__((aligned(16)));
static volatile uint32_t ap_ready[MAX_CPUS];
static uint32_t cpus_online = 1;                
static inline uint64_t stack_top(uint32_t idx)
{
    return (uint64_t)&cpu_stacks[idx][CPU_STACK_SIZE];
}
uint32_t smp_current_cpu(void)
{
    uint32_t v;
    __asm__ volatile("movl %%gs:24, %0" : "=r"(v));
    return v;
}
struct percpu *this_cpu(void)
{
    struct percpu *p;
    __asm__ volatile("movq %%gs:0, %0" : "=r"(p));
    return p;
}
uint32_t smp_cpu_count(void)
{
    return __atomic_load_n(&cpus_online, __ATOMIC_ACQUIRE);
}
static void cpu_setup(uint32_t idx)
{
    struct percpu *pc = &percpu[idx];
    pc->self = (uint64_t)pc;
    pc->cpu_index = idx;
    pc->kernel_rsp = stack_top(idx);
    gdt_set_rsp0(idx, pc->kernel_rsp);
    wrmsr(MSR_GS_BASE, (uint64_t)pc);
    wrmsr(MSR_KERNEL_GS_BASE, 0);
    wrmsr(MSR_EFER, rdmsr(MSR_EFER) | EFER_SCE);
    wrmsr(MSR_STAR, ((uint64_t)0x18 << 48) | ((uint64_t)0x08 << 32));
    wrmsr(MSR_LSTAR, (uint64_t)syscall_entry);
    wrmsr(MSR_SFMASK, SYSCALL_FMASK);
}
void smp_init_bsp(void)
{
    cpu_setup(0);
    klog("smp: BSP per-CPU data at %p, syscall entry armed\n", (void *)&percpu[0]);
}
#define TRAMP_BASE        0x9000        
#define TRAMP_OFF_DATA    0x0800        
#define TRAMP_PHYS_CR3    0x9800        
#define TRAMP_PHYS_EFER   0x9804        
#define TRAMP_PHYS_STACK  0x9808        
#define TRAMP_PHYS_ENTRY  0x9810        
#define TRAMP_PHYS_CPU    0x9818        
#define XSTR(x) #x
#define STR(x)  XSTR(x)
__asm__(
    ".pushsection .text.ap_trampoline, \"ax\"\n"
    ".balign 16\n"
    ".globl ap_trampoline_start\n"
    "ap_trampoline_start:\n"
    ".Ltramp_start:\n"
    ".code16\n"
    "    cli\n"
    "    cld\n"
    "    movw %cs, %ax\n"
    "    movw %ax, %ds\n"
    "    lgdtl .Ltramp_gdtr - .Ltramp_start\n"
    "    movl %cr0, %eax\n"
    "    orl $1, %eax\n"                                    
    "    movl %eax, %cr0\n"
    "    ljmpl $0x08, $(.Ltramp_pm - .Ltramp_start + " STR(TRAMP_BASE) ")\n"
    ".code32\n"
    ".Ltramp_pm:\n"
    "    movw $0x10, %ax\n"
    "    movw %ax, %ds\n"
    "    movw %ax, %es\n"
    "    movw %ax, %fs\n"
    "    movw %ax, %gs\n"
    "    movw %ax, %ss\n"
    "    movl %cr4, %eax\n"
    "    orl $0x20, %eax\n"                                 
    "    movl %eax, %cr4\n"
    "    movl " STR(TRAMP_PHYS_CR3) ", %eax\n"
    "    movl %eax, %cr3\n"
    "    movl $0xC0000080, %ecx\n"                          
    "    movl " STR(TRAMP_PHYS_EFER) ", %eax\n"
    "    xorl %edx, %edx\n"
    "    wrmsr\n"
    "    movl %cr0, %eax\n"
    "    orl $0x80010001, %eax\n"                           
    "    movl %eax, %cr0\n"
    "    ljmpl $0x18, $(.Ltramp_lm - .Ltramp_start + " STR(TRAMP_BASE) ")\n"
    ".code64\n"
    ".Ltramp_lm:\n"
    "    xorl %eax, %eax\n"
    "    movw %ax, %ds\n"
    "    movw %ax, %es\n"
    "    movw %ax, %fs\n"
    "    movw %ax, %gs\n"
    "    movw %ax, %ss\n"
    "    movq " STR(TRAMP_PHYS_STACK) ", %rsp\n"
    "    movq " STR(TRAMP_PHYS_CPU) ", %rdi\n"
    "    movq " STR(TRAMP_PHYS_ENTRY) ", %rax\n"
    "    xorl %ebp, %ebp\n"
    "    jmp *%rax\n"                                       
    ".org .Ltramp_start + " STR(TRAMP_OFF_DATA) "\n"
    "    .long 0\n"                                         
    "    .long 0\n"                                         
    "    .quad 0\n"                                         
    "    .quad 0\n"                                         
    "    .quad 0\n"                                         
    ".Ltramp_gdt:\n"
    "    .quad 0\n"
    "    .quad 0x00CF9A000000FFFF\n"
    "    .quad 0x00CF92000000FFFF\n"
    "    .quad 0x00AF9A000000FFFF\n"
    ".Ltramp_gdtr:\n"                                       
    "    .word 4 * 8 - 1\n"
    "    .long .Ltramp_gdt - .Ltramp_start + " STR(TRAMP_BASE) "\n"
    ".balign 16\n"
    ".globl ap_trampoline_end\n"
    "ap_trampoline_end:\n"
    ".code64\n"
    ".popsection\n"
);
extern char ap_trampoline_start[];
extern char ap_trampoline_end[];
void ap_entry(uint64_t cpu_index)
{
    uint32_t idx = (uint32_t)cpu_index;
    gdt_init(idx);          
    idt_load();
    cpu_setup(idx);
    apic_init_ap();
    percpu[idx].apic_id = lapic_id();
    klog("smp: CPU %u (APIC id %u) online\n", idx, percpu[idx].apic_id);
    __atomic_add_fetch(&cpus_online, 1, __ATOMIC_SEQ_CST);
    __atomic_store_n(&ap_ready[idx], 1, __ATOMIC_RELEASE);
    for (;;)
        hlt();
}
static int start_ap(uint32_t idx, uint32_t apic_id)
{
    size_t size = (size_t)(ap_trampoline_end - ap_trampoline_start);
    uint64_t pml4 = mminit_kernel_pml4_phys();
    if (size > 0x1000 - 1 || size < TRAMP_OFF_DATA)
        kpanic("smp: trampoline size %lu does not fit its page", (uint64_t)size);
    if (pml4 >> 32)
        return -1;                      
    uint8_t *t = phys_to_virt(TRAMP_BASE);
    memcpy(t, ap_trampoline_start, size);
    *(uint32_t *)(t + (TRAMP_PHYS_CR3 - TRAMP_BASE))   = (uint32_t)pml4;
    *(uint32_t *)(t + (TRAMP_PHYS_EFER - TRAMP_BASE))  =
        (uint32_t)((rdmsr(MSR_EFER) & (EFER_SCE | EFER_NXE)) | EFER_LME);
    *(uint64_t *)(t + (TRAMP_PHYS_STACK - TRAMP_BASE)) = stack_top(idx) - 8;  
    *(uint64_t *)(t + (TRAMP_PHYS_ENTRY - TRAMP_BASE)) = (uint64_t)ap_entry;
    *(uint64_t *)(t + (TRAMP_PHYS_CPU - TRAMP_BASE))   = idx;
    __atomic_store_n(&ap_ready[idx], 0, __ATOMIC_RELEASE);
    lapic_send_init(apic_id);
    hpet_delay_us(10000);
    lapic_send_sipi(apic_id, (uint8_t)(TRAMP_BASE >> 12));
    hpet_delay_us(200);
    lapic_send_sipi(apic_id, (uint8_t)(TRAMP_BASE >> 12));
    for (int i = 0; i < 1000; i++) {            
        if (__atomic_load_n(&ap_ready[idx], __ATOMIC_ACQUIRE))
            return 0;
        hpet_delay_us(100);
    }
    return -1;
}
void smp_start_aps(void)
{
    uint32_t bsp_apic = lapic_id();
    uint32_t n = acpi_madt_cpu_count();
    uint32_t idx = 1;
    percpu[0].apic_id = bsp_apic;
    if (n <= 1) {
        klog("smp: single processor\n");
        return;
    }
    mminit_lowmap(1);               
    for (uint32_t i = 0; i < n && idx < MAX_CPUS; i++) {
        uint32_t apic_id;
        if (acpi_madt_cpu(i, &apic_id) != 1 || apic_id == bsp_apic)
            continue;
        if (start_ap(idx, apic_id) != 0)
            klog("smp: CPU with APIC id %u did not start\n", apic_id);
        idx++;                      
    }
    mminit_lowmap(0);
    klog("smp: %u of %u CPUs online\n", smp_cpu_count(), n);
}
