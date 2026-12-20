#ifndef KERNEL_INTR_H
#define KERNEL_INTR_H
#include <kernel/types.h>
struct intr_frame {
    uint64_t r15, r14, r13, r12, r11, r10, r9, r8;
    uint64_t rbp, rdi, rsi, rdx, rcx, rbx, rax;
    uint64_t vector, error;
    uint64_t rip, cs, rflags, rsp, ss;
};
_Static_assert(sizeof(struct intr_frame) == 22 * 8, "isr.asm pushes exactly this layout");
typedef void (*intr_fn)(struct intr_frame *frame, void *ctx);
#define VEC_PAGE_FAULT   14
#define VEC_TIMER        0x20     
#define VEC_ALLOC_FIRST  0x30     
#define VEC_YIELD        0x41     
#define VEC_ALLOC_LAST   0xDF
#define VEC_SPURIOUS     0xFF
void intr_init(void);
int  intr_register(uint8_t vec, intr_fn fn, void *ctx);   
void intr_unregister(uint8_t vec);
int  intr_alloc_vector(void);
void intr_dump_frame(const struct intr_frame *f);
void intr_dispatch(struct intr_frame *f);
void syscall_dispatch(struct intr_frame *f);
#endif 
