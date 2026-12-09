/*
 * Linker script for STM32F446RE (512 KB Flash, 128 KB SRAM)
 *
 * Memory map (RM0390, section 2.3):
 *   Flash   0x0800_0000 - 0x0807_FFFF  512 KB  (sectors 0-3: 16K, 4: 64K, 5-7: 128K)
 *   SRAM1   0x2000_0000 - 0x2001_BFFF  112 KB
 *   SRAM2   0x2001_C000 - 0x2001_FFFF   16 KB  (contiguous with SRAM1)
 *
 * Flash sector 7 (0x0806_0000, 128 KB) is kept out of the code region and
 * reserved for data written at run time (saved event log).
 *
 * .noinit is RAM that the startup code neither copies nor zeroes, so its
 * contents survive a software/watchdog/fault reset (not a power cycle).
 * It holds the fault record and the event log.
 *
 * The stack grows down from the top of SRAM. Heap starts right after .bss
 * and grows up towards the stack. _Min_Heap_Size/_Min_Stack_Size only
 * reserve space so the link fails if static data eats into them.
 *
 * _stack_limit marks the bottom of the stack reservation. _sbrk never
 * hands out memory above it, and the lowest 256 bytes of the stack are an
 * MPU no-access guard (Module 6), so an overflow faults instead of
 * silently overwriting the heap.
 */

ENTRY(Reset_Handler)

_Min_Heap_Size  = 0x0800;   /* 2 KB  */
_Min_Stack_Size = 0x1000;   /* 4 KB  */

MEMORY
{
  FLASH   (rx)  : ORIGIN = 0x08000000, LENGTH = 384K   /* sectors 0-6 */
  STORAGE (r)   : ORIGIN = 0x08060000, LENGTH = 128K   /* sector 7    */
  RAM     (xrw) : ORIGIN = 0x20000000, LENGTH = 128K
}

_estack = ORIGIN(RAM) + LENGTH(RAM);
_storage_start = ORIGIN(STORAGE);
_storage_size  = LENGTH(STORAGE);
_stack_limit   = _estack - _Min_Stack_Size;

SECTIONS
{
  /* Vector table must be first: the core fetches SP and PC from 0x0800_0000
     (aliased to 0x0000_0000 when booting from main flash). */
  .isr_vector :
  {
    . = ALIGN(4);
    KEEP(*(.isr_vector))
    . = ALIGN(4);
  } >FLASH

  .text :
  {
    . = ALIGN(4);
    *(.text)
    *(.text*)
    *(.glue_7)
    *(.glue_7t)
    *(.eh_frame)
    KEEP(*(.init))
    KEEP(*(.fini))
    . = ALIGN(4);
    _etext = .;
  } >FLASH

  .rodata :
  {
    . = ALIGN(4);
    *(.rodata)
    *(.rodata*)
    . = ALIGN(4);
  } >FLASH

  .ARM.extab : { *(.ARM.extab* .gnu.linkonce.armextab.*) } >FLASH

  .ARM :
  {
    __exidx_start = .;
    *(.ARM.exidx*)
    __exidx_end = .;
  } >FLASH

  .preinit_array :
  {
    PROVIDE_HIDDEN(__preinit_array_start = .);
    KEEP(*(.preinit_array*))
    PROVIDE_HIDDEN(__preinit_array_end = .);
  } >FLASH

  .init_array :
  {
    PROVIDE_HIDDEN(__init_array_start = .);
    KEEP(*(SORT(.init_array.*)))
    KEEP(*(.init_array*))
    PROVIDE_HIDDEN(__init_array_end = .);
  } >FLASH

  .fini_array :
  {
    PROVIDE_HIDDEN(__fini_array_start = .);
    KEEP(*(SORT(.fini_array.*)))
    KEEP(*(.fini_array*))
    PROVIDE_HIDDEN(__fini_array_end = .);
  } >FLASH

  /* Initialised data: lives in RAM (VMA) but its initial values are stored
     in flash (LMA). Reset_Handler copies _sidata -> [_sdata, _edata). */
  _sidata = LOADADDR(.data);

  .data :
  {
    . = ALIGN(4);
    _sdata = .;
    *(.data)
    *(.data*)
    *(.RamFunc)
    *(.RamFunc*)
    . = ALIGN(4);
    _edata = .;
  } >RAM AT> FLASH

  /* Zero-initialised data: cleared by Reset_Handler. */
  .bss (NOLOAD) :
  {
    . = ALIGN(4);
    _sbss = .;
    __bss_start__ = _sbss;
    *(.bss)
    *(.bss*)
    *(COMMON)
    . = ALIGN(4);
    _ebss = .;
    __bss_end__ = _ebss;
  } >RAM

  /* Survives soft resets: not zeroed, not initialised. */
  .noinit (NOLOAD) :
  {
    . = ALIGN(4);
    _snoinit = .;
    *(.noinit)
    *(.noinit*)
    . = ALIGN(4);
    _enoinit = .;
  } >RAM

  /* Reservation check only - nothing is placed here. */
  ._user_heap_stack (NOLOAD) :
  {
    . = ALIGN(8);
    PROVIDE(end = .);
    PROVIDE(_end = .);
    . = . + _Min_Heap_Size;
    . = . + _Min_Stack_Size;
    . = ALIGN(8);
  } >RAM

  .ARM.attributes 0 : { *(.ARM.attributes) }
}
