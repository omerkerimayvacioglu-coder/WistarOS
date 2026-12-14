.intel_syntax noprefix

.global enter_user_mode
.type enter_user_mode,@function
.extern user_mode_return_rsp

/* void enter_user_mode(uint64_t entry, uint64_t user_stack); */
enter_user_mode:
    pushfq                     /* Restore the kernel's interrupt state on exit. */
    cli
    /* Preserve the kernel caller's callee-saved registers for process exit. */
    push rbx
    push rbp
    push r12
    push r13
    push r14
    push r15
    mov [rip + user_mode_return_rsp], rsp
    push 0x1B                    /* user SS: GDT entry 3 (data), RPL 3 */
    push rsi                     /* user RSP */
    pushfq
    or qword ptr [rsp], 0x200    /* IF */
    push 0x23                    /* user CS: GDT entry 4 (code), RPL 3 */
    push rdi                     /* user RIP */
    iretq
