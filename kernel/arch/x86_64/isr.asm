bits 64
default rel
extern intr_dispatch
global isr_stubs
section .text
align 16
isr_stubs:
%assign v 0
%rep 256
align 16
%if (v == 8) || (v >= 10 && v <= 14) || (v == 17) || (v == 21) || (v == 29) || (v == 30)
    push qword v
%else
    push qword 0                
    push qword v
%endif
    jmp isr_common
%assign v v+1
%endrep
align 16
isr_common:
    test qword [rsp + 24], 3    
    jz .kernel_entry
    swapgs
.kernel_entry:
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
    call intr_dispatch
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
    test qword [rsp + 8], 3     
    jz .kernel_exit
    swapgs
.kernel_exit:
    iretq
section .note.GNU-stack noalloc noexec nowrite progbits
