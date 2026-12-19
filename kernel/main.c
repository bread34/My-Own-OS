#include <stdint.h>
#include <stddef.h>
extern char __bss_start[], __bss_end[];
extern void arch_entry(const void *boot_info) __attribute__((noreturn));
extern void klog(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
extern void hlt(void);
extern uint32_t smp_current_cpu(void);
extern uint32_t smp_cpu_count(void);
extern uint64_t mminit_usable_bytes(void);
extern uint64_t arch_ticks(void);
#define BOOT_STACK_SIZE 32768
static uint8_t boot_stack[BOOT_STACK_SIZE] __attribute__((aligned(16)));
__attribute__((section(".text.boot"), noreturn, used))
void _start(const void *boot_info)
{
    uint8_t *p = (uint8_t *)__bss_start;
    uint64_t n = (uint64_t)(__bss_end - __bss_start);
    __asm__ volatile("rep stosb" : "+D"(p), "+c"(n) : "a"(0) : "memory");
    uint64_t top = (uint64_t)&boot_stack[BOOT_STACK_SIZE] - 8;
    __asm__ volatile(
        "movq %0, %%rsp\n\t"
        "xorl %%ebp, %%ebp\n\t"
        "call arch_entry\n"
        "1:\n\t"
        "cli\n\t"
        "hlt\n\t"
        "jmp 1b"
        :
        : "r"(top), "D"(boot_info)
        : "memory");
    __builtin_unreachable();
}
__attribute__((noreturn)) void init_thread(void *arg)
{
    (void)arg;
    klog("init: kernel thread running on CPU %u, %u CPU(s) online, %lu MiB usable RAM\n",
         smp_current_cpu(), smp_cpu_count(), mminit_usable_bytes() >> 20);
    uint64_t last = 0;
    for (;;) {
        hlt();
        uint64_t t = arch_ticks();
        if (t != last && t % 100 == 0 && t / 100 == 4) {
            klog("init: still alive after %lu ticks\n", t);
            last = t;
        }
    }
}
