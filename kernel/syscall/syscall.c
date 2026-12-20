#include <kernel/kernel.h>
#define LOG_BUFFER_SIZE  (PX_LOG_MAX_LENGTH + 1)
int32_t syscall_log(const char *string)
{
    char buf[LOG_BUFFER_SIZE];
    size_t i;
    if (!string)
        return PX_BUFFER_TOO_SMALL;
    for (i = 0; i < PX_LOG_MAX_LENGTH; i++) {
        const char *p = string + i;
        if ((i == 0 || ((uintptr_t)p & (PAGE_SIZE - 1)) == 0) && !virt_user_range_ok(p, 1, false))
            return PX_INVALID_RANGE;
        buf[i] = *p;
        if (buf[i] == '\0')
            break;
    }
    buf[i < PX_LOG_MAX_LENGTH ? i : PX_LOG_MAX_LENGTH] = '\0';
    klog("%s", buf);
    return PX_SUCCESS;
}
void syscall_dispatch(struct intr_frame *f)
{
    uint64_t number = f->rax;
    uint64_t a0 = f->rdi;
    uint64_t a1 = f->rsi;
    uint64_t a2 = f->rdx;
    uint64_t a3 = f->r10;
    uint64_t a4 = f->r8;
    (void)f->r9;                
    int32_t status;
    uint32_t arg;
    switch (number) {
    case PX_LOG:
        status = syscall_log((const char *)a0);
        break;
    case PX_CLOSE:
        status = syscall_close((int64_t)a0);
        break;
    case PX_WAIT_FOR_SINGLE_OBJECT:
        status = syscall_wait_on_single_object((int64_t)a0, a1);
        break;
    case PX_WAIT_FOR_MULTIPLE_OBJECTS:
        status = syscall_wait_on_multiple_objects((const int64_t *)a0, a1, a2 != 0, a3,
                                                  (int64_t *)a4);
        break;
    case PX_NEW_THREAD:
        status = syscall_new_thread((int64_t)a0, (int64_t *)a1, a2, a3, a4);
        break;
    case PX_NEW_THREAD_GIVEN_CONTEXT:
        status = syscall_new_thread_given_context((int64_t)a0, (int64_t *)a1, (const void *)a2);
        break;
    case PX_GET_THREAD_CONTEXT:
        status = syscall_get_thread_context((int64_t)a0, (void *)a1);
        break;
    case PX_SET_THREAD_CONTEXT:
        status = syscall_set_thread_context((int64_t)a0, (const void *)a1);
        break;
    case PX_TERMINATE_THREAD:
        status = syscall_terminate_thread();            
        break;
    case PX_NEW_VMB:
        status = vmb_backing_from_arg(a2, &arg);
        if (status == PX_SUCCESS)
            status = syscall_new_vmb((int64_t *)a0, a1, arg);
        break;
    case PX_MAP_VMB:
        status = var_prot_from_arg(a4, &arg);
        if (status == PX_SUCCESS)
            status = syscall_map_vmb((int64_t)a0, (int64_t)a1, a2, a3, arg);
        break;
    case PX_UNMAP_VMB:
        status = syscall_unmap_vmb((int64_t)a0, a1, a2);
        break;
    case PX_NEW_PROCESS:
        status = syscall_new_process((int64_t *)a0);
        break;
    case PX_TERMINATE_PROCESS:
        status = syscall_terminate_process((int64_t)a0);
        break;
    case PX_CLONE:
        status = process_clone_flags_from_arg(a2, &arg);
        if (status == PX_SUCCESS)
            status = syscall_clone((int64_t)a0, (int64_t)a1, arg);
        break;
    case PX_NEW_CHANNEL_PAIR:
        status = syscall_new_channel_pair((int64_t *)a0);
        break;
    case PX_CHANNEL_SEND:
        status = syscall_channel_send((int64_t)a0, (const uint8_t *)a1, a2,
                                      (const int64_t *)a3, a4);
        break;
    case PX_CHANNEL_RECEIVE:
        status = syscall_channel_receive((int64_t)a0, (uint8_t *)a1, (size_t *)a2,
                                         (int64_t *)a3, (size_t *)a4);
        break;
    case PX_NEW_EVENT:
        status = syscall_new_event((int64_t *)a0);
        break;
    case PX_EVENT_TRIGGER:
        status = syscall_event_trigger((int64_t)a0, a1 != 0);
        break;
    default:
        klog("syscall: unknown system call %lu\n", number);
        status = PX_INVALID_ARGUMENTS;
        break;
    }
    f->rax = (uint64_t)(int64_t)status;
}
