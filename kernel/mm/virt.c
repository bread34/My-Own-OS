#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#define PX_SUCCESS             0
#define PX_UNSUCCESSFUL       (-1)
#define PX_INVALID_RANGE      (-2)
#define PX_FAILED_TO_ALLOCATE (-3)
#define PX_NOT_FOUND          (-4)
#define PX_ALREADY_EXISTS     (-5)
#define PX_INVALID_ARGUMENTS  (-6)
#define KOBJ_PROCESS  3
#define KOBJ_VMB      5
#define PAGE_SIZE     4096ULL
#define USER_TOP      0x0000800000000000ULL
#define ADDR_MASK     0x000FFFFFFFFFF000ULL
#define BIG_ALLOC_START          0xFFFFFB8000000000ULL
#define STACK_ALLOCATIONS_START  0xFFFFFC8000000000ULL
#define PAGE_USAGE_TABLE  2
#define PTE_P       (1ULL << 0)
#define PTE_RW      (1ULL << 1)
#define PTE_US      (1ULL << 2)
#define PTE_PS      (1ULL << 7)
#define PTE_COW     (1ULL << 9)
#define PTE_SHARED  (1ULL << 10)
#define VAR_READ     (1u << 0)
#define VAR_WRITE    (1u << 1)
#define VAR_EXECUTE  (1u << 2)
#define VAR_COW      (1u << 3)
#define VAR_SHARED   (1u << 4)
struct kobject;
struct process;
struct thread;
struct vmb;
struct var_set;
struct spinlock {
    volatile uint32_t locked;
};
extern void klog(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
extern void kpanic(const char *fmt, ...) __attribute__((format(printf, 1, 2), noreturn));
extern uint64_t spinlock_lock(struct spinlock *l);
extern void spinlock_unlock(struct spinlock *l, uint64_t flags);
extern void cpuid(uint32_t leaf, uint32_t sub, uint32_t *a, uint32_t *b, uint32_t *c, uint32_t *d);
extern void invlpg(uintptr_t va);
extern void tlb_flush_all(void);
extern void write_cr3(uint64_t v);
extern void *phys_to_virt(uint64_t pa);
extern uint64_t mminit_kernel_pml4_phys(void);
extern uint64_t pmm_alloc_zeroed(uint32_t usage);
extern void pmm_free(uint64_t phys);
extern void pmm_ref(uint64_t phys);
extern void *kzalloc(size_t size);
extern void kfree(void *ptr);
extern void *memcpy(void *dst, const void *src, size_t n);
extern struct kobject *kobject_get(struct kobject *o);
extern void kobject_put(struct kobject *o);
extern struct var_set *var_set_new(void);
extern void var_set_destroy(struct var_set *s);
extern int32_t var_set_insert(struct var_set *s, uint64_t addr, uint64_t length, uint32_t prot,
                              struct vmb *vmb, uint64_t vmb_offset);
extern bool var_set_lookup(struct var_set *s, uint64_t addr, uint64_t *base, uint64_t *length,
                           uint32_t *prot, struct vmb **vmb, uint64_t *vmb_offset);
extern int32_t var_set_remove(struct var_set *s, uint64_t addr, uint64_t length);
extern int32_t var_set_remap(struct var_set *s, uint64_t addr, uint64_t length, uint32_t prot);
extern int32_t var_set_clone(struct var_set *to, struct var_set *from);
extern bool var_set_covers(struct var_set *s, uint64_t addr, uint64_t length, uint32_t need_prot);
extern int32_t vmb_get_page(struct vmb *v, uint64_t off, uint64_t *phys);
extern struct thread *sched_current_thread(void);
extern struct process *thread_process(const struct thread *t);
struct address_space;
extern struct address_space *process_address_space(struct process *p);
extern int32_t handle_get_object_as(int64_t id, uint32_t type, struct kobject **out);
struct address_space {
    struct spinlock lock;
    uint64_t pml4_phys;
    struct var_set *vars;
    volatile uint32_t refs;
    bool kernel;
};
static struct address_space kernel_as;
static uint64_t pte_nx;                 
static bool virt_ready;
static inline uint64_t align_up(uint64_t x, uint64_t a)   { return (x + a - 1) & ~(a - 1); }
static inline uint64_t align_down(uint64_t x, uint64_t a) { return x & ~(a - 1); }
static inline uint64_t *tbl(uint64_t phys)
{
    return (uint64_t *)phys_to_virt(phys);
}
static uint64_t *next_level(uint64_t *table, unsigned idx, bool create)
{
    uint64_t e = table[idx];
    if (e & PTE_P) {
        if (e & PTE_PS)
            return NULL;                
        return tbl(e & ADDR_MASK);
    }
    if (!create)
        return NULL;
    uint64_t pa = pmm_alloc_zeroed(PAGE_USAGE_TABLE);
    if (!pa)
        return NULL;
    table[idx] = pa | PTE_P | PTE_RW | PTE_US;
    return tbl(pa);
}
static uint64_t *pte_ptr(struct address_space *as, uint64_t va, bool create)
{
    uint64_t *t = tbl(as->pml4_phys);
    t = next_level(t, (va >> 39) & 511, create);
    if (!t)
        return NULL;
    t = next_level(t, (va >> 30) & 511, create);
    if (!t)
        return NULL;
    t = next_level(t, (va >> 21) & 511, create);
    if (!t)
        return NULL;
    return &t[(va >> 12) & 511];
}
int32_t address_space_map(struct address_space *as, uint64_t va, uint64_t pa, uint64_t flags)
{
    uint64_t *p = pte_ptr(as, va, true);
    if (!p)
        return PX_FAILED_TO_ALLOCATE;
    bool was_present = (*p & PTE_P) != 0;
    *p = (pa & ADDR_MASK) | (flags & ~ADDR_MASK) | PTE_P;
    if (was_present)
        invlpg(va);
    return PX_SUCCESS;
}
uint64_t address_space_unmap(struct address_space *as, uint64_t va)
{
    uint64_t *p = pte_ptr(as, va, false);
    if (!p || !(*p & PTE_P))
        return 0;
    uint64_t pa = *p & ADDR_MASK;
    *p = 0;
    invlpg(va);
    return pa;
}
bool address_space_query(struct address_space *as, uint64_t va, uint64_t *pa, uint64_t *flags)
{
    uint64_t *p = pte_ptr(as, va, false);
    if (!p || !(*p & PTE_P))
        return false;
    if (pa)
        *pa = *p & ADDR_MASK;
    if (flags)
        *flags = *p & ~ADDR_MASK;
    return true;
}
bool address_space_remap_page(struct address_space *as, uint64_t va, uint64_t flags)
{
    uint64_t *p = pte_ptr(as, va, false);
    if (!p || !(*p & PTE_P))
        return false;
    *p = (*p & ADDR_MASK) | (flags & ~ADDR_MASK) | PTE_P;
    invlpg(va);
    return true;
}
uint64_t prot_to_pte_flags(uint32_t prot)
{
    uint64_t f = PTE_US;
    if (prot & VAR_WRITE)
        f |= PTE_RW;
    if (!(prot & VAR_EXECUTE))
        f |= pte_nx;
    if (prot & VAR_SHARED)
        f |= PTE_SHARED;
    if (prot & VAR_COW) {
        f &= ~PTE_RW;                   
        f |= PTE_COW;
    }
    return f;
}
uint64_t address_space_lock(struct address_space *as)
{
    return spinlock_lock(&as->lock);
}
void address_space_unlock(struct address_space *as, uint64_t flags)
{
    spinlock_unlock(&as->lock, flags);
}
uint64_t address_space_pml4_phys(const struct address_space *as)
{
    return as->pml4_phys;
}
void address_space_switch(const struct address_space *as)
{
    write_cr3(as->pml4_phys);
}
struct address_space *kernel_address_space(void)
{
    return &kernel_as;
}
struct address_space *address_space_new(void)
{
    struct address_space *as = kzalloc(sizeof(*as));
    if (!as)
        return NULL;
    as->pml4_phys = pmm_alloc_zeroed(PAGE_USAGE_TABLE);
    as->vars = var_set_new();
    if (!as->pml4_phys || !as->vars) {
        if (as->pml4_phys)
            pmm_free(as->pml4_phys);
        var_set_destroy(as->vars);
        kfree(as);
        return NULL;
    }
    as->refs = 1;
    return as;
}
void address_space_setup_for_user(struct address_space *as)
{
    memcpy(tbl(as->pml4_phys) + 256, tbl(kernel_as.pml4_phys) + 256, 256 * sizeof(uint64_t));
}
struct address_space *address_space_get(struct address_space *as)
{
    __atomic_add_fetch(&as->refs, 1, __ATOMIC_ACQ_REL);
    return as;
}
static void free_level(unsigned level, uint64_t phys)
{
    uint64_t *t = tbl(phys);
    for (unsigned i = 0; i < 512; i++) {
        uint64_t e = t[i];
        if (!(e & PTE_P))
            continue;
        if (level == 1 || (e & PTE_PS))
            pmm_free(e & ADDR_MASK);
        else
            free_level(level - 1, e & ADDR_MASK);
    }
    pmm_free(phys);
}
static void address_space_destroy(struct address_space *as)
{
    uint64_t *pml4 = tbl(as->pml4_phys);
    for (unsigned i = 0; i < 256; i++) {            
        if (pml4[i] & PTE_P)
            free_level(3, pml4[i] & ADDR_MASK);
    }
    pmm_free(as->pml4_phys);
    var_set_destroy(as->vars);
    kfree(as);
}
void address_space_put(struct address_space *as)
{
    if (!as)
        return;
    uint32_t prev = __atomic_fetch_sub(&as->refs, 1, __ATOMIC_ACQ_REL);
    if (prev == 1 && !as->kernel)
        address_space_destroy(as);
}
void virt_init(void)
{
    uint32_t a, b, c, d;
    cpuid(0x80000001, 0, &a, &b, &c, &d);
    pte_nx = (d & (1u << 20)) ? (1ULL << 63) : 0;
    kernel_as.pml4_phys = mminit_kernel_pml4_phys();
    kernel_as.vars = var_set_new();
    kernel_as.refs = 1;
    kernel_as.kernel = true;
    if (!kernel_as.vars)
        kpanic("virt_init: out of memory");
    uint64_t *pml4 = tbl(kernel_as.pml4_phys);
    const uint64_t regions[2] = { BIG_ALLOC_START, STACK_ALLOCATIONS_START };
    for (int i = 0; i < 2; i++) {
        if (!next_level(pml4, (regions[i] >> 39) & 511, true))
            kpanic("virt_init: cannot create page tables for region 0x%lx", regions[i]);
    }
    virt_ready = true;
    klog("virt: kernel address space ready (PML4 0x%lx, NX %s)\n", kernel_as.pml4_phys,
         pte_nx ? "on" : "off");
}
int32_t virt_kernel_map_data(uint64_t va, uint64_t pa)
{
    if (!virt_ready)
        return PX_UNSUCCESSFUL;
    uint64_t flags = spinlock_lock(&kernel_as.lock);
    int32_t status = address_space_map(&kernel_as, va, pa, PTE_RW | pte_nx);
    spinlock_unlock(&kernel_as.lock, flags);
    return status;
}
uint64_t virt_kernel_unmap(uint64_t va)
{
    uint64_t flags = spinlock_lock(&kernel_as.lock);
    uint64_t pa = address_space_unmap(&kernel_as, va);
    spinlock_unlock(&kernel_as.lock, flags);
    return pa;
}
bool address_space_find_var(struct address_space *as, uint64_t addr, uint64_t *base,
                            uint64_t *length, uint32_t *prot, struct vmb **vmb,
                            uint64_t *vmb_offset)
{
    return var_set_lookup(as->vars, addr, base, length, prot, vmb, vmb_offset);
}
static bool user_range(uint64_t addr, uint64_t length, uint64_t *base, uint64_t *len)
{
    *base = align_down(addr, PAGE_SIZE);
    *len = align_up(length, PAGE_SIZE);
    return *len != 0 && *base < USER_TOP && *len <= USER_TOP - *base;
}
int32_t address_space_map_var_range(struct address_space *as, uint64_t addr, uint64_t length,
                                    uint32_t prot, struct vmb *vmb)
{
    uint64_t base, len;
    if (!user_range(addr, length, &base, &len))
        return PX_INVALID_RANGE;
    uint64_t flags = spinlock_lock(&as->lock);
    int32_t status = var_set_insert(as->vars, base, len, prot, vmb, 0);
    if (status != PX_SUCCESS) {
        spinlock_unlock(&as->lock, flags);
        return status;
    }
    uint64_t pte_flags = prot_to_pte_flags(prot);
    uint64_t off;
    for (off = 0; off < len; off += PAGE_SIZE) {
        uint64_t page;
        status = vmb_get_page(vmb, off, &page);
        if (status != PX_SUCCESS)
            break;
        status = address_space_map(as, base + off, page, pte_flags);
        if (status != PX_SUCCESS) {
            pmm_free(page);
            break;
        }
    }
    if (status != PX_SUCCESS) {
        while (off > 0) {
            off -= PAGE_SIZE;
            uint64_t pa = address_space_unmap(as, base + off);
            if (pa)
                pmm_free(pa);
        }
        var_set_remove(as->vars, base, len);
    }
    spinlock_unlock(&as->lock, flags);
    return status;
}
int32_t address_space_remove_var_range(struct address_space *as, uint64_t addr, uint64_t length)
{
    uint64_t base, len;
    if (!user_range(addr, length, &base, &len))
        return PX_INVALID_RANGE;
    uint64_t flags = spinlock_lock(&as->lock);
    int32_t status = var_set_remove(as->vars, base, len);
    if (status == PX_SUCCESS) {
        for (uint64_t va = base; va < base + len; va += PAGE_SIZE) {
            uint64_t pa = address_space_unmap(as, va);
            if (pa)
                pmm_free(pa);
        }
    }
    spinlock_unlock(&as->lock, flags);
    return status;
}
int32_t address_space_remap_var_range(struct address_space *as, uint64_t addr, uint64_t length,
                                      uint32_t prot)
{
    uint64_t base, len;
    if (!user_range(addr, length, &base, &len))
        return PX_INVALID_RANGE;
    uint64_t flags = spinlock_lock(&as->lock);
    int32_t status = var_set_remap(as->vars, base, len, prot);
    if (status == PX_SUCCESS) {
        for (uint64_t va = base; va < base + len; va += PAGE_SIZE) {
            uint64_t old;
            if (!address_space_query(as, va, NULL, &old))
                continue;
            uint64_t nf = prot_to_pte_flags(prot);
            if (old & PTE_COW) {
                nf &= ~PTE_RW;
                nf |= PTE_COW;
            }
            address_space_remap_page(as, va, nf);
        }
    }
    spinlock_unlock(&as->lock, flags);
    return status;
}
static uint64_t clone_level(unsigned level, uint64_t from_phys)
{
    uint64_t dir = pmm_alloc_zeroed(PAGE_USAGE_TABLE);
    if (!dir)
        return 0;
    uint64_t *to = tbl(dir);
    uint64_t *from = tbl(from_phys);
    for (unsigned i = 0; i < 512; i++) {
        uint64_t e = from[i];
        if (!(e & PTE_P))
            continue;
        if (level == 1) {
            if ((e & PTE_RW) && !(e & PTE_SHARED)) {
                e = (e & ~PTE_RW) | PTE_COW;
                from[i] = e;
            }
            pmm_ref(e & ADDR_MASK);     
            to[i] = e;
        } else if (e & PTE_PS) {
            free_level(level, dir);     
            return 0;
        } else {
            uint64_t child = clone_level(level - 1, e & ADDR_MASK);
            if (!child) {
                free_level(level, dir);
                return 0;
            }
            to[i] = child | (e & ~ADDR_MASK);
        }
    }
    return dir;
}
static int32_t clone_user_from(struct address_space *to, struct address_space *from)
{
    uint64_t *t = tbl(to->pml4_phys);
    uint64_t *f = tbl(from->pml4_phys);
    for (unsigned i = 0; i < 256; i++) {            
        if (t[i] & PTE_P) {
            free_level(3, t[i] & ADDR_MASK);
            t[i] = 0;
        }
    }
    for (unsigned i = 0; i < 256; i++) {
        uint64_t e = f[i];
        if (!(e & PTE_P))
            continue;
        uint64_t child = clone_level(3, e & ADDR_MASK);
        if (!child) {
            for (unsigned j = 0; j < i; j++) {
                if (t[j] & PTE_P) {
                    free_level(3, t[j] & ADDR_MASK);
                    t[j] = 0;
                }
            }
            return PX_FAILED_TO_ALLOCATE;
        }
        t[i] = child | (e & ~ADDR_MASK);
    }
    return PX_SUCCESS;
}
int32_t address_space_clone(struct address_space *to, struct address_space *from)
{
    if (to == from)
        return PX_ALREADY_EXISTS;
    struct address_space *a = to < from ? to : from;        
    struct address_space *b = to < from ? from : to;
    uint64_t fa = spinlock_lock(&a->lock);
    uint64_t fb = spinlock_lock(&b->lock);
    int32_t status = var_set_clone(to->vars, from->vars);
    if (status == PX_SUCCESS)
        status = clone_user_from(to, from);
    spinlock_unlock(&b->lock, fb);
    spinlock_unlock(&a->lock, fa);
    tlb_flush_all();                
    return status;
}
bool virt_user_range_ok(const void *ptr, size_t len, bool write)
{
    uint64_t addr = (uint64_t)ptr;
    if (len == 0)
        return true;
    if (addr >= USER_TOP || len > USER_TOP - addr)
        return false;
    struct thread *t = sched_current_thread();
    if (!t)
        return false;
    struct address_space *as = process_address_space(thread_process(t));
    uint64_t flags = spinlock_lock(&as->lock);
    bool ok = var_set_covers(as->vars, addr, len, write ? VAR_WRITE : VAR_READ);
    spinlock_unlock(&as->lock, flags);
    return ok;
}
int32_t syscall_map_vmb(int64_t process_handle, int64_t vmb_handle, size_t base, size_t length,
                        uint32_t protections)
{
    struct kobject *pobj;
    struct kobject *vobj;
    int32_t status = handle_get_object_as(process_handle, KOBJ_PROCESS, &pobj);
    if (status != PX_SUCCESS)
        return status;
    status = handle_get_object_as(vmb_handle, KOBJ_VMB, &vobj);
    if (status != PX_SUCCESS) {
        kobject_put(pobj);
        return status;
    }
    struct address_space *as = process_address_space((struct process *)pobj);
    status = address_space_map_var_range(as, base, length, protections, (struct vmb *)vobj);
    kobject_put(vobj);
    kobject_put(pobj);
    return status;
}
int32_t syscall_unmap_vmb(int64_t process_handle, size_t base, size_t length)
{
    struct kobject *pobj;
    int32_t status = handle_get_object_as(process_handle, KOBJ_PROCESS, &pobj);
    if (status != PX_SUCCESS)
        return status;
    status = address_space_remove_var_range(process_address_space((struct process *)pobj), base,
                                            length);
    kobject_put(pobj);
    return status;
}
