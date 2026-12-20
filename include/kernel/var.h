#ifndef KERNEL_VAR_H
#define KERNEL_VAR_H
#include <kernel/types.h>
#include <px/syscall.h>
#define VAR_READ     PX_VAR_READ
#define VAR_WRITE    PX_VAR_WRITE
#define VAR_EXECUTE  PX_VAR_EXECUTE
#define VAR_COW      PX_VAR_COW
#define VAR_SHARED   PX_VAR_SHARED
#define VAR_ALL      PX_VAR_ALL
struct var_set;
struct vmb;
struct var_set *var_set_new(void);
void            var_set_destroy(struct var_set *s);
int32_t         var_set_insert(struct var_set *s, uint64_t addr, uint64_t length, uint32_t prot,
                               struct vmb *vmb, uint64_t vmb_offset);
bool            var_set_lookup(struct var_set *s, uint64_t addr, uint64_t *base, uint64_t *length,
                               uint32_t *prot, struct vmb **vmb, uint64_t *vmb_offset);
bool            var_set_covers(struct var_set *s, uint64_t addr, uint64_t length, uint32_t need_prot);
int32_t         var_set_remove(struct var_set *s, uint64_t addr, uint64_t length);
int32_t         var_set_remap(struct var_set *s, uint64_t addr, uint64_t length, uint32_t prot);
int32_t         var_set_clone(struct var_set *to, struct var_set *from);
int32_t         var_prot_from_arg(uint64_t r, uint32_t *out);
#endif 
