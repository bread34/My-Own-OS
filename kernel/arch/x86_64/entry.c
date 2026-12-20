#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
struct e820_entry {
    uint64_t base;
    uint64_t length;
    uint32_t type;
    uint32_t acpi;
} __attribute__((packed));
struct boot_info {
    uint32_t magic;
    uint32_t mmap_count;
    uint32_t boot_drive;
    uint32_t flags;
    struct e820_entry mmap[];
};
struct intr_frame;
typedef void (*intr_fn)(struct intr_frame *frame, void *ctx);
extern void klog(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
extern void kpanic(const char *fmt, ...) __attribute__((format(printf, 1, 2), noreturn));
extern void halt_forever(void) __attribute__((noreturn));
extern void sti(void);
extern void gdt_init(uint32_t cpu);
extern void idt_init(void);
extern void intr_init(void);
extern void smp_init_bsp(void);
extern void smp_start_aps(void);
extern void mminit_init(const struct e820_entry *map, uint32_t count);
extern int fbcon_init_text(void);
extern int acpi_init(void);
extern int hpet_init(void);
extern int apic_init(void);
extern void lapic_timer_periodic(uint32_t hz, uint8_t vec);
extern void hlt(void);
extern void sched_init(void);
extern uint64_t sched_ticks(void);
#define BOOT_MAGIC   0x50524C53u
#define MAX_E820     64
#define VEC_TIMER    0x20        
#define TIMER_HZ     100         
static struct e820_entry boot_mmap[MAX_E820];
static uint32_t boot_mmap_count;
static uint32_t boot_drive;
uint64_t arch_ticks(void)
{
    return sched_ticks();
}
__attribute__((noreturn)) void arch_entry(const struct boot_info *bi)
{
    klog("Hello x86_64!\n");
    if (!bi || bi->magic != BOOT_MAGIC) {
        klog("arch_entry: bad boot_info at %p, halting\n", (const void *)bi);
        halt_forever();
    }
    boot_drive = bi->boot_drive;
    boot_mmap_count = bi->mmap_count > MAX_E820 ? MAX_E820 : bi->mmap_count;
    for (uint32_t i = 0; i < boot_mmap_count; i++)
        boot_mmap[i] = bi->mmap[i];
    klog("boot: drive 0x%x, %u E820 entries\n", boot_drive, boot_mmap_count);
    gdt_init(0);
    idt_init();
    intr_init();
    smp_init_bsp();
    mminit_init(boot_mmap, boot_mmap_count);
    if (fbcon_init_text() == 0)
        klog("polaris-c: x86_64 kernel, BIOS boot\n");
    if (acpi_init() != 0)
        klog("arch: continuing without ACPI\n");
    if (hpet_init() != 0)
        klog("arch: no HPET, falling back to the PIT for calibration\n");
    if (apic_init() != 0)
        kpanic("local APIC unavailable");
    smp_start_aps();
    sched_init();
    lapic_timer_periodic(TIMER_HZ, VEC_TIMER);
    sti();
    for (;;)
        hlt();
}
