#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
extern void klog(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
extern void *mminit_map_phys(uint64_t pa, uint64_t len, int cacheable);
extern uint64_t acpi_lapic_phys(void);
extern uint32_t acpi_ioapic_count(void);
extern int acpi_ioapic(uint32_t i, uint32_t *id, uint64_t *phys, uint32_t *gsi_base);
extern uint32_t acpi_irq_to_gsi(uint8_t irq, uint16_t *flags);
extern bool hpet_present(void);
extern void hpet_delay_us(uint64_t us);
extern uint8_t inb(uint16_t port);
extern void outb(uint16_t port, uint8_t val);
extern void io_wait(void);
extern uint64_t rdmsr(uint32_t msr);
extern void wrmsr(uint32_t msr, uint64_t val);
extern void pause(void);
#define MSR_APIC_BASE      0x1B
#define APIC_BASE_X2APIC   (1ULL << 10)
#define APIC_BASE_ENABLE   (1ULL << 11)
#define VEC_SPURIOUS       0xFF
#define PIC_REMAP_BASE     0xE0         
#define LAPIC_ID           0x020
#define LAPIC_VERSION      0x030
#define LAPIC_TPR          0x080
#define LAPIC_EOI          0x0B0
#define LAPIC_SVR          0x0F0
#define LAPIC_ICR_LOW      0x300
#define LAPIC_ICR_HIGH     0x310
#define LAPIC_LVT_TIMER    0x320
#define LAPIC_LVT_LINT0    0x350
#define LAPIC_LVT_LINT1    0x360
#define LAPIC_TIMER_INIT   0x380
#define LAPIC_TIMER_CUR    0x390
#define LAPIC_TIMER_DIV    0x3E0
#define SVR_ENABLE         (1u << 8)
#define LVT_MASKED         (1u << 16)
#define LVT_TIMER_PERIODIC (1u << 17)
#define TIMER_DIV_16       0x3
#define ICR_INIT           0x00000500u
#define ICR_STARTUP        0x00000600u
#define ICR_LEVEL_ASSERT   0x00004000u
#define ICR_PENDING        (1u << 12)
#define IOAPIC_VER         0x01
#define IOAPIC_REDTBL      0x10
#define MAX_IOAPICS        8
struct ioapic {
    volatile uint32_t *regs;        
    uint32_t gsi_base;
    uint32_t pins;
};
static volatile uint32_t *lapic;
static uint32_t timer_ticks_per_ms;
static struct ioapic ioapics[MAX_IOAPICS];
static uint32_t ioapic_n;
static void pic_disable(void)
{
    outb(0x20, 0x11); io_wait();
    outb(0xA0, 0x11); io_wait();
    outb(0x21, PIC_REMAP_BASE); io_wait();
    outb(0xA1, PIC_REMAP_BASE + 8); io_wait();
    outb(0x21, 0x04); io_wait();
    outb(0xA1, 0x02); io_wait();
    outb(0x21, 0x01); io_wait();
    outb(0xA1, 0x01); io_wait();
    outb(0x21, 0xFF);
    outb(0xA1, 0xFF);
}
static void pit_wait_10ms(void)
{
    outb(0x61, (uint8_t)((inb(0x61) & 0xFD) | 0x01));   
    outb(0x43, 0xB0);                                   
    outb(0x42, 11932 & 0xFF);                           
    outb(0x42, 11932 >> 8);
    while (!(inb(0x61) & 0x20))                         
        pause();
}
static inline uint32_t lapic_read(uint32_t reg)
{
    return lapic[reg / 4];
}
static inline void lapic_write(uint32_t reg, uint32_t val)
{
    lapic[reg / 4] = val;
}
static void apic_msr_enable(void)
{
    uint64_t v = rdmsr(MSR_APIC_BASE);
    if (v & APIC_BASE_X2APIC) {
        wrmsr(MSR_APIC_BASE, v & ~(APIC_BASE_X2APIC | APIC_BASE_ENABLE));
        v &= ~APIC_BASE_X2APIC;
    }
    if (!(rdmsr(MSR_APIC_BASE) & APIC_BASE_ENABLE))
        wrmsr(MSR_APIC_BASE, v | APIC_BASE_ENABLE);
}
static void lapic_enable_local(void)
{
    lapic_write(LAPIC_SVR, SVR_ENABLE | VEC_SPURIOUS);
    lapic_write(LAPIC_TPR, 0);                          
    lapic_write(LAPIC_LVT_TIMER, LVT_MASKED);
    lapic_write(LAPIC_LVT_LINT0, LVT_MASKED);           
    lapic_write(LAPIC_LVT_LINT1, LVT_MASKED);
}
uint32_t lapic_id(void)
{
    return lapic_read(LAPIC_ID) >> 24;
}
void lapic_eoi(void)
{
    lapic_write(LAPIC_EOI, 0);
}
static void lapic_icr_wait(void)
{
    while (lapic_read(LAPIC_ICR_LOW) & ICR_PENDING)
        pause();
}
static void lapic_send(uint32_t apic_id, uint32_t low)
{
    lapic_icr_wait();
    lapic_write(LAPIC_ICR_HIGH, apic_id << 24);
    lapic_write(LAPIC_ICR_LOW, low);                    
    lapic_icr_wait();
}
void lapic_send_init(uint32_t apic_id)
{
    lapic_send(apic_id, ICR_INIT | ICR_LEVEL_ASSERT);
}
void lapic_send_sipi(uint32_t apic_id, uint8_t vector)
{
    lapic_send(apic_id, ICR_STARTUP | ICR_LEVEL_ASSERT | vector);
}
static void lapic_timer_calibrate(void)
{
    lapic_write(LAPIC_TIMER_DIV, TIMER_DIV_16);
    lapic_write(LAPIC_LVT_TIMER, LVT_MASKED | VEC_SPURIOUS);    
    lapic_write(LAPIC_TIMER_INIT, 0xFFFFFFFFu);
    if (hpet_present())
        hpet_delay_us(10000);
    else
        pit_wait_10ms();
    uint32_t left = lapic_read(LAPIC_TIMER_CUR);
    lapic_write(LAPIC_TIMER_INIT, 0);                           
    timer_ticks_per_ms = (0xFFFFFFFFu - left) / 10;
    if (timer_ticks_per_ms == 0)
        timer_ticks_per_ms = 1;
    klog("apic: LAPIC timer %u ticks/ms (divide by 16)\n", timer_ticks_per_ms);
}
void lapic_timer_periodic(uint32_t hz, uint8_t vec)
{
    if (!timer_ticks_per_ms)
        lapic_timer_calibrate();
    uint64_t count = (uint64_t)timer_ticks_per_ms * 1000 / (hz ? hz : 1);
    if (count == 0)
        count = 1;
    if (count > 0xFFFFFFFFULL)
        count = 0xFFFFFFFFULL;
    lapic_write(LAPIC_TIMER_DIV, TIMER_DIV_16);
    lapic_write(LAPIC_LVT_TIMER, LVT_TIMER_PERIODIC | vec);
    lapic_write(LAPIC_TIMER_INIT, (uint32_t)count);
}
void lapic_timer_oneshot(uint64_t us, uint8_t vec)
{
    if (!timer_ticks_per_ms)
        lapic_timer_calibrate();
    uint64_t count = (uint64_t)timer_ticks_per_ms * us / 1000;
    if (count == 0)
        count = 1;
    if (count > 0xFFFFFFFFULL)
        count = 0xFFFFFFFFULL;
    lapic_write(LAPIC_TIMER_DIV, TIMER_DIV_16);
    lapic_write(LAPIC_LVT_TIMER, vec);
    lapic_write(LAPIC_TIMER_INIT, (uint32_t)count);
}
void lapic_timer_stop(void)
{
    lapic_write(LAPIC_LVT_TIMER, LVT_MASKED);
    lapic_write(LAPIC_TIMER_INIT, 0);
}
static uint32_t ioapic_read(const struct ioapic *io, uint32_t reg)
{
    io->regs[0] = reg;
    return io->regs[4];
}
static void ioapic_write(const struct ioapic *io, uint32_t reg, uint32_t val)
{
    io->regs[0] = reg;
    io->regs[4] = val;
}
static void ioapic_init_all(void)
{
    uint32_t n = acpi_ioapic_count();
    for (uint32_t i = 0; i < n && ioapic_n < MAX_IOAPICS; i++) {
        uint32_t id, gsi_base;
        uint64_t phys;
        if (acpi_ioapic(i, &id, &phys, &gsi_base) != 0)
            continue;
        struct ioapic *io = &ioapics[ioapic_n];
        io->regs = mminit_map_phys(phys, 0x1000, 0);
        if (!io->regs)
            continue;
        io->gsi_base = gsi_base;
        io->pins = ((ioapic_read(io, IOAPIC_VER) >> 16) & 0xFF) + 1;
        for (uint32_t pin = 0; pin < io->pins; pin++)
            ioapic_write(io, IOAPIC_REDTBL + 2 * pin, LVT_MASKED);  
        klog("apic: IOAPIC %u at 0x%lx, GSI %u-%u\n", id, phys, gsi_base,
             gsi_base + io->pins - 1);
        ioapic_n++;
    }
}
static const struct ioapic *ioapic_for_gsi(uint32_t gsi)
{
    for (uint32_t i = 0; i < ioapic_n; i++) {
        if (gsi >= ioapics[i].gsi_base && gsi < ioapics[i].gsi_base + ioapics[i].pins)
            return &ioapics[i];
    }
    return NULL;
}
int ioapic_route(uint8_t irq, uint8_t vec, uint32_t dest)
{
    uint16_t flags;
    uint32_t gsi = acpi_irq_to_gsi(irq, &flags);
    const struct ioapic *io = ioapic_for_gsi(gsi);
    if (!io)
        return -1;
    uint32_t pin = gsi - io->gsi_base;
    uint32_t low = vec;                         
    if ((flags & 3) == 3)
        low |= 1u << 13;                        
    if (((flags >> 2) & 3) == 3)
        low |= 1u << 15;                        
    ioapic_write(io, IOAPIC_REDTBL + 2 * pin + 1, dest << 24);
    ioapic_write(io, IOAPIC_REDTBL + 2 * pin, low);             
    return 0;
}
int ioapic_mask(uint8_t irq)
{
    uint32_t gsi = acpi_irq_to_gsi(irq, NULL);
    const struct ioapic *io = ioapic_for_gsi(gsi);
    if (!io)
        return -1;
    uint32_t reg = IOAPIC_REDTBL + 2 * (gsi - io->gsi_base);
    ioapic_write(io, reg, ioapic_read(io, reg) | LVT_MASKED);
    return 0;
}
int apic_init(void)
{
    pic_disable();
    apic_msr_enable();
    uint64_t base = acpi_lapic_phys();
    if (!base)
        base = rdmsr(MSR_APIC_BASE) & ~0xFFFULL;
    lapic = mminit_map_phys(base, 0x1000, 0);
    if (!lapic) {
        klog("apic: cannot map the local APIC at 0x%lx\n", base);
        return -1;
    }
    lapic_enable_local();
    klog("apic: LAPIC id %u, version 0x%x, at 0x%lx\n", lapic_id(),
         lapic_read(LAPIC_VERSION) & 0xFF, base);
    ioapic_init_all();
    lapic_timer_calibrate();
    return 0;
}
void apic_init_ap(void)
{
    apic_msr_enable();
    lapic_enable_local();
}
