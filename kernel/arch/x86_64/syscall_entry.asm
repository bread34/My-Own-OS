bits 64
default rel
extern syscall_dispatch
global syscall_entry
USER_DS     equ 0x23            
USER_CS     equ 0x2B            
PCPU_KRSP   equ 8
PCPU_URSP   equ 16
section .text
align 16
syscall_entry:
    swapgs                              
    mov [gs:PCPU_URSP], rsp             
    mov rsp, [gs:PCPU_KRSP]             
    push qword USER_DS                  
    push qword [gs:PCPU_URSP]           
    push r11                            
    push qword USER_CS                  
    push rcx                            
    push qword 0                        
    push qword 0x100                    
    push rax
    push rbx
    push rcx
    push rdx
    push rsi
    push rdi
    push rbp
    push r8
    push r9
    push r10
    push r11
    push r12
    push r13
    push r14
    push r15
    mov rdi, rsp                        
    cld
    call syscall_dispatch
    pop r15
    pop r14
    pop r13
    pop r12
    pop r11
    pop r10
    pop r9
    pop r8
    pop rbp
    pop rdi
    pop rsi
    pop rdx
    pop rcx
    pop rbx
    pop rax
    add rsp, 16                         
    swapgs                              
    iretq                               
section .note.GNU-stack noalloc noexec nowrite progbits
