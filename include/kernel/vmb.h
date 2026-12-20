#ifndef KERNEL_VMB_H
#define KERNEL_VMB_H
#include <kernel/types.h>
#include <px/syscall.h>
#define VMB_BACKING_ANON   PX_VMB_BACKING_ANON
#define VMB_BACKING_PAGER  PX_VMB_BACKING_PAGER
#define VMB_MAX_SIZE       (1ULL << 40)
struct vmb;
struct vmb *vmb_new(size_t size, uint32_t backing);
struct vmb *vmb_new_allocated_anon(size_t size);        
size_t      vmb_size(const struct vmb *v);
int32_t     vmb_get_page(struct vmb *v, uint64_t off, uint64_t *phys);
int32_t     vmb_backing_from_arg(uint64_t r, uint32_t *out);
int32_t     syscall_new_vmb(int64_t *vmb_handle, size_t length, uint32_t backing);
#endif 
