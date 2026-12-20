#ifndef KERNEL_DISPATCH_H
#define KERNEL_DISPATCH_H
#include <kernel/types.h>
#include <kernel/object.h>
#include <px/syscall.h>
#define WAIT_TIMEOUT_INFINITE  PX_WAIT_TIMEOUT_INFINITE
struct kobject *event_new(void);                       
void            event_trigger(struct kobject *ev, bool state);
int32_t wait_on_single_object(struct kobject *object, uint64_t timeout);
int32_t wait_on_multiple_objects(struct kobject *const *objs, uint32_t n, bool wait_all,
                                 uint64_t timeout, int32_t *index);
int32_t syscall_new_event(int64_t *handle_id);
int32_t syscall_event_trigger(int64_t handle_id, bool state);
int32_t syscall_wait_on_single_object(int64_t handle, uint64_t timeout);
int32_t syscall_wait_on_multiple_objects(const int64_t *handles, size_t number_of_handles,
                                         bool wait_all, uint64_t timeout,
                                         int64_t *triggered_handle);
#endif 
