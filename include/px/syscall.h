#ifndef PX_SYSCALL_H
#define PX_SYSCALL_H
#include <stdint.h>
#define PX_LOG                        1   
#define PX_CLOSE                      2   
#define PX_WAIT_FOR_SINGLE_OBJECT     3   
#define PX_WAIT_FOR_MULTIPLE_OBJECTS  4   
#define PX_NEW_THREAD                 5   
#define PX_NEW_THREAD_GIVEN_CONTEXT   6   
#define PX_GET_THREAD_CONTEXT         7   
#define PX_SET_THREAD_CONTEXT         8   
#define PX_TERMINATE_THREAD           9   
#define PX_NEW_VMB                   10   
#define PX_MAP_VMB                   11   
#define PX_UNMAP_VMB                 12   
#define PX_NEW_PROCESS               13   
#define PX_TERMINATE_PROCESS         14   
#define PX_CLONE                     15   
#define PX_NEW_CHANNEL_PAIR          16   
#define PX_CHANNEL_SEND              17   
#define PX_CHANNEL_RECEIVE           18   
#define PX_NEW_EVENT                 19   
#define PX_EVENT_TRIGGER             20   
#define PX_SYSCALL_FIRST   PX_LOG
#define PX_SYSCALL_LAST    PX_EVENT_TRIGGER
typedef int64_t px_handle_t;
#define PX_HANDLE_INVALID          0     
#define PX_CURRENT_PROCESS        (-1)   
#define PX_CURRENT_THREAD         (-2)   
#define PX_WAIT_TIMEOUT_INFINITE  (~(uint64_t)0)   
#define PX_MAX_WAIT_OBJECTS        64
#define PX_VMB_BACKING_ANON        0     
#define PX_VMB_BACKING_PAGER       1     
#define PX_VAR_READ                (1u << 0)
#define PX_VAR_WRITE               (1u << 1)
#define PX_VAR_EXECUTE             (1u << 2)
#define PX_VAR_COW                 (1u << 3)   
#define PX_VAR_SHARED              (1u << 4)   
#define PX_VAR_ALL                 (PX_VAR_READ | PX_VAR_WRITE | PX_VAR_EXECUTE | \
                                    PX_VAR_COW | PX_VAR_SHARED)
#define PX_CLONE_COPY_ADDRESS_SPACE (1u << 0)  
#define PX_CLONE_COPY_HANDLES       (1u << 1)  
#define PX_CLONE_ALL                (PX_CLONE_COPY_ADDRESS_SPACE | PX_CLONE_COPY_HANDLES)
#define PX_CHANNEL_MAX_MESSAGE_BYTES    65536u
#define PX_CHANNEL_MAX_MESSAGE_HANDLES  PX_MAX_WAIT_OBJECTS
#define PX_LOG_MAX_LENGTH          512   
#endif 
