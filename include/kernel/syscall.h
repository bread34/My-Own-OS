#ifndef KERNEL_SYSCALL_H
#define KERNEL_SYSCALL_H
#include <kernel/types.h>
#include <px/status.h>
#include <px/syscall.h>
int32_t syscall_log(const char *string);
#endif 
