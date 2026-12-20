#ifndef PX_STATUS_H
#define PX_STATUS_H
#include <stdint.h>
typedef int32_t pxstatus_t;
#define PX_SUCCESS             0
#define PX_UNSUCCESSFUL       (-1)    
#define PX_INVALID_RANGE      (-2)    
#define PX_FAILED_TO_ALLOCATE (-3)    
#define PX_NOT_FOUND          (-4)    
#define PX_ALREADY_EXISTS     (-5)    
#define PX_INVALID_ARGUMENTS  (-6)    
#define PX_NOT_SUPPORTED      (-7)    
#define PX_TIMED_OUT          (-8)    
#define PX_PEER_CLOSED        (-9)    
#define PX_SHOULD_WAIT        (-10)   
#define PX_BUFFER_TOO_SMALL   (-11)   
#define PX_TYPE_MISMATCH      (-12)   
#define PX_FAILED(status)     ((pxstatus_t)(status) != PX_SUCCESS)
static inline const char *px_status_name(pxstatus_t status)
{
    switch (status) {
    case PX_SUCCESS:             return "Success";
    case PX_UNSUCCESSFUL:        return "Unsuccessful";
    case PX_INVALID_RANGE:       return "InvalidRange";
    case PX_FAILED_TO_ALLOCATE:  return "FailedToAllocate";
    case PX_NOT_FOUND:           return "NotFound";
    case PX_ALREADY_EXISTS:      return "AlreadyExists";
    case PX_INVALID_ARGUMENTS:   return "InvalidArguments";
    case PX_NOT_SUPPORTED:       return "NotSupported";
    case PX_TIMED_OUT:           return "TimedOut";
    case PX_PEER_CLOSED:         return "PeerClosed";
    case PX_SHOULD_WAIT:         return "ShouldWait";
    case PX_BUFFER_TOO_SMALL:    return "BufferTooSmall";
    case PX_TYPE_MISMATCH:       return "TypeMismatch";
    default:                     return "Unknown";
    }
}
#endif 
