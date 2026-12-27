.section .text.crt0, "ax"
.global __module_start
.hidden __module_start
__module_start:
    b .
    .word mod0 - __module_start
.section .rodata.mod0, "a"
.align 2
mod0:
    .ascii "MOD0"
    .word __dynamic - mod0
    .word __bss_start - mod0
    .word __bss_end - mod0
    .word __eh_hdr_start - mod0
    .word __eh_hdr_end - mod0
    .word moduleObject - mod0
