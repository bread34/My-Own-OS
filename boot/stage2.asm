[bits 16]
[org 0x7E00]
BOOT_MAGIC      equ 0x64657242
BOOT_INFO       equ 0x600                   
E820_BUF        equ BOOT_INFO + 16          
E820_MAX        equ 64
KERNEL_LBA      equ 5                       
KERNEL_SECTORS  equ 256                     
CHUNK_SECTORS   equ 64                      
KLOW_SEG        equ 0x1000                  
KLOW_ADDR       equ 0x10000
KERNEL_PHYS     equ 0x100000                
HIGH_BASE       equ 0xFFFFFFFF80000000
KERNEL_VIRT     equ HIGH_BASE + KERNEL_PHYS
BOOT_INFO_VIRT  equ HIGH_BASE + BOOT_INFO
STACK_VIRT      equ HIGH_BASE + 0x90000     
PML4            equ 0x1000
PDPT            equ 0x2000
PD              equ 0x3000
PDPT_HI         equ 0x4000
CODE32_SEL      equ 0x08
DATA_SEL        equ 0x10
CODE64_SEL      equ 0x18
stage2_start:
    xor ax, ax
    mov ds, ax
    mov es, ax
    mov [boot_drive], dl
    mov si, msg_s2
    call print16
    in al, 0x92                             
    or al, 2
    and al, 0xFE
    out 0x92, al
    call e820
    call load_kernel
    cli
    lgdt [gdt_desc]
    mov eax, cr0
    or eax, 1                               
    mov cr0, eax
    jmp CODE32_SEL:pm_entry
print16:                                    
    lodsb
    test al, al
    jz .done
    mov ah, 0x0E
    xor bh, bh
    int 0x10
    jmp print16
.done:
    ret
e820:
    mov dword [BOOT_INFO], BOOT_MAGIC
    movzx eax, byte [boot_drive]
    mov [BOOT_INFO + 8], eax
    mov dword [BOOT_INFO + 12], 0
    xor ebx, ebx                            
    xor bp, bp                              
    mov di, E820_BUF
.next:
    mov dword [di + 20], 1                  
    mov eax, 0xE820
    mov edx, 0x534D4150                     
    mov ecx, 24
    int 0x15
    jc .done
    cmp eax, 0x534D4150
    jne .done
    jcxz .skip                              
    add di, 24
    inc bp
    cmp bp, E820_MAX
    jae .done
.skip:
    test ebx, ebx
    jnz .next
.done:
    movzx eax, bp
    mov [BOOT_INFO + 4], eax
    ret
load_kernel:
    mov si, msg_kernel
    call print16
    mov cx, KERNEL_SECTORS / CHUNK_SECTORS
.again:
    push cx
    mov si, dap
    mov dl, [boot_drive]
    mov ah, 0x42
    int 0x13
    jc disk_error
    pop cx
    add word [dap_seg], CHUNK_SECTORS * 512 / 16
    add dword [dap_lba], CHUNK_SECTORS
    loop .again
    ret
disk_error:
    mov si, msg_diskerr
    call print16
.hang:
    cli
    hlt
    jmp .hang
[bits 32]
pm_entry:
    mov ax, DATA_SEL
    mov ds, ax
    mov es, ax
    mov fs, ax
    mov gs, ax
    mov ss, ax
    mov esp, 0x7C00
    pushfd
    pop eax
    mov ecx, eax
    xor eax, 1 << 21
    push eax
    popfd
    pushfd
    pop eax
    push ecx
    popfd
    xor eax, ecx
    jz no_cpuid
    mov eax, 0x80000000
    cpuid
    cmp eax, 0x80000001
    jb no_long_mode
    mov eax, 0x80000001
    cpuid
    test edx, 1 << 29
    jz no_long_mode
    cld
    mov esi, KLOW_ADDR
    mov edi, KERNEL_PHYS
    mov ecx, KERNEL_SECTORS * 512 / 4
    rep movsd
    mov edi, PML4
    mov ecx, 0x4000 / 4
    xor eax, eax
    rep stosd                               
    mov dword [PML4], PDPT | 3
    mov dword [PML4 + 511 * 8], PDPT_HI | 3
    mov dword [PDPT], PD | 3
    mov dword [PDPT_HI + 510 * 8], PD | 3   
    mov edi, PD
    mov eax, 0x83                           
    mov ecx, 512
.map:
    mov [edi], eax
    add eax, 0x200000
    add edi, 8
    loop .map
    mov eax, cr4
    or eax, 1 << 5                          
    mov cr4, eax
    mov eax, PML4
    mov cr3, eax
    mov ecx, 0xC0000080                     
    rdmsr
    or eax, 1 << 8                          
    wrmsr
    mov eax, cr0
    or eax, 1 << 31                         
    mov cr0, eax
    jmp CODE64_SEL:lm_entry
no_cpuid:
    mov esi, msg_nocpuid
    jmp fail32
no_long_mode:
    mov esi, msg_nolm
fail32:
    mov ah, 0x4F                            
    mov edi, 0xB8000
.p: lodsb
    test al, al
    jz .halt
    stosw
    jmp .p
.halt:
    cli
    hlt
    jmp .halt
[bits 64]
lm_entry:
    xor eax, eax
    mov ds, ax
    mov es, ax
    mov fs, ax
    mov gs, ax
    mov ss, ax
    mov rdi, BOOT_INFO_VIRT                 
    mov rsp, STACK_VIRT - 8                 
    mov rax, KERNEL_VIRT
    jmp rax                                 
boot_drive      db 0
msg_s2          db "Stage2", 13, 10, 0
msg_kernel      db "Loading kernel", 13, 10, 0
msg_diskerr     db "Disk error", 0
msg_nocpuid     db "No CPUID", 0
msg_nolm        db "No long mode", 0
align 4
dap:                                        
    db 0x10, 0
    dw CHUNK_SECTORS
    dw 0                                    
dap_seg:
    dw KLOW_SEG
dap_lba:
    dq KERNEL_LBA
align 8
gdt:
    dq 0
    dw 0xFFFF, 0, 0x9A00, 0x00CF            
    dw 0xFFFF, 0, 0x9200, 0x00CF            
    dw 0xFFFF, 0, 0x9A00, 0x00AF            
gdt_end:
gdt_desc:
    dw gdt_end - gdt - 1
    dd gdt
times 2048 - ($ - $$) db 0                  
