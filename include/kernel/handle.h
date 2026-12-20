#ifndef KERNEL_HANDLE_H
#define KERNEL_HANDLE_H
#include <kernel/types.h>
#include <kernel/object.h>
#include <px/syscall.h>
#define PSEUDO_HANDLE_CURRENT_PROCESS  PX_CURRENT_PROCESS
#define PSEUDO_HANDLE_CURRENT_THREAD   PX_CURRENT_THREAD
struct handle_table;
struct handle_table *handle_table_new(void);
void                 handle_table_free(struct handle_table *t);
void                 handle_table_clear(struct handle_table *t);   
int64_t              handle_table_insert(struct handle_table *t, struct kobject *obj);  
struct kobject      *handle_table_get(struct handle_table *t, int64_t id);
struct kobject      *handle_table_remove(struct handle_table *t, int64_t id);
int32_t              handle_clone_all(struct handle_table *from, struct handle_table *to);
int32_t handle_get_object(int64_t id, struct kobject **out);
int32_t handle_get_object_as(int64_t id, uint32_t type, struct kobject **out);
int32_t handle_close(int64_t id);
int32_t syscall_close(int64_t handle_id);
#endif 
