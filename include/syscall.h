#ifndef SYSCALL_H
#define SYSCALL_H

#include <stdint.h>
#include <stddef.h>
#include "wgf_rect.h"

/*
 * WistarOS System Call API
 * User-space to kernel-space interface
 */

/* System call numbers */
enum syscall_number {
    SYSCALL_EXIT = 0,
    SYSCALL_READ = 1,
    SYSCALL_WRITE = 2,
    SYSCALL_OPEN = 3,
    SYSCALL_CLOSE = 4,
    SYSCALL_STAT = 5,
    SYSCALL_FSTAT = 6,
    SYSCALL_LSEEK = 7,
    SYSCALL_MMAP = 8,
    SYSCALL_MUNMAP = 9,
    SYSCALL_BRK = 10,
    SYSCALL_IOCTL = 11,
    SYSCALL_GETPID = 20,
    SYSCALL_FORK = 21,
    SYSCALL_EXEC = 22,
    SYSCALL_WAIT = 23,
    SYSCALL_KILL = 24,
    SYSCALL_YIELD = 25,
    SYSCALL_SLEEP = 26,
    SYSCALL_GETTIME = 30,
    SYSCALL_SOCKET = 40,
    SYSCALL_BIND = 41,
    SYSCALL_LISTEN = 42,
    SYSCALL_ACCEPT = 43,
    SYSCALL_CONNECT = 44,
    SYSCALL_SEND = 45,
    SYSCALL_RECV = 46,
    SYSCALL_SHUTDOWN = 47,
    /* syscall.h içindeki enum syscall_number en alt tarafına ekle: */
    SYSCALL_GUI_FLUSH = 50,
    SYSCALL_POLL_EVENT = 51,
    SYSCALL_GUI_INFO = 52,
    SYSCALL_GUI_TEXT = 53,
    SYSCALL_READDIR = 54,
    SYSCALL_UNLINK = 55,
    SYSCALL_POWER_OFF = 56,
    SYSCALL_MAX
};

/* File descriptor modes */
#define O_RDONLY 0x01
#define O_WRONLY 0x02
#define O_RDWR   0x03
#define O_CREAT  0x04
#define O_TRUNC  0x08
#define O_APPEND 0x10

/* Seek origins */
#define SEEK_SET 0
#define SEEK_CUR 1
#define SEEK_END 2

/* Memory protection flags */
#define PROT_READ  0x1
#define PROT_WRITE 0x2
#define PROT_EXEC  0x4

/* Memory mapping flags */
#define MAP_SHARED 0x1
#define MAP_PRIVATE 0x2
#define MAP_ANONYMOUS 0x4

/* Socket types */
#define SOCK_STREAM 1
#define SOCK_DGRAM  2
#define SOCK_RAW    3

/* Socket families */
#define AF_INET  2
#define AF_INET6 10

/* System call return values */
#define SYSCALL_SUCCESS 0
#define SYSCALL_ERROR -1
#define SYSCALL_RETURN_TO_KERNEL ((int64_t)0x57535452)

/* File structure */
struct file {
    int fd;
    uint32_t flags;
    uint64_t offset;
    void *private_data;
};

/* Process structure */
struct process {
    uint32_t pid;
    uint32_t ppid;
    uint32_t state;
    uint64_t heap_start;
    uint64_t heap_end;
};

/* System call handler function pointer */
typedef int64_t (*syscall_handler_t)(uint64_t arg1, uint64_t arg2, uint64_t arg3, uint64_t arg4, uint64_t arg5);

/* System call API functions */
void syscall_init(void);
int64_t syscall_dispatch(uint64_t syscall_num, uint64_t arg1, uint64_t arg2, uint64_t arg3, uint64_t arg4, uint64_t arg5);

/* File operations */
int64_t sys_read(int fd, void *buffer, uint64_t count);
int64_t sys_write(int fd, const void *buffer, uint64_t count);
int64_t sys_open(const char *filename, uint32_t flags);
int64_t sys_close(int fd);
int64_t sys_lseek(int fd, int64_t offset, int whence);
int64_t sys_readdir(const char *path, void *entries, uint64_t capacity);
int64_t sys_unlink(const char *path);

/* Memory operations */
int64_t sys_mmap(void *addr, uint64_t length, uint32_t prot, uint32_t flags, int fd, uint64_t offset);
int64_t sys_munmap(void *addr, uint64_t length);
int64_t sys_brk(void *addr);

/* Process operations */
int64_t sys_exit(int exit_code);
int64_t sys_getpid(void);
int64_t sys_fork(void);
int64_t sys_exec(const char *path, char *const argv[]);
int64_t sys_gui_info(uint64_t *out_width, uint64_t *out_height, uint64_t *out_pitch);
int64_t sys_gui_flush(const void *user_backbuffer, uint64_t size,
                      const wgf_rect_t *user_damage);
int64_t sys_gui_text(uint64_t x, uint64_t y, const char *text, uint32_t color);
void syscall_queue_mouse_event(int16_t x, int16_t y, uint8_t buttons);
int64_t sys_wait(int *status);
int64_t sys_kill(uint32_t pid, int signal);
int64_t sys_yield(void);
int64_t sys_sleep(uint64_t milliseconds);

/* Time operations */
int64_t sys_gettime(void);

/* Network operations */
int64_t sys_socket(int domain, int type, int protocol);
int64_t sys_bind(int sockfd, const void *addr, uint32_t addrlen);
int64_t sys_listen(int sockfd, int backlog);
int64_t sys_accept(int sockfd, void *addr, uint32_t *addrlen);
int64_t sys_connect(int sockfd, const void *addr, uint32_t addrlen);
int64_t sys_send(int sockfd, const void *buffer, uint64_t length, int flags);
int64_t sys_recv(int sockfd, void *buffer, uint64_t length, int flags);
int64_t sys_shutdown(int sockfd, int how);
int64_t sys_power_off(void);

/* Device I/O */
int64_t sys_ioctl(int fd, uint64_t request, void *arg);

#endif
