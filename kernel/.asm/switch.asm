.global switch_to_task
.type switch_to_task, @function
.global task_return_trampoline
.type task_return_trampoline, @function

/* A task entry returns with RSP%16 == 0. Align it for a normal C entry. */
task_return_trampoline:
    subq $8, %rsp
    jmp task_exit

switch_to_task:
    /* Save current registers onto active stack */
    pushfq
    pushq %rax
    pushq %rbx
    pushq %rcx
    pushq %rdx
    pushq %rsi
    pushq %rdi
    pushq %rbp
    pushq %r8
    pushq %r9
    pushq %r10
    pushq %r11
    pushq %r12
    pushq %r13
    pushq %r14
    pushq %r15

    /* Store active RSP into *old_rsp (%rdi) */
    movq %rsp, (%rdi)

    /* Load target RSP from new_rsp (%rsi) */
    movq %rsi, %rsp

    /* Restore target registers from new stack */
    popq %r15
    popq %r14
    popq %r13
    popq %r12
    popq %r11
    popq %r10
    popq %r9
    popq %r8
    popq %rbp
    popq %rdi
    popq %rsi
    popq %rdx
    popq %rcx
    popq %rbx
    popq %rax
    popfq

    ret
