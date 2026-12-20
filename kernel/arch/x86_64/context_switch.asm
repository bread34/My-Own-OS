bits 64
default rel
global context_switch
global context_switch_first
global context_prepare
section .text
align 16
context_switch:                     
    push rbp
    push rbx
    push r12
    push r13
    push r14
    push r15
    mov [rdi], rsp                  
    mov rsp, rsi                    
    pop r15
    pop r14
    pop r13
    pop r12
    pop rbx
    pop rbp
    ret                             
align 16
context_switch_first:               
    mov rsp, rdi
    pop r15
    pop r14
    pop r13
    pop r12
    pop rbx
    pop rbp
    ret
align 16
context_prepare:                    
    lea rax, [rdi - 72]             
    mov qword [rax + 0], 0          
    mov qword [rax + 8], 0          
    mov [rax + 16], rdx             
    mov [rax + 24], rsi             
    mov qword [rax + 32], 0         
    mov qword [rax + 40], 0         
    lea rcx, [rel context_thread_start]
    mov [rax + 48], rcx             
    ret                             
align 16
context_thread_start:
    mov rdi, r13
    call r12
.parked:                            
    cli
    hlt
    jmp .parked
section .note.GNU-stack noalloc noexec nowrite progbits
