#ifndef KERNEL_E9_H
#define KERNEL_E9_H
#include <kernel/types.h>
void e9_putc(char c);
void e9_write(const char *s, size_t n);
void e9_puts(const char *s);
int  e9_present(void);
#endif 
