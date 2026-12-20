#ifndef KERNEL_VIRT_H
#define KERNEL_VIRT_H
#include <kernel/types.h>
#define PTE_P       (1ULL << 0)
#define PTE_RW      (1ULL << 1)
#define PTE_US      (1ULL << 2)
#define PTE_PWT     (1ULL << 3)
#define PTE_PCD     (1ULL << 4)
#define PTE_PS      (1ULL << 7)
#define PTE_COW     (1ULL << 9)       
#define PTE_SHARED  (1ULL << 10)      
struct address_space;
struct vmb;
void                  virt_init(void);
struct address_space *kernel_address_space(void);
struct address_space *address_space_new(void);
void                  address_space_setup_for_user(struct address_space *as);
struct address_space *address_space_get(struct address_space *as);
void                  address_space_put(struct address_space *as);
uint64_t              address_space_pml4_phys(const struct address_space *as);
void                  address_space_switch(const struct address_space *as);
uint64_t              address_space_lock(struct address_space *as);
void                  address_space_unlock(struct address_space *as, uint64_t flags);
int32_t  address_space_map(struct address_space *as, uint64_t va, uint64_t pa, uint64_t flags);
uint64_t address_space_unmap(struct address_space *as, uint64_t va);
bool     address_space_query(struct address_space *as, uint64_t va, uint64_t *pa, uint64_t *flags);
bool     address_space_remap_page(struct address_space *as, uint64_t va, uint64_t flags);
uint64_t prot_to_pte_flags(uint32_t prot);
bool     address_space_find_var(struct address_space *as, uint64_t addr, uint64_t *base,
                                uint64_t *length, uint32_t *prot, struct vmb **vmb,
                                uint64_t *vmb_offset);
int32_t address_space_map_var_range(struct address_space *as, uint64_t addr, uint64_t length,
                                    uint32_t prot, struct vmb *vmb);
int32_t address_space_remove_var_range(struct address_space *as, uint64_t addr, uint64_t length);
int32_t address_space_remap_var_range(struct address_space *as, uint64_t addr, uint64_t length,
                                      uint32_t prot);
int32_t address_space_clone(struct address_space *to, struct address_space *from);
int32_t  virt_kernel_map_data(uint64_t va, uint64_t pa);
uint64_t virt_kernel_unmap(uint64_t va);
bool virt_user_range_ok(const void *ptr, size_t len, bool write);
int32_t syscall_map_vmb(int64_t process_handle, int64_t vmb_handle, size_t base, size_t length,
                        uint32_t protections);
int32_t syscall_unmap_vmb(int64_t process_handle, size_t base, size_t length);
#endif 
