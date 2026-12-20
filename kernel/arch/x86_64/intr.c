#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
extern void klog(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
extern void kpanic(const char *fmt, ...) __attribute__((format(printf, 1, 2), noreturn));
extern void lapic_eoi(void);
extern uint64_t read_cr2(void);
extern uint64_t read_cr3(void);
#define VEC_SPURIOUS      0xFF
#define VEC_ALLOC_FIRST   0x30      
#define VEC_ALLOC_LAST    0xDF      
struct intr_frame {
    uint64_t r15, r14, r13, r12, r11, r10, r9, r8;
    uint64_t rbp, rdi, rsi, rdx, rcx, rbx, rax;
    uint64_t vector, error;
    uint64_t rip, cs, rflags, rsp, ss;
};
typedef void (*intr_fn)(struct intr_frame *frame, void *ctx);
static struct {
    intr_fn fn;
    void   *ctx;
    bool    used;
} handlers[256];
static const char *const exception_names[32] = {
    "Divide Error (#DE)",
    "Debug (#DB)",
    "Non-Maskable Interrupt",
    "Breakpoint (#BP)",
    "Overflow (#OF)",
    "Bound Range Exceeded (#BR)",
    "Invalid Opcode (#UD)",
    "Device Not Available (#NM)",
    "Double Fault (#DF)",
    "Coprocessor Segment Overrun",
    "Invalid TSS (#TS)",
    "Segment Not Present (#NP)",
    "Stack-Segment Fault (#SS)",
    "General Protection Fault (#GP)",
    "Page Fault (#PF)",
    "Reserved",
    "x87 Floating-Point (#MF)",
    "Alignment Check (#AC)",
    "Machine Check (#MC)",
    "SIMD Floating-Point (#XM)",
    "Virtualization (#VE)",
    "Control Protection (#CP)",
    "Reserved", "Reserved", "Reserved", "Reserved", "Reserved", "Reserved",
    "Hypervisor Injection (#HV)",
    "VMM Communication (#VC)",
    "Security (#SX)",
    "Reserved",
};
void intr_init(void)
{
    for (int i = 0; i < 256; i++) {
        handlers[i].fn = NULL;
        handlers[i].ctx = NULL;
        handlers[i].used = false;
    }
    handlers[VEC_SPURIOUS].used = true;
    klog("intr: exception vectors 0-31 armed, spurious vector 0x%x\n", VEC_SPURIOUS);
}
int intr_register(uint8_t vec, intr_fn fn, void *ctx)
{
    if (!fn || handlers[vec].fn)
        return -1;
    handlers[vec].fn = fn;
    handlers[vec].ctx = ctx;
    handlers[vec].used = true;
    return 0;
}
void intr_unregister(uint8_t vec)
{
    handlers[vec].fn = NULL;
    handlers[vec].ctx = NULL;
    handlers[vec].used = false;
}
int intr_alloc_vector(void)
{
    for (int vec = VEC_ALLOC_FIRST; vec <= VEC_ALLOC_LAST; vec++) {
        if (!handlers[vec].used) {
            handlers[vec].used = true;
            return vec;
        }
    }
    return -1;
}
void intr_dump_frame(const struct intr_frame *f)
{
    klog("  vector=%lu error=0x%lx\n", f->vector, f->error);
    klog("  rip=%016lx cs=%04lx rflags=%016lx\n", f->rip, f->cs, f->rflags);
    klog("  rsp=%016lx ss=%04lx\n", f->rsp, f->ss);
    klog("  rax=%016lx rbx=%016lx rcx=%016lx\n", f->rax, f->rbx, f->rcx);
    klog("  rdx=%016lx rsi=%016lx rdi=%016lx\n", f->rdx, f->rsi, f->rdi);
    klog("  rbp=%016lx r8 =%016lx r9 =%016lx\n", f->rbp, f->r8, f->r9);
    klog("  r10=%016lx r11=%016lx r12=%016lx\n", f->r10, f->r11, f->r12);
    klog("  r13=%016lx r14=%016lx r15=%016lx\n", f->r13, f->r14, f->r15);
}
static void describe_page_fault(const struct intr_frame *f)
{
    uint64_t e = f->error;
    klog("  cr2=%016lx cr3=%016lx\n", read_cr2(), read_cr3());
    klog("  cause: %s, %s access, from %s%s%s\n",
         (e & 1) ? "protection violation" : "page not present",
         (e & 2) ? "write" : "read",
         (e & 4) ? "user mode" : "kernel mode",
         (e & 8) ? ", reserved bit set" : "",
         (e & 16) ? ", instruction fetch" : "");
}
static void fatal_exception(struct intr_frame *f)
{
    uint64_t v = f->vector;
    klog("\nEXCEPTION %lu: %s\n", v, v < 32 ? exception_names[v] : "?");
    intr_dump_frame(f);
    if (v == 14)
        describe_page_fault(f);
    kpanic("unhandled exception %lu at rip=%016lx", v, f->rip);
}
void intr_dispatch(struct intr_frame *f)
{
    uint8_t vec = (uint8_t)f->vector;
    if (vec == VEC_SPURIOUS)
        return;                         
    if (handlers[vec].fn) {
        handlers[vec].fn(f, handlers[vec].ctx);
    } else if (vec < 32) {
        fatal_exception(f);
    } else {
        klog("intr: unhandled interrupt, vector %u\n", vec);
    }
    if (vec >= 32)
        lapic_eoi();
}
__attribute__((weak)) void syscall_dispatch(struct intr_frame *f)
{
    klog("syscall: no dispatcher installed, number %lu\n", f->rax);
    f->rax = (uint64_t)-38;             
}
