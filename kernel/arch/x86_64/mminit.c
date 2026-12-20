#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
struct e820_entry {
    uint64_t base;
    uint64_t length;
    uint32_t type;
    uint32_t acpi;
} __attribute__((packed));
extern void klog(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
extern void kpanic(const char *fmt, ...) __attribute__((format(printf, 1, 2), noreturn));
extern void cpuid(uint32_t leaf, uint32_t sub, uint32_t *a, uint32_t *b, uint32_t *c, uint32_t *d);
extern uint64_t rdmsr(uint32_t msr);
extern void wrmsr(uint32_t msr, uint64_t val);
extern uint64_t read_cr0(void);
extern void write_cr0(uint64_t v);
extern void write_cr3(uint64_t v);
extern void invlpg(uintptr_t va);
extern char __kernel_start[], __kernel_end[];
extern char __start_text[], __stop_text[];
extern char __start_rodata[], __stop_rodata[];
extern char __start_data[], __stop_data[];
#define KERNEL_VMA   0xffffffff80000000ULL
#define HHDM_BASE    0xffff800000000000ULL
#define HHDM_MAX     (16ULL << 30)          
#define PAGE_SIZE    4096ULL
#define LARGE_SIZE   (2ULL << 20)
#define ADDR_MASK    0x000FFFFFFFFFF000ULL
#define PTE_P        (1ULL << 0)
#define PTE_RW       (1ULL << 1)
#define PTE_US       (1ULL << 2)
#define PTE_PWT      (1ULL << 3)
#define PTE_PCD      (1ULL << 4)
#define PTE_PS       (1ULL << 7)
#define MSR_EFER     0xC0000080
#define EFER_NXE     (1ULL << 11)
#define CR0_WP       (1ULL << 16)
#define E820_USABLE        1
#define E820_RESERVED      2
#define E820_ACPI_RECLAIM  3
#define E820_ACPI_NVS      4
#define E820_BAD           5
#define MAX_REGIONS  64
#define POOL_PAGES   64
struct region {
    uint64_t base;
    uint64_t length;
    uint32_t type;
};
static struct region regions[MAX_REGIONS];
static uint32_t region_count;
static uint64_t usable_bytes;
static uint8_t pt_pool[POOL_PAGES][PAGE_SIZE] __attribute__((aligned(4096)));
static uint32_t pool_used;
static uint64_t *pml4;
static uint64_t pml4_phys;
static uint64_t pte_nx;                     
static uint64_t lowmap_entry;               
static bool ready;
static inline uint64_t kernel_va_to_phys(const void *p)
{
    return (uint64_t)p - KERNEL_VMA;
}
static inline uint64_t *pool_phys_to_va(uint64_t pa)
{
    return (uint64_t *)(pa + KERNEL_VMA);
}
static uint64_t *pool_alloc(uint64_t *phys_out)
{
    if (pool_used >= POOL_PAGES)
        kpanic("mminit: page-table pool exhausted (%u pages)", POOL_PAGES);
    uint64_t *t = (uint64_t *)pt_pool[pool_used++];     
    *phys_out = kernel_va_to_phys(t);
    return t;
}
static uint64_t *table_next(uint64_t *table, unsigned idx, bool create)
{
    uint64_t e = table[idx];
    if (e & PTE_P) {
        if (e & PTE_PS)
            return NULL;
        return pool_phys_to_va(e & ADDR_MASK);
    }
    if (!create)
        return NULL;
    uint64_t phys;
    uint64_t *t = pool_alloc(&phys);
    table[idx] = phys | PTE_P | PTE_RW;
    return t;
}
static int map_2m(uint64_t va, uint64_t pa, uint64_t flags)
{
    uint64_t *pdpt = table_next(pml4, (va >> 39) & 511, true);
    if (!pdpt)
        return -1;
    uint64_t *pd = table_next(pdpt, (va >> 30) & 511, true);
    if (!pd)
        return -1;
    unsigned i = (va >> 21) & 511;
    if (pd[i] & PTE_P)
        return -1;                          
    pd[i] = (pa & ADDR_MASK) | flags | PTE_P | PTE_PS;
    return 0;
}
static int map_4k(uint64_t va, uint64_t pa, uint64_t flags)
{
    uint64_t *pdpt = table_next(pml4, (va >> 39) & 511, true);
    if (!pdpt)
        return -1;
    uint64_t *pd = table_next(pdpt, (va >> 30) & 511, true);
    if (!pd)
        return -1;
    uint64_t *pt = table_next(pd, (va >> 21) & 511, true);
    if (!pt)
        return -1;                          
    pt[(va >> 12) & 511] = (pa & ADDR_MASK) | flags | PTE_P;
    return 0;
}
static bool is_mapped(uint64_t va)
{
    uint64_t *pdpt = table_next(pml4, (va >> 39) & 511, false);
    if (!pdpt)
        return false;
    uint64_t *pd = table_next(pdpt, (va >> 30) & 511, false);
    if (!pd)
        return false;
    uint64_t e = pd[(va >> 21) & 511];
    if (!(e & PTE_P))
        return false;
    if (e & PTE_PS)
        return true;
    uint64_t *pt = pool_phys_to_va(e & ADDR_MASK);
    return (pt[(va >> 12) & 511] & PTE_P) != 0;
}
void *phys_to_virt(uint64_t pa)
{
    return (void *)(HHDM_BASE + pa);
}
uint64_t virt_to_phys(const void *va)
{
    uint64_t v = (uint64_t)va;
    if (v >= KERNEL_VMA)
        return v - KERNEL_VMA;
    if (v >= HHDM_BASE)
        return v - HHDM_BASE;
    return v;                               
}
void *mminit_map_phys(uint64_t pa, uint64_t len, int cacheable)
{
    if (!ready)
        kpanic("mminit_map_phys(0x%lx) before mminit_init()", pa);
    uint64_t start = pa & ~(PAGE_SIZE - 1);
    uint64_t end = (pa + len + PAGE_SIZE - 1) & ~(PAGE_SIZE - 1);
    uint64_t flags = PTE_RW | pte_nx;
    if (!cacheable)
        flags |= PTE_PCD | PTE_PWT;
    for (uint64_t p = start; p < end; p += PAGE_SIZE) {
        if (is_mapped(HHDM_BASE + p))
            continue;
        if (map_4k(HHDM_BASE + p, p, flags) != 0)
            return NULL;
        invlpg(HHDM_BASE + p);
    }
    return phys_to_virt(pa);
}
void mminit_lowmap(int enable)
{
    pml4[0] = enable ? lowmap_entry : 0;
    write_cr3(pml4_phys);                   
}
uint64_t mminit_kernel_pml4_phys(void)
{
    return pml4_phys;
}
uint64_t mminit_usable_bytes(void)
{
    return usable_bytes;
}
uint32_t mminit_region_count(void)
{
    return region_count;
}
int mminit_region(uint32_t i, uint64_t *base, uint64_t *length, uint32_t *type)
{
    if (i >= region_count)
        return -1;
    if (base)
        *base = regions[i].base;
    if (length)
        *length = regions[i].length;
    if (type)
        *type = regions[i].type;
    return 0;
}
static const char *type_name(uint32_t t)
{
    switch (t) {
    case E820_USABLE:       return "usable";
    case E820_RESERVED:     return "reserved";
    case E820_ACPI_RECLAIM: return "ACPI reclaimable";
    case E820_ACPI_NVS:     return "ACPI NVS";
    case E820_BAD:          return "bad";
    default:                return "unknown";
    }
}
static void build_hhdm(void)
{
    map_2m(HHDM_BASE, 0, PTE_RW | pte_nx);
    for (uint32_t i = 0; i < region_count; i++) {
        uint32_t t = regions[i].type;
        if (t != E820_USABLE && t != E820_ACPI_RECLAIM && t != E820_ACPI_NVS)
            continue;
        uint64_t start = regions[i].base & ~(LARGE_SIZE - 1);
        uint64_t end = (regions[i].base + regions[i].length + LARGE_SIZE - 1) & ~(LARGE_SIZE - 1);
        if (start >= HHDM_MAX) {
            klog("mminit: region at 0x%lx is above the %lu GiB direct-map limit\n",
                 regions[i].base, (uint64_t)(HHDM_MAX >> 30));
            continue;
        }
        if (end > HHDM_MAX)
            end = HHDM_MAX;
        for (uint64_t pa = start; pa < end; pa += LARGE_SIZE)
            map_2m(HHDM_BASE + pa, pa, PTE_RW | pte_nx);    
    }
}
static void build_kernel_image(void)
{
    uint64_t start = (uint64_t)__kernel_start & ~(PAGE_SIZE - 1);
    uint64_t end = ((uint64_t)__kernel_end + PAGE_SIZE - 1) & ~(PAGE_SIZE - 1);
    for (uint64_t va = start; va < end; va += PAGE_SIZE) {
        uint64_t flags;
        if (va >= (uint64_t)__start_text && va < (uint64_t)__stop_text)
            flags = 0;                          
        else if (va >= (uint64_t)__start_rodata && va < (uint64_t)__stop_rodata)
            flags = pte_nx;                     
        else
            flags = PTE_RW | pte_nx;            
        if (map_4k(va, va - KERNEL_VMA, flags) != 0)
            kpanic("mminit: cannot map kernel page 0x%lx", va);
    }
}
static void build_lowmap(void)
{
    uint64_t pdpt_phys, pd_phys;
    uint64_t *pdpt = pool_alloc(&pdpt_phys);
    uint64_t *pd = pool_alloc(&pd_phys);
    pdpt[0] = pd_phys | PTE_P | PTE_RW;
    pd[0] = 0 | PTE_P | PTE_RW | PTE_PS;        
    lowmap_entry = pdpt_phys | PTE_P | PTE_RW;  
}
void mminit_init(const struct e820_entry *map, uint32_t count)
{
    if (count > MAX_REGIONS)
        count = MAX_REGIONS;
    klog("mminit: BIOS memory map (%u entries)\n", count);
    for (uint32_t i = 0; i < count; i++) {
        regions[i].base = map[i].base;
        regions[i].length = map[i].length;
        regions[i].type = map[i].type;
        if (map[i].type == E820_USABLE)
            usable_bytes += map[i].length;
        klog("  [%016lx - %016lx] %s\n", map[i].base, map[i].base + map[i].length,
             type_name(map[i].type));
    }
    region_count = count;
    uint32_t a, b, c, d;
    cpuid(0x80000001, 0, &a, &b, &c, &d);
    if (d & (1u << 20)) {
        pte_nx = 1ULL << 63;
        wrmsr(MSR_EFER, rdmsr(MSR_EFER) | EFER_NXE);
    }
    write_cr0(read_cr0() | CR0_WP);
    pml4 = pool_alloc(&pml4_phys);
    build_hhdm();
    build_kernel_image();
    build_lowmap();
    write_cr3(pml4_phys);
    ready = true;
    klog("mminit: %lu MiB usable, new page tables active (PML4 at 0x%lx, %u pool pages used)\n",
         usable_bytes >> 20, pml4_phys, pool_used);
}
