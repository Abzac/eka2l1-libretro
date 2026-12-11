.syntax unified
.thumb
.text
.global ngage_choices
.type ngage_choices, %function
.thumb_func
ngage_choices:
    ldr r2, [r0]                /* first field of the private platform row: id */
    cmp r2, #54
    beq 1f
    ldr r3, =0x2b80d            /* ordinary MU1 4.0.4 core list for every other platform */
    bx r3
1:  ldr r2, =0xeb514            /* the stock chooser's writable items array */
    adr r3, ngvm
    str r3, [r2]
    adr r3, eka
    str r3, [r2, #4]
    str.w r2, [r1, #412]
    movs r0, #2
    bx lr
    .balign 4
ngvm: .asciz "NGVM_libretro.so"
    .balign 4
eka:  .asciz "EKA2L1_libretro.so"
    .ltorg
