#ifndef KERNEL_TYPES_H
#define KERNEL_TYPES_H
#include <stdarg.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#define NORETURN               __attribute__((noreturn))
#define PACKED                 __attribute__((packed))
#define ALIGNED(n)             __attribute__((aligned(n)))
#define WEAK                   __attribute__((weak))
#define PRINTF_LIKE(fmt, arg)  __attribute__((format(printf, fmt, arg)))
#define ARRAY_SIZE(a)          (sizeof(a) / sizeof((a)[0]))
#define MIN(a, b)              ((a) < (b) ? (a) : (b))
#define MAX(a, b)              ((a) > (b) ? (a) : (b))
#define ALIGN_DOWN(x, a)       ((x) & ~((__typeof__(x))(a) - 1))
#define ALIGN_UP(x, a)         (((x) + (__typeof__(x))(a) - 1) & ~((__typeof__(x))(a) - 1))
#define IS_ALIGNED(x, a)       (((x) & ((__typeof__(x))(a) - 1)) == 0)
#define container_of(ptr, type, member) \
    ((type *)((char *)(ptr) - offsetof(type, member)))
#define PAGE_SHIFT             12
#define PAGE_SIZE              4096ULL
#define LARGE_PAGE_SIZE        (2ULL << 20)
#define USER_TOP               0x0000800000000000ULL
#define HHDM_BASE              0xFFFF800000000000ULL   
#define HHDM_LIMIT             (16ULL << 30)           
#define BIG_ALLOC_START        0xFFFFFB8000000000ULL   
#define STACK_ALLOCATIONS_START 0xFFFFFC8000000000ULL  
#define KERNEL_VMA             0xFFFFFFFF80000000ULL   
#define KERNEL_STACK_PAGES     16
#define KERNEL_STACK_SIZE      (PAGE_SIZE * KERNEL_STACK_PAGES)
#define MAX_CPUS               16
#endif 
