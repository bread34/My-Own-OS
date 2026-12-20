#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
extern void klog(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
extern uint64_t pmm_alloc(uint32_t usage);
extern void pmm_free(uint64_t phys);
extern void *phys_to_virt(uint64_t pa);
extern uint64_t virt_to_phys(const void *va);
extern int32_t virt_kernel_map_data(uint64_t va, uint64_t pa);
extern uint64_t virt_kernel_unmap(uint64_t va);
extern void *memcpy(void *dst, const void *src, size_t n);
extern void *memset(void *dst, int c, size_t n);
struct spinlock {
    volatile uint32_t locked;
};
extern uint64_t spinlock_lock(struct spinlock *l);
extern void spinlock_unlock(struct spinlock *l, uint64_t flags);
#define PAGE_SIZE               4096UL
#define PAGE_USAGE_KERNEL_HEAP  3
#define BIG_ALLOC_START         0xFFFFFB8000000000ULL
#define NUM_SLABS               8
struct slab;
struct free_slot {
    struct free_slot *next;
};
struct slab_header {
    struct slab_header *next;       
    struct slab_header *prev;
    struct slab *slab;              
    struct free_slot *free;         
    uint32_t used;                  
    uint32_t linked;                
};
struct slab {
    size_t ent_size;
    struct spinlock lock;
    struct slab_header *partial;
};
static struct slab slabs[NUM_SLABS] = {
    { .ent_size = 16 },  { .ent_size = 32 },  { .ent_size = 64 },   { .ent_size = 128 },
    { .ent_size = 256 }, { .ent_size = 512 }, { .ent_size = 1024 }, { .ent_size = 2048 },
};
static uint64_t big_alloc_ptr = BIG_ALLOC_START;
static inline size_t align_up(size_t x, size_t a)   { return (x + a - 1) & ~(a - 1); }
static inline size_t align_down(size_t x, size_t a) { return x & ~(a - 1); }
static void list_push_front(struct slab *s, struct slab_header *h)
{
    h->prev = NULL;
    h->next = s->partial;
    if (s->partial)
        s->partial->prev = h;
    s->partial = h;
    h->linked = 1;
}
static void list_remove(struct slab *s, struct slab_header *h)
{
    if (h->prev)
        h->prev->next = h->next;
    else
        s->partial = h->next;
    if (h->next)
        h->next->prev = h->prev;
    h->next = NULL;
    h->prev = NULL;
    h->linked = 0;
}
static struct slab_header *refill(struct slab *s)
{
    uint64_t phys = pmm_alloc(PAGE_USAGE_KERNEL_HEAP);
    if (!phys)
        return NULL;
    struct slab_header *h = phys_to_virt(phys);
    size_t offset = align_up(sizeof(*h), s->ent_size);
    size_t slots = (PAGE_SIZE - offset) / s->ent_size;
    uint8_t *first = (uint8_t *)h + offset;
    for (size_t i = 0; i + 1 < slots; i++)
        ((struct free_slot *)(first + i * s->ent_size))->next =
            (struct free_slot *)(first + (i + 1) * s->ent_size);
    ((struct free_slot *)(first + (slots - 1) * s->ent_size))->next = NULL;
    h->next = NULL;
    h->prev = NULL;
    h->slab = s;
    h->free = (struct free_slot *)first;
    h->used = 0;
    h->linked = 0;
    return h;
}
static void *slab_alloc(struct slab *s)
{
    uint64_t flags = spinlock_lock(&s->lock);
    if (!s->partial) {
        struct slab_header *h = refill(s);
        if (!h) {
            spinlock_unlock(&s->lock, flags);
            return NULL;
        }
        list_push_front(s, h);
    }
    struct slab_header *h = s->partial;
    struct free_slot *slot = h->free;
    h->free = slot->next;
    h->used++;
    if (!h->free)
        list_remove(s, h);          
    spinlock_unlock(&s->lock, flags);
    return slot;
}
static void slab_free(struct slab_header *h, void *addr)
{
    struct slab *s = h->slab;
    struct free_slot *slot = addr;
    bool release = false;
    uint64_t flags = spinlock_lock(&s->lock);
    bool was_linked = h->linked;
    slot->next = h->free;
    h->free = slot;
    h->used--;
    if (h->used == 0) {
        if (was_linked)
            list_remove(s, h);
        release = true;
    } else if (!was_linked) {
        list_push_front(s, h);      
    }
    spinlock_unlock(&s->lock, flags);
    if (release)
        pmm_free(virt_to_phys(h));
}
static void *big_alloc(size_t pages)
{
    uint64_t base = __atomic_fetch_add(&big_alloc_ptr, (uint64_t)(pages + 2) * PAGE_SIZE,
                                       __ATOMIC_RELAXED);
    for (size_t i = 0; i < pages + 1; i++) {
        uint64_t pa = pmm_alloc(PAGE_USAGE_KERNEL_HEAP);
        if (!pa || virt_kernel_map_data(base + i * PAGE_SIZE, pa) != 0) {
            if (pa)
                pmm_free(pa);
            while (i-- > 0)
                pmm_free(virt_kernel_unmap(base + i * PAGE_SIZE));
            return NULL;
        }
    }
    *(uint64_t *)base = pages;
    return (void *)(base + PAGE_SIZE);
}
static void big_free(void *ptr)
{
    uint64_t base = (uint64_t)ptr - PAGE_SIZE;
    uint64_t pages = *(uint64_t *)base;
    for (uint64_t i = 0; i < pages + 1; i++) {
        uint64_t pa = virt_kernel_unmap(base + i * PAGE_SIZE);
        if (pa)
            pmm_free(pa);
    }
}
void slab_init(void)
{
    klog("slab: %d size classes (%lu-%lu bytes), big allocations above\n", NUM_SLABS,
         (unsigned long)slabs[0].ent_size, (unsigned long)slabs[NUM_SLABS - 1].ent_size);
}
void *kmalloc(size_t size)
{
    if (size == 0)
        return NULL;
    for (int i = 0; i < NUM_SLABS; i++) {
        if (slabs[i].ent_size >= size)
            return slab_alloc(&slabs[i]);
    }
    return big_alloc((size + PAGE_SIZE - 1) / PAGE_SIZE);
}
void *kzalloc(size_t size)
{
    void *p = kmalloc(size);
    if (p)
        memset(p, 0, size);
    return p;
}
void kfree(void *ptr)
{
    if (!ptr)
        return;
    if ((uintptr_t)ptr == align_down((uintptr_t)ptr, PAGE_SIZE)) {
        big_free(ptr);
    } else {
        struct slab_header *h = (struct slab_header *)align_down((uintptr_t)ptr, PAGE_SIZE);
        slab_free(h, ptr);
    }
}
size_t ksize(const void *ptr)
{
    if (!ptr)
        return 0;
    if ((uintptr_t)ptr == align_down((uintptr_t)ptr, PAGE_SIZE))
        return (size_t)(*(const uint64_t *)((uintptr_t)ptr - PAGE_SIZE)) * PAGE_SIZE;
    const struct slab_header *h = (const struct slab_header *)align_down((uintptr_t)ptr, PAGE_SIZE);
    return h->slab->ent_size;
}
void *krealloc(void *ptr, size_t size)
{
    if (!ptr)
        return kmalloc(size);
    if (size == 0) {
        kfree(ptr);
        return NULL;
    }
    size_t old = ksize(ptr);
    if (size <= old)
        return ptr;
    void *n = kmalloc(size);
    if (!n)
        return NULL;                
    memcpy(n, ptr, old);
    kfree(ptr);
    return n;
}
