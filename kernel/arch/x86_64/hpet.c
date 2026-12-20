#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
extern void klog(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
extern void *mminit_map_phys(uint64_t pa, uint64_t len, int cacheable);
extern uint64_t acpi_hpet_phys(void);
extern void io_wait(void);
extern void pause(void);
#define HPET_REG_CAP       0x000      
#define HPET_REG_CONFIG    0x010      
#define HPET_REG_COUNTER   0x0F0      
#define HPET_CAP_64BIT     (1ULL << 13)
#define HPET_CFG_ENABLE    (1ULL << 0)
#define FS_PER_US          1000000000ULL      
#define FS_PER_NS          1000000ULL
static volatile uint8_t *hpet_base;
static uint64_t period_fs;                    
static uint64_t counter_mask;                 
static bool present;
static uint64_t hpet_read(uint32_t reg)
{
    return *(volatile uint64_t *)(hpet_base + reg);
}
static void hpet_write(uint32_t reg, uint64_t val)
{
    *(volatile uint64_t *)(hpet_base + reg) = val;
}
int hpet_init(void)
{
    uint64_t phys = acpi_hpet_phys();
    if (!phys)
        return -1;
    hpet_base = mminit_map_phys(phys, 0x400, 0);
    if (!hpet_base)
        return -1;
    uint64_t cap = hpet_read(HPET_REG_CAP);
    period_fs = cap >> 32;
    if (period_fs == 0 || period_fs > 0x05F5E100ULL) {
        klog("hpet: implausible tick period %lu fs, ignoring\n", period_fs);
        return -1;
    }
    counter_mask = (cap & HPET_CAP_64BIT) ? ~0ULL : 0xFFFFFFFFULL;
    hpet_write(HPET_REG_CONFIG, hpet_read(HPET_REG_CONFIG) & ~HPET_CFG_ENABLE);
    hpet_write(HPET_REG_COUNTER, 0);
    hpet_write(HPET_REG_CONFIG, hpet_read(HPET_REG_CONFIG) | HPET_CFG_ENABLE);
    present = true;
    klog("hpet: %lu Hz, %u-bit counter\n", (uint64_t)(1000000000000000ULL / period_fs),
         (cap & HPET_CAP_64BIT) ? 64u : 32u);
    return 0;
}
bool hpet_present(void)
{
    return present;
}
uint64_t hpet_ticks(void)
{
    return present ? (hpet_read(HPET_REG_COUNTER) & counter_mask) : 0;
}
uint64_t hpet_ns(void)
{
    if (!present)
        return 0;
    uint64_t t = hpet_ticks();
    return (t / FS_PER_NS) * period_fs + ((t % FS_PER_NS) * period_fs) / FS_PER_NS;
}
void hpet_delay_us(uint64_t us)
{
    if (!present) {
        for (uint64_t i = 0; i < us; i++)
            io_wait();
        return;
    }
    uint64_t want = (us * FS_PER_US) / period_fs;
    uint64_t start = hpet_ticks();
    while (((hpet_ticks() - start) & counter_mask) < want)
        pause();
}
