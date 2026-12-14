#include "../include/task.h"
#include "../include/heap.h"
#include "../include/debug.h"
#include "../include/string.h"
#include "../include/pit.h"

static struct task *current_task = 0;
static struct task *task_list = 0;
static uint64_t next_task_id = 1;
static struct task main_task;
extern void task_return_trampoline(void);

void task_exit(void)
{
    if (current_task) {
        debug_write("task: task '");
        debug_write(current_task->name);
        debug_write("' exited.\n");
        current_task->state = TASK_DEAD;
    }
    task_schedule();

    /* Fallback infinite loop */
    while (1) {
        __asm__ volatile("hlt");
    }
}

void task_init(void)
{
    debug_write("task: initializing multitasking system\n");

    main_task.id = 0;
    strcpy(main_task.name, "kernel_main");
    main_task.state = TASK_RUNNING;
    main_task.stack_base = 0;
    main_task.stack_size = 0;

    /* FIX #1: stack_top'i gerçek RSP'den al (0 değil) */
    uint64_t current_rsp;
    __asm__ volatile("mov %%rsp, %0" : "=r"(current_rsp));
    main_task.stack_top = (void *)current_rsp;

    main_task.next = &main_task;

    current_task = &main_task;
    task_list = &main_task;

    debug_write("task: main kernel task initialized\n");
}

struct task *task_create(const char *name, void (*entry_point)(void))
{
    if (!name || !entry_point) return 0;
    debug_write("task: creating task\n");

    struct task *t = (struct task *)kmalloc(sizeof(struct task));
    if (!t) {
        debug_write("task: failed to allocate task structure!\n");
        return 0;
    }
    debug_write("task: task olusturuldu\n");

    void *stack = kmalloc(TASK_STACK_SIZE);
    if (!stack) {
        debug_write("task: failed to allocate task stack!\n");
        kfree(t);
        return 0;
    }
    debug_write("task: stack olusturuldu\n");

    t->id = next_task_id++;
    strncpy(t->name, name, sizeof(t->name) - 1);
    t->name[sizeof(t->name) - 1] = '\0';  /* FIX #4: null-terminator garantisi */
    t->state = TASK_READY;
    t->stack_base = stack;
    t->stack_size = TASK_STACK_SIZE;

    /* Stack frame hazırla */
    uintptr_t stack_end = (uintptr_t)stack + TASK_STACK_SIZE;
    uint64_t *rsp = (uint64_t *)((stack_end & ~0xFULL) - sizeof(uint64_t));

    /* Return target if the task function exits, then its initial RIP. */
    *(--rsp) = 0;
    *(--rsp) = (uint64_t)task_return_trampoline;
    *(--rsp) = (uint64_t)entry_point;

    /* switch_to_task restores RFLAGS after the saved general registers. */
    *(--rsp) = 0x202; /* reserved bit + interrupts enabled */

    /* 15 dummy GP register (r15 → rax) */
    for (int i = 0; i < 15; i++) {
        *(--rsp) = 0;
    }

    t->stack_top = rsp;
    debug_write("task: stack frame olusturuldu\n");

    /* Round-robin listesine ekle */
    struct task *last = task_list;
    while (last->next != task_list) {
        last = last->next;
    }
    t->next = task_list;
    last->next = t;

    debug_write("task: created task\n");
    return t;
}

/* FIX #2: Dead task'ları temizle */
static void cleanup_dead_tasks(void)
{
    struct task *prev = task_list;
    struct task *cur;

    if (!prev)
        return;

    cur = prev->next;
    while (cur != task_list) {
        if (cur->state == TASK_DEAD && cur != &main_task && cur != current_task) {
            prev->next = cur->next;
            if (cur->stack_base)
                kfree(cur->stack_base);
            kfree(cur);
            cur = prev->next;
        } else {
            prev = cur;
            cur = cur->next;
        }
    }
}

void task_schedule(void)
{
    if (!current_task || !current_task->next) {
        return;
    }

    /* Interrupt handlers do not mutate this list, so keep the caller's IF
     * state intact and let switch_to_task save/restore it with the context. */
    cleanup_dead_tasks();

    struct task *prev = current_task;
    struct task *next = prev->next;

    /* Skip tasks that cannot run. */
    while (next != prev && next->state != TASK_READY &&
           next->state != TASK_RUNNING) {
        next = next->next;
    }

    if (next == prev ||
        (next->state != TASK_READY && next->state != TASK_RUNNING)) {
        return;
    }

    if (prev->state == TASK_RUNNING) {
        prev->state = TASK_READY;
    }
    next->state = TASK_RUNNING;
    current_task = next;

    switch_to_task(&prev->stack_top, next->stack_top);

    /* The assembly switch restored this task's saved registers and flags. */
}

void task_yield(void)
{
    task_schedule();
}

int task_fork(void)
{
    debug_write("task: fork not yet implemented\n");
    return -1;
}

int task_get_current_id(void)
{
    if (current_task) {
        return current_task->id;
    }
    return -1;
}

void task_sleep(uint64_t milliseconds)
{
    uint32_t frequency = pit_get_frequency();
    if (milliseconds == 0 || frequency == 0) {
        task_yield();
        return;
    }

    uint64_t ticks;
    if (milliseconds > (UINT64_MAX - 999) / frequency) {
        ticks = UINT64_MAX;
    } else {
        ticks = (milliseconds * frequency + 999) / 1000;
    }
    if (ticks == 0) ticks = 1;

    uint64_t start = pit_get_ticks();
    while (pit_get_ticks() - start < ticks) {
        task_yield();
        /* Let the PIT advance the clock instead of spinning at full speed. */
        __asm__ volatile("sti; hlt" ::: "memory");
    }
}
