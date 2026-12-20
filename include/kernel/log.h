#ifndef KERNEL_LOG_H
#define KERNEL_LOG_H
#include <kernel/types.h>
void klog(const char *fmt, ...) PRINTF_LIKE(1, 2);
void kvlog(const char *fmt, va_list ap);
void kpanic(const char *fmt, ...) PRINTF_LIKE(1, 2) NORETURN;
int  ksnprintf(char *buf, size_t size, const char *fmt, ...) PRINTF_LIKE(3, 4);
int  kvsnprintf(char *buf, size_t size, const char *fmt, va_list ap);
#endif 
