/*
Linker script for Stages (STM32F373, 256k flash, 32k RAM).

stmlib's application_large script, plus one check: the firmware (its code
and the initial values of .data, stored after it) must end before
__dobbel_storage_start, where Cirrostratus Stages' settings pages start. The
address comes from stages/makefile (DOBBEL_STORAGE_START, --defsym), the same
place the code gets it from, so the two can't disagree. A firmware that does
not fit stops the build, instead of being erased by the first settings save.
*/

ENTRY(Reset_Handler)

_estack = 0x20008000;

_Min_Heap_Size = 0;
_Min_Stack_Size = 0x400;


MEMORY
{
  RAM (xrw)        : ORIGIN = 0x20000000, LENGTH = 32K
  FLASH (rx)       : ORIGIN = 0x08008000, LENGTH = 224K
}

SECTIONS
{
  .isr_vector :
  {
    . = ALIGN(16);
    KEEP(*(.isr_vector))            /* Startup code */
    . = ALIGN(16);
  } >FLASH

  .flashtext :
  {
    . = ALIGN(16);
    *(.flashtext)            /* Startup code */
    . = ALIGN(16);
  } >FLASH

  .text :
  {
    . = ALIGN(16);
    *(.text)                   /* remaining code */
    *(.text.*)                 /* remaining code */
    *(.rodata)                 /* read-only data (constants) */
    *(.rodata*)
    *(.glue_7)
    *(.glue_7t)
    KEEP (*(.init))
    KEEP (*(.fini))
    
    . = ALIGN(4);
    __init_array_start = .;
    KEEP(*(.init_array))      /* C++ constructors */
    KEEP(*(.ctors))           /* and vtable init */
    __init_array_end = .;
    
    . = ALIGN(16);
     _etext = .;
     _sidata = _etext;
  } >FLASH
  
  .data : AT ( _sidata )
  {
    . = ALIGN(16);
    _sdata = . ;
    *(.ramtext*)
    . = ALIGN(16);
    *(.data*)
    *(.data.*)
    . = ALIGN(16);
     _edata = . ;
  } >RAM

  /* The code ends at _sidata; .data's initial values follow it in flash.
     (AT() keeps them out of the FLASH region's own overflow check.) */
  ASSERT(_sidata + SIZEOF(.data) <= __dobbel_storage_start,
         "Stages firmware too big: it runs into Cirrostratus Stages' settings pages (DOBBEL_STORAGE_START in stages/makefile)")

  .bss :
  {
    . = ALIGN(16);
    _sbss = .;
    *(.bss)
    *(.bss*)
    *(COMMON)
    . = ALIGN(16);
   _ebss = . ;
  } >RAM
  
  PROVIDE ( end = _ebss );
  PROVIDE ( _end = _ebss );
  
  ._user_heap_stack :
  {
    . = ALIGN(16);
    PROVIDE ( end = . );
    PROVIDE ( _end = . );
    . = . + _Min_Heap_Size;
    . = . + _Min_Stack_Size;
    . = ALIGN(16);
  } >RAM
  
  DISCARD :
  {
    libc.a ( * )
    libm.a ( * )
    libgcc.a ( * )
  }
}
