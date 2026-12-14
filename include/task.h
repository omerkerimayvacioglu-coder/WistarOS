#ifndef TASK_H
#define TASK_H

#include <stdint.h>
#include <stddef.h>

#define TASK_STACK_SIZE (16 * 1024) /* 16 KB Stack per task */

typedef enum {
    TASK_READY,
    TASK_RUNNING,
    TASK_BLOCKED,
    TASK_DEAD
} task_state_t;

struct task {
    uint64_t id;
    char name[32];
    task_state_t state;
    uint64_t *stack_top;        /* Current RSP pointer */
    void *stack_base;           /* Base allocated stack memory */
    struct task *next;    
    size_t stack_size;         
};

void task_init(void);
struct task *task_create(const char *name, void (*entry_point)(void));
void task_schedule(void);
void task_yield(void);
void task_exit(void);
int task_fork(void);
int task_get_current_id(void);
void task_sleep(uint64_t milliseconds);

extern void switch_to_task(uint64_t **old_rsp, uint64_t *new_rsp);

#endif
