#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#define PX_SUCCESS            0
#define PX_UNSUCCESSFUL      (-1)
#define PX_INVALID_RANGE     (-2)
#define PX_FAILED_TO_ALLOCATE (-3)
#define PX_INVALID_ARGUMENTS (-6)
#define PX_TIMED_OUT         (-8)
#define PX_BUFFER_TOO_SMALL  (-11)
#define PX_TYPE_MISMATCH     (-12)
#define KOBJ_EVENT   1
#define THREAD_RUNNING  1
#define THREAD_WAITING  2
#define MAX_WAIT_OBJECTS      64
#define WAIT_TIMEOUT_INFINITE UINT64_MAX
struct kobject;
struct kobject_ops {
    void (*destroy)(struct kobject *obj);
    bool (*test)(struct kobject *obj);
};
struct kobject {
    uint32_t type;
    volatile uint32_t refcount;
    const struct kobject_ops *ops;
};
struct thread;
struct process;
struct handle_table;
extern void kobject_init(struct kobject *o, uint32_t type, const struct kobject_ops *ops);
extern struct kobject *kobject_get(struct kobject *o);
extern void kobject_put(struct kobject *o);
extern bool kobject_test(struct kobject *o);
extern bool kobject_is_dispatcher(const struct kobject *o);
extern void *kzalloc(size_t size);
extern void kfree(void *ptr);
extern void *memcpy(void *dst, const void *src, size_t n);
extern void pause(void);
extern struct thread *sched_current_thread(void);
extern struct process *thread_process(const struct thread *t);
extern uint64_t sched_now_ns(void);
extern void yield_execution(void);
extern bool thread_cas_state(struct thread *t, uint32_t from, uint32_t to);
extern int32_t thread_wait_begin(struct thread *t, struct kobject *const *objs, uint32_t n,
                                 bool wait_all, uint64_t deadline_ns);
extern void thread_wait_end(struct thread *t);
extern int32_t thread_wait_result(struct thread *t, int32_t *index);
extern struct handle_table *process_handle_table(struct process *p);
extern int64_t handle_table_insert(struct handle_table *t, struct kobject *obj);
extern int32_t handle_get_object(int64_t id, struct kobject **out);
extern int32_t handle_get_object_as(int64_t id, uint32_t type, struct kobject **out);
extern bool virt_user_range_ok(const void *ptr, size_t len, bool write);
struct event {
    struct kobject obj;
    volatile uint32_t state;
};
static bool event_test(struct kobject *obj)
{
    return __atomic_load_n(&((struct event *)obj)->state, __ATOMIC_ACQUIRE) != 0;
}
static void event_destroy(struct kobject *obj)
{
    kfree(obj);
}
static const struct kobject_ops event_ops = { event_destroy, event_test };
struct kobject *event_new(void)
{
    struct event *e = kzalloc(sizeof(*e));
    if (!e)
        return NULL;
    kobject_init(&e->obj, KOBJ_EVENT, &event_ops);
    return &e->obj;
}
void event_trigger(struct kobject *ev, bool state)
{
    __atomic_store_n(&((struct event *)ev)->state, state ? 1 : 0, __ATOMIC_RELEASE);
}
static uint64_t deadline_for(uint64_t timeout)
{
    if (timeout == WAIT_TIMEOUT_INFINITE)
        return UINT64_MAX;
    uint64_t now = sched_now_ns();
    return (timeout > UINT64_MAX - 1 - now) ? UINT64_MAX : now + timeout;
}
static int32_t poll_single(struct kobject *object, uint64_t timeout)
{
    uint64_t deadline = deadline_for(timeout);
    while (!kobject_test(object)) {
        if (deadline != UINT64_MAX && sched_now_ns() >= deadline)
            return PX_TIMED_OUT;
        pause();
    }
    return PX_SUCCESS;
}
int32_t wait_on_single_object(struct kobject *object, uint64_t timeout)
{
    struct thread *t = sched_current_thread();
    if (!t)
        return poll_single(object, timeout);
    if (kobject_test(object))
        return PX_SUCCESS;
    struct kobject *objs[1] = { kobject_get(object) };
    int32_t status = thread_wait_begin(t, objs, 1, true, deadline_for(timeout));
    if (status != PX_SUCCESS) {
        kobject_put(objs[0]);
        return status;
    }
    if (thread_cas_state(t, THREAD_RUNNING, THREAD_WAITING))
        yield_execution();
    int32_t index;
    status = thread_wait_result(t, &index);
    thread_wait_end(t);
    return status;
}
int32_t wait_on_multiple_objects(struct kobject *const *objs, uint32_t n, bool wait_all,
                                 uint64_t timeout, int32_t *index)
{
    struct thread *t = sched_current_thread();
    if (n == 0 || n > MAX_WAIT_OBJECTS)
        return PX_INVALID_ARGUMENTS;
    if (!wait_all) {
        for (uint32_t i = 0; i < n; i++) {
            if (kobject_test(objs[i])) {
                *index = (int32_t)i;
                return PX_SUCCESS;
            }
        }
    }
    if (!t) {                                   
        uint64_t deadline = deadline_for(timeout);
        for (;;) {
            for (uint32_t i = 0; i < n; i++) {
                if (kobject_test(objs[i])) {
                    *index = (int32_t)i;
                    return PX_SUCCESS;
                }
            }
            if (deadline != UINT64_MAX && sched_now_ns() >= deadline)
                return PX_TIMED_OUT;
            pause();
        }
    }
    struct kobject *held[MAX_WAIT_OBJECTS];
    for (uint32_t i = 0; i < n; i++)
        held[i] = kobject_get(objs[i]);
    int32_t status = thread_wait_begin(t, held, n, wait_all, deadline_for(timeout));
    if (status != PX_SUCCESS) {
        for (uint32_t i = 0; i < n; i++)
            kobject_put(held[i]);
        return status;
    }
    if (thread_cas_state(t, THREAD_RUNNING, THREAD_WAITING))
        yield_execution();
    status = thread_wait_result(t, index);
    thread_wait_end(t);
    return status;
}
static int32_t handle_get_dispatcher(int64_t id, struct kobject **out)
{
    struct kobject *obj;
    int32_t status = handle_get_object(id, &obj);
    if (status != PX_SUCCESS)
        return status;
    if (!kobject_is_dispatcher(obj)) {
        kobject_put(obj);
        return PX_TYPE_MISMATCH;
    }
    *out = obj;
    return PX_SUCCESS;
}
int32_t syscall_new_event(int64_t *handle_id)
{
    if (!handle_id)
        return PX_BUFFER_TOO_SMALL;
    if (!virt_user_range_ok(handle_id, sizeof(*handle_id), true))
        return PX_INVALID_RANGE;
    struct thread *cur = sched_current_thread();
    if (!cur)
        return PX_UNSUCCESSFUL;
    struct kobject *ev = event_new();
    if (!ev)
        return PX_FAILED_TO_ALLOCATE;
    int64_t h = handle_table_insert(process_handle_table(thread_process(cur)), ev);
    if (h == 0) {
        kobject_put(ev);
        return PX_FAILED_TO_ALLOCATE;
    }
    *handle_id = h;
    return PX_SUCCESS;
}
int32_t syscall_event_trigger(int64_t handle_id, bool state)
{
    struct kobject *ev;
    int32_t status = handle_get_object_as(handle_id, KOBJ_EVENT, &ev);
    if (status != PX_SUCCESS)
        return status;
    event_trigger(ev, state);
    kobject_put(ev);
    return PX_SUCCESS;
}
int32_t syscall_wait_on_single_object(int64_t handle, uint64_t timeout)
{
    struct kobject *obj;
    int32_t status = handle_get_dispatcher(handle, &obj);
    if (status != PX_SUCCESS)
        return status;
    status = wait_on_single_object(obj, timeout);
    kobject_put(obj);
    return status;
}
int32_t syscall_wait_on_multiple_objects(const int64_t *handles, size_t number_of_handles,
                                         bool wait_all, uint64_t timeout,
                                         int64_t *triggered_handle)
{
    if (!handles)
        return PX_UNSUCCESSFUL;
    if (!triggered_handle)
        return PX_BUFFER_TOO_SMALL;
    if (number_of_handles == 0 || number_of_handles > MAX_WAIT_OBJECTS)
        return PX_INVALID_ARGUMENTS;
    if (!virt_user_range_ok(handles, number_of_handles * sizeof(*handles), false) ||
        !virt_user_range_ok(triggered_handle, sizeof(*triggered_handle), true))
        return PX_INVALID_RANGE;
    int64_t ids[MAX_WAIT_OBJECTS];
    struct kobject *objs[MAX_WAIT_OBJECTS];
    memcpy(ids, handles, number_of_handles * sizeof(*handles));
    size_t got = 0;
    int32_t status = PX_SUCCESS;
    for (; got < number_of_handles; got++) {
        status = handle_get_dispatcher(ids[got], &objs[got]);
        if (status != PX_SUCCESS)
            break;
    }
    if (status == PX_SUCCESS) {
        int32_t index = -1;
        status = wait_on_multiple_objects(objs, (uint32_t)number_of_handles, wait_all, timeout,
                                          &index);
        if (status == PX_SUCCESS)
            *triggered_handle = ids[index];
    }
    for (size_t i = 0; i < got; i++)
        kobject_put(objs[i]);
    return status;
}
