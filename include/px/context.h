#ifndef PX_CONTEXT_H
#define PX_CONTEXT_H
#include <stdint.h>
typedef struct {
    uint64_t r15;
    uint64_t r14;
    uint64_t r13;
    uint64_t r12;
    uint64_t r11;
    uint64_t r10;
    uint64_t r9;
    uint64_t r8;
    uint64_t rsi;
    uint64_t rdi;
    uint64_t rbp;
    uint64_t rdx;
    uint64_t rcx;
    uint64_t rbx;
    uint64_t rax;
    uint64_t reserved;      
    uint64_t reserved1;     
    uint64_t rip;
    uint64_t cs;
    uint64_t rflags;
    uint64_t rsp;
    uint64_t ss;
} __attribute__((packed)) px_context_t;
typedef struct {
    uint64_t r15;
    uint64_t r14;
    uint64_t r13;
    uint64_t r12;
    uint64_t rbx;
    uint64_t rbp;
} __attribute__((packed)) px_fork_context_t;
_Static_assert(sizeof(px_context_t) == 22 * 8, "px_context_t layout is part of the ABI");
_Static_assert(sizeof(px_fork_context_t) == 6 * 8, "px_fork_context_t layout is part of the ABI");
#endif 
