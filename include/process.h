#ifndef WISTAR_PROCESS_H
#define WISTAR_PROCESS_H

#include <stdint.h>

#define WISTAR_MAX_PROCESSES 32

enum wistar_process_state {
    WISTAR_PROCESS_FREE = 0,
    WISTAR_PROCESS_READY,
    WISTAR_PROCESS_RUNNING,
    WISTAR_PROCESS_BLOCKED,
    WISTAR_PROCESS_ZOMBIE
};

struct wistar_process {
    uint32_t pid;
    uint32_t ppid;
    uint8_t state;
    uint8_t reserved[3];
    uint64_t entry;
    uint64_t user_stack;
    uint64_t address_space;
    uint64_t image_size;
    char name[64];
};

void process_table_init(void);
int32_t process_reserve(const char *name, uint64_t entry, uint64_t image_size);
void process_set_memory(uint32_t pid, uint64_t stack, uint64_t address_space);
void process_set_current(uint32_t pid);
uint32_t process_get_current(void);
struct wistar_process *process_get(uint32_t pid);
void process_mark_zombie(uint32_t pid);

#endif
