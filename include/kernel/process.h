#ifndef KERNEL_PROCESS_H
#define KERNEL_PROCESS_H
#include <kernel/types.h>
#include <px/syscall.h>
#define CLONE_COPY_ADDRESS_SPACE  PX_CLONE_COPY_ADDRESS_SPACE
#define CLONE_COPY_HANDLES        PX_CLONE_COPY_HANDLES
struct process;
struct thread;
struct address_space;
struct handle_table;
void                  process_init(void);               
struct process       *process_kernel(void);
struct process       *process_new(void);
struct process       *process_new_given_address_space(struct address_space *as);
uint64_t              process_id(const struct process *p);
struct address_space *process_address_space(struct process *p);
struct handle_table  *process_handle_table(struct process *p);
bool                  process_is_terminated(const struct process *p);
void                  process_add_thread(struct process *p, struct thread *t);
void                  process_remove_thread(struct process *p, struct thread *t);
void                  process_terminate(struct process *p);
int32_t process_clone_flags_from_arg(uint64_t r, uint32_t *out);
int32_t syscall_new_process(int64_t *process_handle);
int32_t syscall_terminate_process(int64_t process_handle);
int32_t syscall_clone(int64_t process_handle_from, int64_t process_handle_to, uint32_t flags);
#endif 
