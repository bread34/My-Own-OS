#include <kernel/kernel.h>
struct message {
    struct message *next;
    size_t length;
    uint8_t *data;
    struct kobject **objects;       
    uint32_t nobjects;
};
struct channel_shared {
    struct spinlock lock;
    volatile uint32_t refs;         
};
struct channel {
    struct kobject obj;
    struct channel_shared *shared;
    struct channel *peer;           
    struct message *head;           
    struct message *tail;
    struct kobject *event;          
};
static void message_free(struct message *m)
{
    for (uint32_t i = 0; i < m->nobjects; i++)
        kobject_put(m->objects[i]);
    kfree(m->objects);
    kfree(m->data);
    kfree(m);
}
static void channel_destroy(struct kobject *obj)
{
    struct channel *ch = (struct channel *)obj;
    struct channel_shared *shared = ch->shared;
    uint64_t flags = spinlock_lock(&shared->lock);
    struct channel *peer = ch->peer;
    if (peer) {
        peer->peer = NULL;                      
        event_trigger(peer->event, true);       
        ch->peer = NULL;
    }
    struct message *m = ch->head;
    ch->head = ch->tail = NULL;
    spinlock_unlock(&shared->lock, flags);
    while (m) {
        struct message *next = m->next;
        message_free(m);                        
        m = next;
    }
    kobject_put(ch->event);
    if (__atomic_sub_fetch(&shared->refs, 1, __ATOMIC_ACQ_REL) == 0)
        kfree(shared);
    kfree(ch);
}
static const struct kobject_ops channel_ops = { channel_destroy, NULL };
static struct channel *channel_endpoint_new(struct channel_shared *shared)
{
    struct channel *ch = kzalloc(sizeof(*ch));
    if (!ch)
        return NULL;
    ch->event = event_new();
    if (!ch->event) {
        kfree(ch);
        return NULL;
    }
    ch->shared = shared;
    __atomic_add_fetch(&shared->refs, 1, __ATOMIC_ACQ_REL);
    kobject_init(&ch->obj, KOBJ_CHANNEL, &channel_ops);
    return ch;
}
int32_t channel_pair_new(struct channel **a, struct channel **b)
{
    struct channel_shared *shared = kzalloc(sizeof(*shared));
    if (!shared)
        return PX_FAILED_TO_ALLOCATE;
    struct channel *x = channel_endpoint_new(shared);
    if (!x) {
        kfree(shared);
        return PX_FAILED_TO_ALLOCATE;
    }
    struct channel *y = channel_endpoint_new(shared);
    if (!y) {
        kobject_put(&x->obj);                   
        return PX_FAILED_TO_ALLOCATE;
    }
    x->peer = y;
    y->peer = x;
    *a = x;
    *b = y;
    return PX_SUCCESS;
}
int32_t channel_send(struct channel *ch, const void *data, size_t length,
                     struct kobject *const *objects, uint32_t nobjects)
{
    if (length > PX_CHANNEL_MAX_MESSAGE_BYTES || nobjects > PX_CHANNEL_MAX_MESSAGE_HANDLES)
        return PX_INVALID_ARGUMENTS;
    if ((length && !data) || (nobjects && !objects))
        return PX_INVALID_ARGUMENTS;
    struct message *m = kzalloc(sizeof(*m));
    if (!m)
        return PX_FAILED_TO_ALLOCATE;
    if (length) {
        m->data = kmalloc(length);
        if (!m->data) {
            message_free(m);
            return PX_FAILED_TO_ALLOCATE;
        }
        memcpy(m->data, data, length);
        m->length = length;
    }
    if (nobjects) {
        m->objects = kmalloc(nobjects * sizeof(*m->objects));
        if (!m->objects) {
            message_free(m);
            return PX_FAILED_TO_ALLOCATE;
        }
        for (uint32_t i = 0; i < nobjects; i++)
            m->objects[i] = kobject_get(objects[i]);
        m->nobjects = nobjects;
    }
    uint64_t flags = spinlock_lock(&ch->shared->lock);
    struct channel *peer = ch->peer;
    if (!peer) {
        spinlock_unlock(&ch->shared->lock, flags);
        message_free(m);
        return PX_PEER_CLOSED;
    }
    if (peer->tail)
        peer->tail->next = m;
    else
        peer->head = m;
    peer->tail = m;
    event_trigger(peer->event, true);
    spinlock_unlock(&ch->shared->lock, flags);
    return PX_SUCCESS;
}
int32_t channel_try_receive(struct channel *ch, void *buffer, size_t buffer_len,
                            uint32_t max_objects, size_t *length,
                            struct kobject **objects, uint32_t *nobjects)
{
    uint64_t flags = spinlock_lock(&ch->shared->lock);
    struct message *m = ch->head;
    if (!m) {
        int32_t status = ch->peer ? PX_SHOULD_WAIT : PX_PEER_CLOSED;
        spinlock_unlock(&ch->shared->lock, flags);
        return status;
    }
    if (buffer_len < m->length || (max_objects > 0 && max_objects < m->nobjects)) {
        *length = m->length;
        *nobjects = m->nobjects;
        spinlock_unlock(&ch->shared->lock, flags);
        return PX_BUFFER_TOO_SMALL;
    }
    ch->head = m->next;
    if (!ch->head) {
        ch->tail = NULL;
        if (ch->peer)
            event_trigger(ch->event, false);    
    }
    spinlock_unlock(&ch->shared->lock, flags);
    if (m->length)
        memcpy(buffer, m->data, m->length);
    *length = m->length;
    if (max_objects > 0) {
        for (uint32_t i = 0; i < m->nobjects; i++)
            objects[i] = m->objects[i];         
        *nobjects = m->nobjects;
        m->nobjects = 0;
    } else {
        *nobjects = 0;                          
    }
    message_free(m);
    return PX_SUCCESS;
}
int32_t channel_receive(struct channel *ch, void *buffer, size_t buffer_len,
                        uint32_t max_objects, size_t *length,
                        struct kobject **objects, uint32_t *nobjects)
{
    for (;;) {
        int32_t status = channel_try_receive(ch, buffer, buffer_len, max_objects, length,
                                             objects, nobjects);
        if (status != PX_SHOULD_WAIT)
            return status;
        status = wait_on_single_object(ch->event, WAIT_TIMEOUT_INFINITE);
        if (status != PX_SUCCESS)
            return status;
    }
}
int32_t syscall_new_channel_pair(int64_t *handle_ids)
{
    if (!handle_ids)
        return PX_BUFFER_TOO_SMALL;
    if (!virt_user_range_ok(handle_ids, 2 * sizeof(int64_t), true))
        return PX_INVALID_RANGE;
    struct thread *cur = sched_current_thread();
    if (!cur)
        return PX_UNSUCCESSFUL;
    struct handle_table *table = process_handle_table(thread_process(cur));
    struct channel *a, *b;
    int32_t status = channel_pair_new(&a, &b);
    if (status != PX_SUCCESS)
        return status;
    int64_t ha = handle_table_insert(table, &a->obj);
    if (!ha) {
        kobject_put(&a->obj);
        kobject_put(&b->obj);
        return PX_FAILED_TO_ALLOCATE;
    }
    int64_t hb = handle_table_insert(table, &b->obj);
    if (!hb) {
        kobject_put(handle_table_remove(table, ha));
        kobject_put(&b->obj);
        return PX_FAILED_TO_ALLOCATE;
    }
    handle_ids[0] = ha;
    handle_ids[1] = hb;
    return PX_SUCCESS;
}
int32_t syscall_channel_send(int64_t channel_handle, const uint8_t *buffer, size_t length,
                             const int64_t *handles, size_t handle_count)
{
    if (length > PX_CHANNEL_MAX_MESSAGE_BYTES || handle_count > PX_CHANNEL_MAX_MESSAGE_HANDLES)
        return PX_INVALID_ARGUMENTS;
    if (length > 0) {
        if (!buffer)
            return PX_BUFFER_TOO_SMALL;
        if (!virt_user_range_ok(buffer, length, false))
            return PX_INVALID_RANGE;
    }
    if (handle_count > 0) {
        if (!handles)
            return PX_BUFFER_TOO_SMALL;
        if (!virt_user_range_ok(handles, handle_count * sizeof(int64_t), false))
            return PX_INVALID_RANGE;
    }
    struct kobject *chobj;
    int32_t status = handle_get_object_as(channel_handle, KOBJ_CHANNEL, &chobj);
    if (status != PX_SUCCESS)
        return status;
    int64_t ids[PX_CHANNEL_MAX_MESSAGE_HANDLES];
    struct kobject *objs[PX_CHANNEL_MAX_MESSAGE_HANDLES];
    size_t resolved = 0;
    if (handle_count)
        memcpy(ids, handles, handle_count * sizeof(int64_t));
    for (; resolved < handle_count; resolved++) {
        status = handle_get_object(ids[resolved], &objs[resolved]);
        if (status != PX_SUCCESS)
            break;
    }
    if (status == PX_SUCCESS)
        status = channel_send((struct channel *)chobj, buffer, length, objs, (uint32_t)handle_count);
    while (resolved--)
        kobject_put(objs[resolved]);
    kobject_put(chobj);
    return status;
}
int32_t syscall_channel_receive(int64_t channel_handle, uint8_t *buffer, size_t *length,
                                int64_t *handles, size_t *handle_count)
{
    if (!length)
        return PX_BUFFER_TOO_SMALL;
    if (!virt_user_range_ok(length, sizeof(*length), true))
        return PX_INVALID_RANGE;
    size_t buffer_len = *length;
    uint32_t max_objects = 0;
    if (buffer_len > PX_CHANNEL_MAX_MESSAGE_BYTES)
        return PX_INVALID_ARGUMENTS;
    if (buffer_len > 0) {
        if (!buffer)
            return PX_BUFFER_TOO_SMALL;
        if (!virt_user_range_ok(buffer, buffer_len, true))
            return PX_INVALID_RANGE;
    }
    if (handles) {
        if (!handle_count)
            return PX_BUFFER_TOO_SMALL;
        if (!virt_user_range_ok(handle_count, sizeof(*handle_count), true))
            return PX_INVALID_RANGE;
        size_t n = *handle_count;
        if (n > PX_CHANNEL_MAX_MESSAGE_HANDLES)
            return PX_INVALID_ARGUMENTS;
        if (n > 0 && !virt_user_range_ok(handles, n * sizeof(int64_t), true))
            return PX_INVALID_RANGE;
        max_objects = (uint32_t)n;
    }
    struct kobject *chobj;
    int32_t status = handle_get_object_as(channel_handle, KOBJ_CHANNEL, &chobj);
    if (status != PX_SUCCESS)
        return status;
    uint8_t *kbuf = NULL;
    if (buffer_len > 0) {
        kbuf = kmalloc(buffer_len);
        if (!kbuf) {
            kobject_put(chobj);
            return PX_FAILED_TO_ALLOCATE;
        }
    }
    struct kobject *objs[PX_CHANNEL_MAX_MESSAGE_HANDLES];
    size_t got_len = 0;
    uint32_t got_objs = 0;
    status = channel_receive((struct channel *)chobj, kbuf, buffer_len, max_objects, &got_len,
                             objs, &got_objs);
    if (status == PX_SUCCESS) {
        if (got_len)
            memcpy(buffer, kbuf, got_len);
        *length = got_len;
        if (handles) {
            struct handle_table *table =
                process_handle_table(thread_process(sched_current_thread()));
            uint32_t installed = 0;
            for (uint32_t i = 0; i < got_objs; i++) {
                int64_t id = handle_table_insert(table, objs[i]);   
                if (!id) {
                    status = PX_FAILED_TO_ALLOCATE;
                    for (uint32_t j = i; j < got_objs; j++)
                        kobject_put(objs[j]);
                    break;
                }
                handles[installed++] = id;
            }
            *handle_count = installed;
        }
    } else if (status == PX_BUFFER_TOO_SMALL) {
        *length = got_len;                       
        if (handles)
            *handle_count = got_objs;
    }
    kfree(kbuf);
    kobject_put(chobj);
    return status;
}
