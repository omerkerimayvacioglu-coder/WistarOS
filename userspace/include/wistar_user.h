#ifndef WISTAR_USER_H
#define WISTAR_USER_H
#include <stdint.h>
enum {
    WISTAR_SYS_EXIT = 0,
    WISTAR_SYS_READ = 1,
    WISTAR_SYS_WRITE = 2,
    WISTAR_SYS_OPEN = 3,
    WISTAR_SYS_CLOSE = 4,
    WISTAR_SYS_GUI_FLUSH = 50,
    WISTAR_SYS_POLL_EVENT = 51,
    WISTAR_SYS_GUI_INFO = 52,
    WISTAR_SYS_GUI_TEXT = 53,
    WISTAR_SYS_READDIR = 54,
    WISTAR_SYS_UNLINK = 55,
    WISTAR_SYS_POWER_OFF = 56,
    WISTAR_SYS_YIELD = 25,
    WISTAR_SYS_SLEEP = 26
};

enum {
    WISTAR_O_RDONLY = 0x01,
    WISTAR_O_WRONLY = 0x02,
    WISTAR_O_RDWR = 0x03,
    WISTAR_O_CREAT = 0x04,
    WISTAR_O_TRUNC = 0x08,
    WISTAR_O_APPEND = 0x10,
    WISTAR_ENTRY_FILE = 1,
    WISTAR_ENTRY_DIRECTORY = 2,
    WISTAR_MAX_ENTRIES = 16,
    WISTAR_MAX_FILE_BYTES = 16384
};

struct wistar_dirent {
    uint64_t inode_id;
    uint8_t type;
    uint8_t used;
    uint8_t reserved[54];
    char name[64];
};
static inline int64_t wistar_syscall(uint64_t n, uint64_t a, uint64_t b,
                                     uint64_t c, uint64_t d, uint64_t e)
{
    register uint64_t r10 __asm__("r10") = d;
    register uint64_t r8 __asm__("r8") = e;
    int64_t result;
    __asm__ volatile("syscall" : "=a"(result)
                     : "a"(n), "D"(a), "S"(b), "d"(c), "r"(r10), "r"(r8)
                     : "rcx", "r11", "memory");
    return result;
}
static inline void wistar_exit(int code){(void)wistar_syscall(WISTAR_SYS_EXIT,(uint64_t)code,0,0,0,0);for(;;)__asm__ volatile("hlt");}
static inline int64_t wistar_open(const char *path, uint32_t flags){return wistar_syscall(WISTAR_SYS_OPEN,(uint64_t)path,flags,0,0,0);}
static inline int64_t wistar_read(int fd, void *buffer, uint64_t count){return wistar_syscall(WISTAR_SYS_READ,(uint64_t)fd,(uint64_t)buffer,count,0,0);}
static inline int64_t wistar_write(int fd, const void *buffer, uint64_t count){return wistar_syscall(WISTAR_SYS_WRITE,(uint64_t)fd,(uint64_t)buffer,count,0,0);}
static inline int64_t wistar_close(int fd){return wistar_syscall(WISTAR_SYS_CLOSE,(uint64_t)fd,0,0,0,0);}
static inline int64_t wistar_readdir(const char *path, struct wistar_dirent *entries, uint64_t capacity){return wistar_syscall(WISTAR_SYS_READDIR,(uint64_t)path,(uint64_t)entries,capacity,0,0);}
static inline int64_t wistar_unlink(const char *path){return wistar_syscall(WISTAR_SYS_UNLINK,(uint64_t)path,0,0,0,0);}
static inline int64_t wistar_gui_info(uint64_t *width,uint64_t *height,uint64_t *pitch){return wistar_syscall(WISTAR_SYS_GUI_INFO,(uint64_t)width,(uint64_t)height,(uint64_t)pitch,0,0);}
static inline int64_t wistar_gui_flush(const void *buffer,uint64_t size,const void *damage){return wistar_syscall(WISTAR_SYS_GUI_FLUSH,(uint64_t)buffer,size,(uint64_t)damage,0,0);}
static inline int64_t wistar_draw_text(uint64_t x,uint64_t y,const char *text,uint32_t color){return wistar_syscall(WISTAR_SYS_GUI_TEXT,x,y,(uint64_t)text,color,0);}
static inline int64_t wistar_poll_event(void *event){return wistar_syscall(WISTAR_SYS_POLL_EVENT,(uint64_t)event,0,0,0,0);}
static inline int64_t wistar_power_off(void){return wistar_syscall(WISTAR_SYS_POWER_OFF,0,0,0,0,0);}
static inline int64_t wistar_sleep(uint64_t milliseconds){return wistar_syscall(WISTAR_SYS_SLEEP,milliseconds,0,0,0,0);}
#endif
