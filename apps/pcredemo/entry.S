.option push
.option norelax
.macro PC_FDICALL_T0
    .word 0x000290fb
.endm
.section .text
.balign 8
.global _check_dasics
.type _check_dasics,@function
_check_dasics:
    lla gp, __global_pointer$
    lla t0, copy____curbrk
    lla t1, __curbrk
    sd t1, 0(t0)
    tail _start
.size _check_dasics, .-_check_dasics
.global umain_main
.type umain_main,@function
umain_main:
    tail main
.size umain_main, .-umain_main

/* The vendored libc uses this ABI for trusted init/fini callbacks. */
.balign 8
.global lib_call
.type lib_call,@function
lib_call:
    mv t0,a0
    lla t1,__pc_text_start
    bltu t0,t1,.Lbad_callback
    lla t1,__pc_text_end
    bgeu t0,t1,.Lbad_callback
    addi sp,sp,-16
    sd ra,8(sp)
    mv a0,a1
    mv a1,a2
    mv a2,a3
    mv a3,a4
    mv a4,a5
    mv a5,a6
    mv a6,a7
    jalr ra,t0,0
    ld ra,8(sp)
    addi sp,sp,16
    ret
.Lbad_callback:
    li a0,1
    tail pc_contract_failure
.size lib_call,.-lib_call

/* No trusted continuation state is stored on the untrusted stack. */
.balign 8
.global pc_invoke_asm
.type pc_invoke_asm,@function
pc_invoke_asm:
    mv t0,a0
    mv t1,a1
    lla t2,pc_context
    sd sp,0(t2)
    sd ra,8(t2)
    sd gp,16(t2)
    sd tp,24(t2)
    sd s0,32(t2)
    sd s1,40(t2)
    sd s2,48(t2)
    sd s3,56(t2)
    sd s4,64(t2)
    sd s5,72(t2)
    sd s6,80(t2)
    sd s7,88(t2)
    sd s8,96(t2)
    sd s9,104(t2)
    sd s10,112(t2)
    sd s11,120(t2)
    csrr t3,0x8b1
    sd t3,128(t2)
    csrr t3,0x8b2
    sd t3,136(t2)
    fsd fs0,160(t2)
    fsd fs1,168(t2)
    fsd fs2,176(t2)
    fsd fs3,184(t2)
    fsd fs4,192(t2)
    fsd fs5,200(t2)
    fsd fs6,208(t2)
    fsd fs7,216(t2)
    fsd fs8,224(t2)
    fsd fs9,232(t2)
    fsd fs10,240(t2)
    fsd fs11,248(t2)
    frcsr t3
    sd t3,256(t2)
    lla sp,pc_untrusted_stack
    li t3,262144
    add sp,sp,t3
    ld a0,0(t1)
    ld a1,8(t1)
    ld a2,16(t1)
    ld a3,24(t1)
    ld a4,32(t1)
    ld a5,40(t1)
    ld a6,48(t1)
    ld a7,56(t1)
    .global pc_call_instruction
pc_call_instruction:
    PC_FDICALL_T0
    .global pc_call_return
pc_call_return:
    /* Reconstruct this address PC-relatively; no untrusted register is trusted. */
    lla t0,pc_context
    sd a0,264(t0)
    lla t1,pc_untrusted_stack
    li t2,262144
    add t1,t1,t2
    bne sp,t1,.Lbad_stack
    ld t1,128(t0)
    csrw 0x8b1,t1
    ld t1,136(t0)
    csrw 0x8b2,t1
    fld fs0,160(t0)
    fld fs1,168(t0)
    fld fs2,176(t0)
    fld fs3,184(t0)
    fld fs4,192(t0)
    fld fs5,200(t0)
    fld fs6,208(t0)
    fld fs7,216(t0)
    fld fs8,224(t0)
    fld fs9,232(t0)
    fld fs10,240(t0)
    fld fs11,248(t0)
    ld t1,256(t0)
    fscsr t1
    ld sp,0(t0)
    ld ra,8(t0)
    ld gp,16(t0)
    ld tp,24(t0)
    ld s0,32(t0)
    ld s1,40(t0)
    ld s2,48(t0)
    ld s3,56(t0)
    ld s4,64(t0)
    ld s5,72(t0)
    ld s6,80(t0)
    ld s7,88(t0)
    ld s8,96(t0)
    ld s9,104(t0)
    ld s10,112(t0)
    ld s11,120(t0)
    ld a0,264(t0)
    ret
.Lbad_stack:
    ld sp,0(t0)
    ld gp,16(t0)
    ld tp,24(t0)
    li a0,2
    tail pc_contract_failure
.size pc_invoke_asm,.-pc_invoke_asm

.balign 8
.global pc_maincall
.type pc_maincall,@function
pc_maincall:
    mv t0,sp
    lla sp,pc_service_stack
    li t1,65536-80
    add sp,sp,t1
    sd t0,0(sp)
    sd ra,8(sp)
    sd gp,16(sp)
    sd tp,24(sp)
    csrr t1,0x8b1
    sd t1,32(sp)
    csrr t1,0x8b2
    sd t1,40(sp)
    lla t1,pc_context
    ld gp,16(t1)
    ld tp,24(t1)
    mv a2,ra
    mv a3,t0
    call pc_service
    ld t1,32(sp)
    csrw 0x8b1,t1
    ld t1,40(sp)
    csrw 0x8b2,t1
    ld ra,8(sp)
    ld gp,16(sp)
    ld tp,24(sp)
    ld sp,0(sp)
    ret
.size pc_maincall,.-pc_maincall

.balign 8
.global pc_trap_entry
.type pc_trap_entry,@function
pc_trap_entry:
    lla sp,pc_trap_stack
    li t0,16384
    add sp,sp,t0
    lla t0,pc_context
    ld gp,16(t0)
    ld tp,24(t0)
    csrr a0,ucause
    csrr a1,uepc
    csrr a2,utval
    csrr a3,0x8b3
    tail pc_fault
.size pc_trap_entry,.-pc_trap_entry

.section .ulibtext.services,"ax",@progbits
.balign 8
.global maincall_malloc
.type maincall_malloc,@function
maincall_malloc:
    mv a1,a0
    li a0,0
    lla t0,pc_maincall
    jr t0
.size maincall_malloc,.-maincall_malloc
.global maincall_free
.type maincall_free,@function
maincall_free:
    mv a1,a0
    li a0,1
    lla t0,pc_maincall
    jr t0
.size maincall_free,.-maincall_free

.section .pcre.utdata.anchor,"awT",@progbits
.balign 8
.global pc_utdata_anchor
.type pc_utdata_anchor,@tls_object
pc_utdata_anchor: .quad 0
.size pc_utdata_anchor,8
.section .pcre.utbss.anchor,"awT",@nobits
.balign 8
.global pc_utbss_anchor
.type pc_utbss_anchor,@tls_object
pc_utbss_anchor: .zero 8
.size pc_utbss_anchor,8
.option pop
.section .note.GNU-stack,"",@progbits
