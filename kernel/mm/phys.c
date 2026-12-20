#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
extern void klog(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
extern void kpanic(const char *fmt, ...) __attribute__((format(printf, 1, 2), noreturn));
extern void *phys_to_virt(uint64_t pa);
extern uint64_t virt_to_phys(const void *va);
extern uint32_t mminit_region_count(void);
extern int mminit_region(uint32_t i, uint64_t *base, uint64_t *length, uint32_t *type);
extern void *memset(void *dst, int c, size_t n);
extern char __kernel_end[];
struct spinlock {
    volatile uint32_t locked;
};
extern uint64_t spinlock_lock(struct spinlock *l);
extern void spinlock_unlock(struct spinlock *l, uint64_t flags);
#define PAGE_SIZE    4096ULL
#define PAGE_SHIFT   12
#define HHDM_MAX     (16ULL << 30)
#define LOW_RESERVED 0x100000ULL            
#define E820_USABLE  1
#define PAGE_USAGE_RESERVED      0
#define PAGE_USAGE_FREE          1
#define PAGE_USAGE_TABLE         2
#define PAGE_USAGE_KERNEL_HEAP   3
#define PAGE_USAGE_KERNEL_STACK  4
#define PAGE_USAGE_ANON          5
struct page {
    volatile uint32_t refcount;
    uint8_t usage;
    uint8_t pad[3];
};
static struct spinlock pmm_lock;
static uint8_t *bitmap;
static struct page *pfndb;
static uint64_t total_pages;
static uint64_t free_pages;
static uint64_t last_freed_hint;
static bool ready;
static inline uint64_t align_up(uint64_t x, uint64_t a)   { return (x + a - 1) & ~(a - 1); }
static inline uint64_t align_down(uint64_t x, uint64_t a) { return x & ~(a - 1); }
static inline bool test_bit(uint64_t pfn)  { return (bitmap[pfn / 8] >> (pfn % 8)) & 1; }
static inline void set_bit(uint64_t pfn)   { bitmap[pfn / 8] |= (uint8_t)(1u << (pfn % 8)); }
static inline void clear_bit(uint64_t pfn) { bitmap[pfn / 8] &= (uint8_t)~(1u << (pfn % 8)); }
void phys_init(void)
{
    uint32_t nregions = mminit_region_count();
    uint64_t top = 0;
    for (uint32_t i = 0; i < nregions; i++) {
        uint64_t base, len;
        uint32_t type;
        if (mminit_region(i, &base, &len, &type) != 0 || type != E820_USABLE)
            continue;
        if (base + len > top)
            top = base + len;
    }
    if (top > HHDM_MAX)
        top = HHDM_MAX;
    if (top == 0)
        kpanic("phys_init: no usable memory");
    total_pages = top >> PAGE_SHIFT;
    uint64_t bitmap_bytes = align_up((total_pages + 7) / 8, 8);
    uint64_t db_bytes = total_pages * sizeof(struct page);
    uint64_t meta_bytes = align_up(bitmap_bytes + db_bytes, PAGE_SIZE);
    uint64_t kernel_end = align_up(virt_to_phys(__kernel_end), PAGE_SIZE);
    uint64_t meta_phys = 0;
    for (uint32_t i = 0; i < nregions && !meta_phys; i++) {
        uint64_t base, len;
        uint32_t type;
        if (mminit_region(i, &base, &len, &type) != 0 || type != E820_USABLE)
            continue;
        uint64_t lo = base > kernel_end ? base : kernel_end;
        if (lo < LOW_RESERVED)
            lo = LOW_RESERVED;
        lo = align_up(lo, PAGE_SIZE);
        uint64_t hi = base + len < top ? base + len : top;
        hi = align_down(hi, PAGE_SIZE);
        if (hi > lo && hi - lo >= meta_bytes)
            meta_phys = lo;
    }
    if (!meta_phys)
        kpanic("phys_init: no room for %lu KiB of page metadata", meta_bytes >> 10);
    uint8_t *meta = phys_to_virt(meta_phys);
    memset(meta, 0, meta_bytes);
    bitmap = meta;
    pfndb = (struct page *)(meta + bitmap_bytes);
    memset(bitmap, 0xFF, (total_pages + 7) / 8);
    uint64_t meta_end = meta_phys + meta_bytes;
    for (uint32_t i = 0; i < nregions; i++) {
        uint64_t base, len;
        uint32_t type;
        if (mminit_region(i, &base, &len, &type) != 0 || type != E820_USABLE)
            continue;
        uint64_t lo = align_up(base, PAGE_SIZE);
        uint64_t hi = align_down(base + len < top ? base + len : top, PAGE_SIZE);
        for (uint64_t pa = lo; pa < hi; pa += PAGE_SIZE) {
            if (pa < LOW_RESERVED)
                continue;
            if (pa >= LOW_RESERVED && pa < kernel_end)
                continue;                               
            if (pa >= meta_phys && pa < meta_end)
                continue;                               
            uint64_t pfn = pa >> PAGE_SHIFT;
            clear_bit(pfn);
            pfndb[pfn].usage = PAGE_USAGE_FREE;
            free_pages++;
        }
    }
    last_freed_hint = 0;
    ready = true;
    klog("pmm: %lu pages managed, %lu MiB free, metadata %lu KiB at 0x%lx\n",
         total_pages, (free_pages << PAGE_SHIFT) >> 20, meta_bytes >> 10, meta_phys);
}
static uint64_t find_free(uint64_t from, uint64_t to)
{
    for (uint64_t pfn = from; pfn < to; pfn++) {
        if ((pfn & 7) == 0 && pfn + 8 <= to && bitmap[pfn / 8] == 0xFF) {
            pfn += 7;
            continue;
        }
        if (!test_bit(pfn))
            return pfn;
    }
    return UINT64_MAX;
}
uint64_t pmm_alloc(uint32_t usage)
{
    if (!ready)
        return 0;
    uint64_t flags = spinlock_lock(&pmm_lock);
    uint64_t pfn = find_free(last_freed_hint, total_pages);
    if (pfn == UINT64_MAX)
        pfn = find_free(0, last_freed_hint);
    if (pfn == UINT64_MAX) {
        spinlock_unlock(&pmm_lock, flags);
        return 0;
    }
    set_bit(pfn);
    pfndb[pfn].usage = (uint8_t)usage;
    __atomic_store_n(&pfndb[pfn].refcount, 1, __ATOMIC_RELAXED);
    last_freed_hint = pfn + 1;
    free_pages--;
    spinlock_unlock(&pmm_lock, flags);
    return pfn << PAGE_SHIFT;
}
uint64_t pmm_alloc_zeroed(uint32_t usage)
{
    uint64_t pa = pmm_alloc(usage);
    if (pa)
        memset(phys_to_virt(pa), 0, PAGE_SIZE);
    return pa;
}
void pmm_free(uint64_t phys)
{
    uint64_t pfn = phys >> PAGE_SHIFT;
    if (!ready || pfn >= total_pages)
        return;
    uint32_t prev = __atomic_fetch_sub(&pfndb[pfn].refcount, 1, __ATOMIC_ACQ_REL);
    if (prev == 0) {
        __atomic_store_n(&pfndb[pfn].refcount, 0, __ATOMIC_RELAXED);
        klog("pmm: free of unowned frame 0x%lx ignored\n", phys);
        return;
    }
    if (prev != 1)
        return;
    uint64_t flags = spinlock_lock(&pmm_lock);
    clear_bit(pfn);
    pfndb[pfn].usage = PAGE_USAGE_FREE;
    if (pfn < last_freed_hint)
        last_freed_hint = pfn;
    free_pages++;
    spinlock_unlock(&pmm_lock, flags);
}
void pmm_ref(uint64_t phys)
{
    uint64_t pfn = phys >> PAGE_SHIFT;
    if (ready && pfn < total_pages)
        __atomic_add_fetch(&pfndb[pfn].refcount, 1, __ATOMIC_ACQ_REL);
}
uint32_t pmm_refcount(uint64_t phys)
{
    uint64_t pfn = phys >> PAGE_SHIFT;
    if (!ready || pfn >= total_pages)
        return 0;
    return __atomic_load_n(&pfndb[pfn].refcount, __ATOMIC_ACQUIRE);
}
uint32_t pmm_usage(uint64_t phys)
{
    uint64_t pfn = phys >> PAGE_SHIFT;
    return (ready && pfn < total_pages) ? pfndb[pfn].usage : PAGE_USAGE_RESERVED;
}
uint64_t pmm_total_pages(void)
{
    return total_pages;
}
uint64_t pmm_free_pages(void)
{
    return free_pages;
}
