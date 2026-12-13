/* SPDX-License-Identifier: MIT */
/* STM32F303RE: 512K flash, 64K SRAM, 16K CCM (RM0316, DS9118) */

ENTRY(Reset_Handler)

/* Application flash window; moved behind the bootloader in Stage 9 */
_app_flash_origin = 0x08000000;
_app_flash_length = 512K;

_Min_Heap_Size  = 0x200;  /* newlib heap */
_Min_Stack_Size = 0x400;  /* MSP: main + ISRs; Kestrel tasks have own stacks */

MEMORY {
    FLASH  (rx)  : ORIGIN = _app_flash_origin, LENGTH = _app_flash_length
    RAM    (xrw) : ORIGIN = 0x20000000, LENGTH = 64K
    CCMRAM (xrw) : ORIGIN = 0x10000000, LENGTH = 16K  /* no DMA access */
}

_estack = ORIGIN(RAM) + LENGTH(RAM);

SECTIONS {
    .isr_vector : {
        . = ALIGN(4);
        KEEP(*(.isr_vector))
        . = ALIGN(4);
    } >FLASH

    .text : {
        . = ALIGN(4);
        *(.text) *(.text*)
        *(.glue_7) *(.glue_7t)
        KEEP(*(.init))
        KEEP(*(.fini))
        . = ALIGN(4);
        _etext = .;
    } >FLASH

    .rodata : {
        . = ALIGN(4);
        *(.rodata) *(.rodata*)
        . = ALIGN(4);
    } >FLASH

    .ARM.extab : ALIGN(4) {
        *(.ARM.extab* .gnu.linkonce.armextab.*)
    } >FLASH

    .ARM.exidx : ALIGN(4) {
        __exidx_start = .;
        *(.ARM.exidx*)
        __exidx_end = .;
    } >FLASH

    .preinit_array : ALIGN(4) {
        PROVIDE_HIDDEN(__preinit_array_start = .);
        KEEP(*(.preinit_array*))
        PROVIDE_HIDDEN(__preinit_array_end = .);
    } >FLASH

    .init_array : ALIGN(4) {
        PROVIDE_HIDDEN(__init_array_start = .);
        KEEP(*(SORT(.init_array.*)))
        KEEP(*(.init_array*))
        PROVIDE_HIDDEN(__init_array_end = .);
    } >FLASH

    .fini_array : ALIGN(4) {
        PROVIDE_HIDDEN(__fini_array_start = .);
        KEEP(*(SORT(.fini_array.*)))
        KEEP(*(.fini_array*))
        PROVIDE_HIDDEN(__fini_array_end = .);
    } >FLASH

    _sidata = LOADADDR(.data);

    .data : {
        . = ALIGN(4);
        _sdata = .;
        *(.data) *(.data*)
        *(.RamFunc) *(.RamFunc*)
        . = ALIGN(4);
        _edata = .;
    } >RAM AT> FLASH

    _siccmram = LOADADDR(.ccmram);

    .ccmram : {
        . = ALIGN(4);
        _sccmram = .;
        *(.ccmram) *(.ccmram*)
        . = ALIGN(4);
        _eccmram = .;
    } >CCMRAM AT> FLASH

    .bss (NOLOAD) : {
        . = ALIGN(4);
        _sbss = .;
        __bss_start__ = _sbss;
        *(.bss) *(.bss*)
        *(COMMON)
        . = ALIGN(4);
        _ebss = .;
        __bss_end__ = _ebss;
    } >RAM

    ._user_heap_stack (NOLOAD) : {
        . = ALIGN(8);
        PROVIDE(end = .);
        PROVIDE(_end = .);
        . = . + _Min_Heap_Size;
        . = . + _Min_Stack_Size;
        . = ALIGN(8);
    } >RAM

    /DISCARD/ : {
        libc.a(*) libm.a(*) libgcc.a(*)
    }

    .ARM.attributes 0 : { *(.ARM.attributes) }
}
