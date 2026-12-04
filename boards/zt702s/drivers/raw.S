/* Memory accesses and calls the monitor makes on the host's request. They are single instructions at
   known places so that mon_fault (mon.c) can step over one that faults. */
    .syntax unified
    .cpu cortex-m4
    .thumb
    .section .text.raw, "ax", %progbits

    .global raw_r8, raw_r16, raw_r32, raw_w8, raw_w16, raw_w32, raw_call, raw_call_abort

    .thumb_func
raw_r8:
    ldrb    r0, [r0]
    bx      lr
    .thumb_func
raw_r16:
    ldrh    r0, [r0]
    bx      lr
    .thumb_func
raw_r32:
    ldr     r0, [r0]
    bx      lr

/* A write to a bad address may fault a few instructions late (write buffer): wait for it here. */
    .thumb_func
raw_w8:
    strb    r1, [r0]
    dsb
    isb
    bx      lr
    .thumb_func
raw_w16:
    strh    r1, [r0]
    dsb
    isb
    bx      lr
    .thumb_func
raw_w32:
    str     r1, [r0]
    dsb
    isb
    bx      lr

/* uint32_t raw_call(uint32_t fn, const uint32_t args[4]): fn(args[0..3]). */
    .thumb_func
raw_call:
    push    {r3-r11, lr}
    ldr     r2, =mon_call_sp
    str     sp, [r2]
    mov     r12, r0
    ldm     r1, {r0-r3}
    blx     r12
    pop     {r3-r11, pc}

/* mon_fault sends a call that faulted here: back to raw_call's caller with its registers. */
    .thumb_func
raw_call_abort:
    ldr     r2, =mon_call_sp
    ldr     sp, [r2]
    movs    r0, #0
    pop     {r3-r11, pc}

    .ltorg
