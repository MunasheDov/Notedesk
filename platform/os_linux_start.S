/*
 * Ultra-Portable Linux x86-64 ELF Entrypoint (GLIBC_2.2.5 floor).
 *
 * Replaces glibc 2.34+ Scrt1.o so release binaries bind __libc_start_main@GLIBC_2.2.5
 * instead of __libc_start_main@GLIBC_2.34, while running .init_array constructors
 * identically on both glibc 2.3.2..2.33 and glibc 2.34+.
 *
 * Link release binaries with: -nostartfiles <os_linux_start.o>
 */

#include <features.h>

#if defined(__x86_64__) && defined(__GLIBC__) && !defined(OS_LINUX_NO_GLIBC_COMPAT)

    .text
    .globl _start
    .type _start, @function
_start:
    .byte 0xf3, 0x0f, 0x1e, 0xfa    /* endbr64 (harmless NOP on pre-CET CPUs) */
    xorl %ebp, %ebp                 /* ABI: deepest stack frame marker */
    movq %rdx, %r9                  /* arg 6: rtld_fini (from dynamic linker) */
    popq %rsi                       /* arg 2: argc */
    movq %rsp, %rdx                 /* arg 3: argv */
    andq $-16, %rsp                 /* 16-byte SysV ABI stack alignment */
    pushq %rax                      /* alignment pad before 7th argument */
    pushq %rsp                      /* arg 7: stack_end */
    leaq __os_csu_fini(%rip), %r8   /* arg 5: fini */
    leaq __os_csu_init(%rip), %rcx  /* arg 4: init (.init_array runner) */
    leaq main(%rip), %rdi           /* arg 1: main (PIE-safe, works with -fvisibility=hidden) */
    call __libc_start_main@PLT
    hlt
    .size _start, .-_start

    .type __os_csu_init, @function
__os_csu_init:
    .byte 0xf3, 0x0f, 0x1e, 0xfa    /* endbr64 */
    pushq %r15
    pushq %r14
    pushq %r13
    pushq %r12
    pushq %rbp
    pushq %rbx
    subq $8, %rsp                   /* 6 pushes + ret addr + 8B => 16B aligned */
    movq %rdi, %r15                 /* save argc */
    movq %rsi, %r14                 /* save argv */
    movq %rdx, %r13                 /* save envp */
    leaq __init_array_start(%rip), %r12
    leaq __init_array_end(%rip), %rbp
    subq %r12, %rbp
    sarq $3, %rbp                   /* count = (__init_array_end - __init_array_start) / 8 */
    xorl %ebx, %ebx
    testq %rbp, %rbp
    je .Linit_done
.Linit_loop:
    movq %r15, %rdi
    movq %r14, %rsi
    movq %r13, %rdx
    call *(%r12, %rbx, 8)
    addq $1, %rbx
    cmpq %rbp, %rbx
    jne .Linit_loop
.Linit_done:
    addq $8, %rsp
    popq %rbx
    popq %rbp
    popq %r12
    popq %r13
    popq %r14
    popq %r15
    ret
    .size __os_csu_init, .-__os_csu_init

    .type __os_csu_fini, @function
__os_csu_fini:
    .byte 0xf3, 0x0f, 0x1e, 0xfa    /* endbr64 */
    ret
    .size __os_csu_fini, .-__os_csu_fini

    .symver __libc_start_main, __libc_start_main@GLIBC_2.2.5

#endif

    .section .note.GNU-stack,"",@progbits
