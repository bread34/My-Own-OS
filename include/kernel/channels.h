#ifndef KERNEL_CHANNELS_H
#define KERNEL_CHANNELS_H
#include <kernel/types.h>
#include <kernel/object.h>
#include <px/syscall.h>
struct channel;
int32_t channel_pair_new(struct channel **a, struct channel **b);
int32_t channel_send(struct channel *ch, const void *data, size_t length,
                     struct kobject *const *objects, uint32_t nobjects);
int32_t channel_try_receive(struct channel *ch, void *buffer, size_t buffer_len,
                            uint32_t max_objects, size_t *length,
                            struct kobject **objects, uint32_t *nobjects);
int32_t channel_receive(struct channel *ch, void *buffer, size_t buffer_len,
                        uint32_t max_objects, size_t *length,
                        struct kobject **objects, uint32_t *nobjects);
int32_t syscall_new_channel_pair(int64_t *handle_ids);
int32_t syscall_channel_send(int64_t channel_handle, const uint8_t *buffer, size_t length,
                             const int64_t *handles, size_t handle_count);
int32_t syscall_channel_receive(int64_t channel_handle, uint8_t *buffer, size_t *length,
                                int64_t *handles, size_t *handle_count);
#endif 
