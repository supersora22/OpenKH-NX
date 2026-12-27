/* A module that rtld loads as a subsdk: code, read-only data and data, each in its own pages */
OUTPUT_FORMAT(elf64-littleaarch64)
OUTPUT_ARCH(aarch64)
ENTRY(__module_start)
PHDRS { text PT_LOAD FLAGS(5); ro PT_LOAD FLAGS(4); data PT_LOAD FLAGS(6); dyn PT_DYNAMIC; }
SECTIONS {
  . = 0;
  .text : { KEEP(*(.text.crt0)) *(.text .text.*) } :text
  .plt : { *(.plt .plt.*) } :text
  . = ALIGN(0x1000);
  .rodata : { KEEP(*(.rodata.mod0)) *(.rodata .rodata.*) } :ro
  .hash : { *(.hash) } :ro
  .dynsym : { *(.dynsym) } :ro
  .dynstr : { *(.dynstr) } :ro
  .rela.dyn : { *(.rela.*) } :ro
  .eh_frame_hdr : { HIDDEN(__eh_hdr_start = .); *(.eh_frame_hdr) HIDDEN(__eh_hdr_end = .); } :ro
  .eh_frame : { KEEP(*(.eh_frame)) } :ro
  .note.gnu.build-id : { *(.note.gnu.build-id) } :ro
  . = ALIGN(0x1000);
  .data : { *(.data .data.*) } :data
  .got : { *(.got.plt) *(.got) } :data
  .dynamic : { HIDDEN(__dynamic = .); *(.dynamic) } :data :dyn
  . = ALIGN(0x1000);
  .bss : { HIDDEN(__bss_start = .); *(.bss .bss.*) *(COMMON) . = ALIGN(8); HIDDEN(__bss_end = .); } :data
  /DISCARD/ : { *(.interp) *(.comment) }
}
