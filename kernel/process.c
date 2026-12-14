#include "../include/process.h"
#include "../include/string.h"
#include "../include/debug.h"

static struct wistar_process process_table[WISTAR_MAX_PROCESSES];
static uint32_t next_pid = 1;
static uint32_t current_pid;

void process_table_init(void)
{
    memset(process_table, 0, sizeof(process_table));
    next_pid = 1;
    current_pid = 0;
    debug_write("process: table initialized\n");
}

int32_t process_reserve(const char *name, uint64_t entry, uint64_t image_size)
{
    if (!name || image_size == 0) return -1;
    for (uint32_t i = 0; i < WISTAR_MAX_PROCESSES; ++i) {
        if (process_table[i].state != WISTAR_PROCESS_FREE &&
            process_table[i].state != WISTAR_PROCESS_ZOMBIE) continue;
        struct wistar_process *process = &process_table[i];
        memset(process, 0, sizeof(*process));
        process->pid = next_pid++;
        process->state = WISTAR_PROCESS_READY;
        process->entry = entry;
        process->image_size = image_size;
        strncpy(process->name, name, sizeof(process->name) - 1);
        debug_write("process: reserved pid=");
        debug_write_hex32(process->pid);
        debug_write(" name=");
        debug_write(process->name);
        debug_write("\n");
        return (int32_t)process->pid;
    }
    return -1;
}

void process_set_memory(uint32_t pid, uint64_t stack, uint64_t address_space)
{
    struct wistar_process *process = process_get(pid);
    if (!process) return;
    process->user_stack = stack;
    process->address_space = address_space;
}

void process_set_current(uint32_t pid)
{
    current_pid = pid;
    struct wistar_process *process = process_get(pid);
    if (process) process->state = WISTAR_PROCESS_RUNNING;
}

uint32_t process_get_current(void)
{
    return current_pid;
}

struct wistar_process *process_get(uint32_t pid)
{
    for (uint32_t i = 0; i < WISTAR_MAX_PROCESSES; ++i)
        if (process_table[i].state != WISTAR_PROCESS_FREE && process_table[i].pid == pid)
            return &process_table[i];
    return 0;
}

void process_mark_zombie(uint32_t pid)
{
    struct wistar_process *process = process_get(pid);
    if (process) process->state = WISTAR_PROCESS_ZOMBIE;
}
