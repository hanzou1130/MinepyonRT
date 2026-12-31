STACKSIZE .set 4096

    .section ".stack.bss", bss
    .align 4
    .ds STACKSIZE
    .align 4
_stacktop:

    .section ".INIT_DSEC.const", const
    .align 4
    .dw #__s.data, #__e.data, #__s.data.R

    .section ".INIT_BSEC.const", const
    .align 4
    .dw #__s.bss, #__e.bss

; DeepSTOP-retained state; intentionally excluded from the BSS initialization table.
    .section ".retention", bss
    .align 4
    .public _ThreadENC_Retention
_ThreadENC_Retention:
    .ds 20

    .section ".text", text
    .public __cstart
    .align 2
__cstart:
    mov #_stacktop, sp
    mov #__gp_data, gp
    mov #__ep_data, ep

    mov #__s.INIT_DSEC.const, r6
    mov #__e.INIT_DSEC.const, r7
    mov #__s.INIT_BSEC.const, r8
    mov #__e.INIT_BSEC.const, r9
    jarl32 __INITSCT_RH, lp

    stsr 6, r10, 1
    shl 21, r10
    shr 30, r10
    bz .L.no_fpu
    stsr 5, r10, 0
    movhi 0x0001, r0, r11
    or r11, r10
    ldsr r10, 5, 0
    movhi 0x0002, r0, r11
    ldsr r11, 6, 0
    ldsr r0, 7, 0
.L.no_fpu:
    stsr 5, r10, 0
    andi 0xFFDF, r10, r10
    ldsr r10, 3, 0
    mov #_buttonEvent, r6
;-------------------------------------------------------------------------------------------------
;   Kerenl_Constructor
;-------------------------------------------------------------------------------------------------
    jarl _Kernel_Constructor, lp
    mov #_exit, lp
    mov #_main, r10
    ldsr r10, 2, 0
    feret

_exit:
;-------------------------------------------------------------------------------------------------
;   Kerenl_Destructor
;-------------------------------------------------------------------------------------------------
    jarl _Kernel_Destructor, lp
.L.exit_loop:
    br .L.exit_loop

    .section ".data", data
.L.empty.data:
    .section ".bss", bss
.L.empty.bss:
    .section ".const", const
.L.empty.const:
    .section ".text", text
.L.empty.text:
