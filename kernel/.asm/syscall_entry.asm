.intel_syntax noprefix

.globl syscall_entry
.extern syscall_dispatch
.extern user_mode_return_rsp
.equ SYSCALL_RETURN_TO_KERNEL, 0x57535452

.section .bss
.align 16
syscall_user_rsp:
    .quad 0
.align 16
kernel_stack_bottom:
    .space 8192
kernel_stack_top:

.section .text
syscall_entry:
    /* Keep the user RSP without clobbering its callee-saved R12 register. */
    mov [rip + syscall_user_rsp], rsp
    lea rsp, [kernel_stack_top]

    /* 2. Kullanıcı bağlamını (context) Kernel Stack üzerine kaydediyoruz */
    push qword ptr 0x1B        /* User SS: data selector (0x18 | RPL 3) */
    push qword ptr [rip + syscall_user_rsp] /* User RSP */
    push r11                   /* User RFLAGS (syscall tarafından R11'e atılmıştı) */
    push qword ptr 0x23        /* User CS: code selector (0x20 | RPL 3) */
    push rcx                   /* User RIP (syscall tarafından RCX'e atılmıştı) */

    /* Genel amaçlı yazmaçları sakla */
    push rax
    push rbx
    push rcx
    push rdx
    push rsi
    push rdi
    push rbp
    push r8
    push r9
    push r10
    push r11
    push r12
    push r13
    push r14
    push r15

    /* 3. C Fonksiyonu için parametreleri düzenle */
    /* C İmzası: syscall_dispatch(num [RDI], arg1 [RSI], arg2 [RDX], arg3 [RCX], arg4 [R8], arg5 [R9]) */
    /* User Girdisi: num [RAX], arg1 [RDI], arg2 [RSI], arg3 [RDX], arg4 [R10], arg5 [R8] */
    mov r9, r8                 /* arg5 (User R8) -> 6. Parametre (C R9) */
    mov r8, r10                /* arg4 (User R10) -> 5. Parametre (C R8) */
    mov rcx, rdx               /* arg3 (User RDX) -> 4. Parametre (C RCX) */
    mov rdx, rsi               /* arg2 (User RSI) -> 3. Parametre (C RDX) */
    mov rsi, rdi               /* arg1 (User RDI) -> 2. Parametre (C RSI) */
    mov rdi, rax               /* num (User RAX)  -> 1. Parametre (C RDI) */

    cld                        /* System V ABI gereği Direction Flag temizlenir */
    call syscall_dispatch

    cmp rax, SYSCALL_RETURN_TO_KERNEL
    je .return_to_kernel

    /* C fonksiyonundan dönen RAX değerini stack'teki RAX konumuna yaz */
    mov [rsp + 112], rax

    /* 4. Genel amaçlı yazmaçları geri yükle */
    pop r15
    pop r14
    pop r13
    pop r12
    pop r11
    pop r10
    pop r9
    pop r8
    pop rbp
    pop rdi
    pop rsi
    pop rdx
    pop rcx
    pop rbx
    pop rax                    /* Dönüş değeri güncellenmiş RAX çekilir */

    /* 5. SYSRET öncesi kullanıcı bağlamını geri yükle */
    pop rcx                    /* User RIP -> RCX */
    add rsp, 8                 /* CS atlanır */
    pop r11                    /* User RFLAGS -> R11 */
    pop rsp                    /* User RSP çekilir (SS atlanır) */

    sysretq

.return_to_kernel:
    /* Abandon the syscall stack and resume the kernel caller of exec. */
    mov rsp, [rip + user_mode_return_rsp]
    mov qword ptr [rip + user_mode_return_rsp], 0
    test rsp, rsp
    jz .halt
    pop r15
    pop r14
    pop r13
    pop r12
    pop rbp
    pop rbx
    pop rax                    /* saved kernel RFLAGS */
    push rax
    popfq
    ret

.halt:
    cli
    hlt
    jmp .halt
