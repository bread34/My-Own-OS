#ifndef KERNEL_THREAD_H
#define KERNEL_THREAD_H
#include <kernel/types.h>
#include <kernel/object.h>
#include <kernel/intr.h>
#define THREAD_READY        0
#define THREAD_RUNNING      1
#define THREAD_WAITING      2
#define THREAD_TERMINATING  3     
#define THREAD_TERMINATED   4
#define MAX_WAIT_OBJECTS    PX_MAX_WAIT_OBJECTS
#define WAIT_NO_DEADLINE    UINT64_MAX
#include <px/syscall.h>
struct thread;
struct process;
struct thread *thread_new_kernel(void (*entry)(void *), void *arg, struct process *proc);
struct thread *thread_new_user(uint64_t ip, uint64_t sp, uint64_t arg, struct process *proc);
void           idle_thread(void *arg);
void           thread_terminate(struct thread *t);
uint64_t        thread_id(const struct thread *t);
struct process *thread_process(const struct thread *t);
uint32_t        thread_get_state(struct thread *t);
void            thread_set_state(struct thread *t, uint32_t state);
bool            thread_cas_state(struct thread *t, uint32_t from, uint32_t to);
struct intr_frame *thread_context(struct thread *t);
bool     thread_take_ctx_dirty(struct thread *t);
uint64_t thread_vruntime(const struct thread *t);
void     thread_set_vruntime(struct thread *t, uint64_t v);
void     thread_add_vruntime(struct thread *t, uint64_t delta);
int8_t   thread_niceness(const struct thread *t);
uint64_t thread_last_scheduled(const struct thread *t);
void     thread_set_last_scheduled(struct thread *t, uint64_t ns);
bool     thread_try_queue(struct thread *t);
void     thread_unqueue(struct thread *t);
void    *thread_sched_data(struct thread *t);     
uint64_t thread_kernel_stack_top(const struct thread *t);
int32_t thread_wait_begin(struct thread *t, struct kobject *const *objs, uint32_t n,
                          bool wait_all, uint64_t deadline_ns);
void    thread_wait_end(struct thread *t);
bool    thread_wait_poll(struct thread *t, uint64_t now_ns);
int32_t thread_wait_result(struct thread *t, int32_t *index);
int32_t syscall_new_thread(int64_t process_handle, int64_t *thread_handle, uint64_t ip,
                           uint64_t sp, uint64_t arg);
int32_t syscall_new_thread_given_context(int64_t process_handle, int64_t *thread_handle,
                                         const void *context);
int32_t syscall_terminate_thread(void);
int32_t syscall_set_thread_context(int64_t thread_handle, const void *context);
int32_t syscall_get_thread_context(int64_t thread_handle, void *context);
#endif 
