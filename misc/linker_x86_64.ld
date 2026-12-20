OUTPUT_FORMAT(elf64-x86-64)
OUTPUT_ARCH(i386:x86-64)
ENTRY(_start)
KERNEL_VMA  = 0xffffffff80000000;
KERNEL_PHYS = 0x100000;
PHDRS
{
    text   PT_LOAD FLAGS(5);
    rodata PT_LOAD FLAGS(4);
    data   PT_LOAD FLAGS(6);
}
SECTIONS
{
    . = KERNEL_VMA + KERNEL_PHYS;
    __kernel_start = .;
    __start_text = .;
    .text : AT(ADDR(.text) - KERNEL_VMA)
    {
        *(.text.boot)
        *(.text .text.*)
    } :text
    . = ALIGN(4096);
    __stop_text = .;
    __start_rodata = .;
    .rodata : AT(ADDR(.rodata) - KERNEL_VMA)
    {
        *(.rodata .rodata.*)
    } :rodata
    . = ALIGN(4096);
    __stop_rodata = .;
    __start_data = .;
    .data : AT(ADDR(.data) - KERNEL_VMA)
    {
        *(.data .data.*)
    } :data
    . = ALIGN(16);
    __bss_start = .;
    .bss : AT(ADDR(.bss) - KERNEL_VMA)
    {
        *(.bss .bss.*)
        *(COMMON)
    } :data
    . = ALIGN(4096);
    __bss_end = .;
    __stop_data = .;
    __kernel_end = .;
    /DISCARD/ :
    {
        *(.eh_frame*)
        *(.note .note.*)
        *(.comment)
    }
}
