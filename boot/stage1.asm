[bits 16]
[org 0x7C00]
STAGE2_ADDR    equ 0x7E00
STAGE2_SECTORS equ 4
start:
    cli
    xor ax, ax
    mov ds, ax
    mov es, ax
    mov ss, ax
    mov sp, 0x7C00
    mov [boot_drive], dl
    jmp 0x0000:.next
.next:
    sti
    mov si, msg_boot
    call print
    mov si, dap
    mov dl, [boot_drive]
    mov ah, 0x42
    int 0x13
    jc disk_error
    mov dl, [boot_drive]
    jmp 0x0000:STAGE2_ADDR
disk_error:
    mov si, msg_err
    call print
.hang:
    cli
    hlt
    jmp .hang
print:
    lodsb
    test al, al
    jz .done
    mov ah, 0x0E
    xor bh, bh
    int 0x10
    jmp print
.done:
    ret
msg_boot db "Stage1 OK", 13, 10, 0
msg_err  db "Disk read error", 13, 10, 0
boot_drive db 0
align 4
dap:
    db 0x10, 0
    dw STAGE2_SECTORS
    dw STAGE2_ADDR, 0
    dq 1
times 510 - ($ - $$) db 0
dw 0xAA55
