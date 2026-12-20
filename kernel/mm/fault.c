#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#define PX_SUCCESS            0
#define PX_UNSUCCESSFUL      (-1)
#define PX_FAILED_TO_ALLOCATE (-3)
#define PX_NOT_FOUND         (-4)
#define PAGE_SIZE   4096ULL
#define USER_TOP    0x0000800000000000ULL
#define PTE_COW     (1ULL << 9)
#define PAGE_USAGE_ANON  5
#define VAR_READ     (1u << 0)
#define VAR_WRITE    (1u << 1)
#define VAR_EXECUTE  (1u << 2)
#define VAR_COW      (1u << 3)
#define FAULT_READ   (1u << 0)
#define FAULT_WRITE  (1u << 1)
#define FAULT_EXEC   (1u << 2)      
#define VEC_PAGE_FAULT 14
struct kobject;
struct vmb;
struct thread;
struct process;
struct address_space;
struct intr_frame {                 
    uint64_t r15, r14, r13, r12, r11, r10, r9, r8;
    uint64_t rbp, rdi, rsi, rdx, rcx, rbx, rax;
    uint64_t vector, error;
    uint64_t rip, cs, rflags, rsp, ss;
};
typedef void (*intr_fn)(struct intr_frame *frame, void *ctx);
extern void klog(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
extern void kpanic(const char *fmt, ...) __attribute__((format(printf, 1, 2), noreturn));
extern int intr_register(uint8_t vec, intr_fn fn, void *ctx);
extern void intr_dump_frame(const struct intr_frame *f);
extern uint64_t read_cr2(void);
extern void *phys_to_virt(uint64_t pa);
extern void *memcpy(void *dst, const void *src, size_t n);
extern void kobject_put(struct kobject *o);
extern uint64_t pmm_alloc(uint32_t usage);
extern void pmm_free(uint64_t phys);
extern uint32_t pmm_refcount(uint64_t phys);
extern uint64_t address_space_lock(struct address_space *as);
extern void address_space_unlock(struct address_space *as, uint64_t flags);
extern bool address_space_find_var(struct address_space *as, uint64_t addr, uint64_t *base,
                                   uint64_t *length, uint32_t *prot, struct vmb **vmb,
                                   uint64_t *vmb_offset);
extern bool address_space_query(struct address_space *as, uint64_t va, uint64_t *pa, uint64_t *flags);
extern int32_t address_space_map(struct address_space *as, uint64_t va, uint64_t pa, uint64_t flags);
extern bool address_space_remap_page(struct address_space *as, uint64_t va, uint64_t flags);
extern uint64_t prot_to_pte_flags(uint32_t prot);
extern int32_t vmb_get_page(struct vmb *v, uint64_t off, uint64_t *phys);
extern struct thread *sched_current_thread(void);
extern struct process *thread_process(const struct thread *t);
extern uint64_t thread_id(const struct thread *t);
extern struct address_space *process_address_space(struct process *p);
extern uint64_t process_id(const struct process *p);
extern void process_terminate(struct process *p);
extern void thread_terminate(struct thread *t);
static int32_t break_cow(struct address_space *as, uint64_t page_addr, uint64_t old_pa,
                         uint32_t prot)
{
    uint64_t writable = prot_to_pte_flags(prot & ~VAR_COW);
    if (pmm_refcount(old_pa) == 1) {
        return address_space_remap_page(as, page_addr, writable) ? PX_SUCCESS : PX_UNSUCCESSFUL;
    }
    uint64_t copy = pmm_alloc(PAGE_USAGE_ANON);
    if (!copy)
        return PX_FAILED_TO_ALLOCATE;
    memcpy(phys_to_virt(copy), phys_to_virt(old_pa), PAGE_SIZE);
    int32_t status = address_space_map(as, page_addr, copy, writable);
    if (status != PX_SUCCESS) {
        pmm_free(copy);
        return status;
    }
    pmm_free(old_pa);               
    return PX_SUCCESS;
}
static int32_t resolve_locked(struct address_space *as, uint64_t addr, uint32_t type)
{
    uint64_t page_addr = addr & ~(PAGE_SIZE - 1);
    uint64_t base, length, vmb_off;
    uint32_t prot;
    struct vmb *vmb;
    if (!address_space_find_var(as, addr, &base, &length, &prot, &vmb, &vmb_off))
        return PX_NOT_FOUND;
    int32_t status = PX_UNSUCCESSFUL;
    bool write = (type & FAULT_WRITE) != 0;
    if ((write && !(prot & VAR_WRITE)) || ((type & FAULT_EXEC) && !(prot & VAR_EXECUTE)) ||
        !(prot & (VAR_READ | VAR_WRITE | VAR_EXECUTE)))
        goto out;
    uint64_t cur_pa, cur_flags;
    if (address_space_query(as, page_addr, &cur_pa, &cur_flags)) {
        if (write && (cur_flags & PTE_COW))
            status = break_cow(as, page_addr, cur_pa, prot);
        goto out;
    }
    uint64_t page;
    status = vmb_get_page(vmb, vmb_off + (page_addr - base), &page);
    if (status != PX_SUCCESS)
        goto out;
    if ((prot & VAR_COW) && write) {
        uint64_t copy = pmm_alloc(PAGE_USAGE_ANON);
        if (!copy) {
            pmm_free(page);
            status = PX_FAILED_TO_ALLOCATE;
            goto out;
        }
        memcpy(phys_to_virt(copy), phys_to_virt(page), PAGE_SIZE);
        pmm_free(page);
        status = address_space_map(as, page_addr, copy, prot_to_pte_flags(prot & ~VAR_COW));
        if (status != PX_SUCCESS)
            pmm_free(copy);
    } else {
        status = address_space_map(as, page_addr, page, prot_to_pte_flags(prot));
        if (status != PX_SUCCESS)
            pmm_free(page);
    }
out:
    kobject_put((struct kobject *)vmb);
    return status;
}
int32_t handle_fault(uint64_t addr, uint32_t type)
{
    struct thread *thread = sched_current_thread();
    if (!thread)
        return PX_UNSUCCESSFUL;
    if (addr >= USER_TOP)
        return PX_NOT_FOUND;            
    struct address_space *as = process_address_space(thread_process(thread));
    uint64_t flags = address_space_lock(as);
    int32_t status = resolve_locked(as, addr, type);
    address_space_unlock(as, flags);
    return status;
}
static void page_fault_handler(struct intr_frame *f, void *ctx)
{
    (void)ctx;
    uint64_t addr = read_cr2();
    uint32_t type = (f->error & 2) ? FAULT_WRITE : FAULT_READ;
    if (f->error & 16)
        type |= FAULT_EXEC;
    int32_t status = handle_fault(addr, type);
    if (status == PX_SUCCESS)
        return;                         
    struct thread *thread = sched_current_thread();
    if ((f->cs & 3) && thread) {
        struct process *proc = thread_process(thread);
        klog("fault: process %lu thread %lu: bad %s of 0x%lx at rip=0x%lx (status %d), killing it\n",
             process_id(proc), thread_id(thread),
             (type & FAULT_EXEC) ? "execute" : (type & FAULT_WRITE) ? "write" : "read", addr,
             f->rip, status);
        process_terminate(proc);
        thread_terminate(thread);       
    }
    klog("\nEXCEPTION 14: unresolved page fault in kernel mode\n");
    intr_dump_frame(f);
    klog("  cr2=0x%lx error=0x%lx status=%d\n", addr, f->error, status);
    kpanic("kernel page fault at 0x%lx, rip=0x%lx", addr, f->rip);
}
void fault_init(void)
{
    if (intr_register(VEC_PAGE_FAULT, page_fault_handler, NULL) != 0)
        kpanic("fault_init: page-fault vector already claimed");
}
