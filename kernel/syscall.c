#include "syscall.h"
#include "../include/debug.h"
#include "../include/driver.h"
#include "../driver/keyboard.h"
#include "../driver/mouse.h"
#include "../driver/storage.h"
#include "../driver/e1000.h"
#include "../memory/vmm.h"
#include "../driver/display.h"
#include "../driver/gpu/virtio_gpu.h"
#include "../include/cursor.h"
#include "../include/heap.h"
#include "../include/task.h"
#include "../include/pit.h"
#include "../include/string.h"
#include "../include/font.h"
#include "../include/acpi.h"
#include "../FileSystem/FileSystem.h"
#include "../include/elf.h"
#include "../include/process.h"
#include "../include/limine.h"
#include "../memory/vmm.h"

/* Hardware MSR & Assembly Entry Declarations */
extern void syscall_entry(void);
extern void enter_user_mode(uint64_t entry, uint64_t user_stack);
uint64_t user_mode_return_rsp;



/* User Event Struct for Syscall */
struct user_event {
    uint8_t type;     /* 1: Mouse, 2: Key */
    int16_t mouse_x;
    int16_t mouse_y;
    uint8_t mouse_buttons;
    char key_char;
};

static struct user_event pending_user_events[64];
static uint8_t pending_event_read;
static uint8_t pending_event_write;
static int16_t user_mouse_x;
static int16_t user_mouse_y;
static uint8_t user_mouse_buttons;
static uint8_t user_mouse_sampled;
static int16_t gui_cursor_x;
static int16_t gui_cursor_y;
static uint8_t gui_cursor_valid;

static void gui_cursor_reset(void)
{
    gui_cursor_valid = 0;
}

static void queue_user_event(const struct user_event *event)
{
    uint8_t next = (uint8_t)((pending_event_write + 1) % 64);
    if (next == pending_event_read)
        pending_event_read = (uint8_t)((pending_event_read + 1) % 64);
    pending_user_events[pending_event_write] = *event;
    pending_event_write = next;
}

/* Forward Declarations for GUI & Event Handlers */
int64_t sys_gui_info(uint64_t *out_width, uint64_t *out_height, uint64_t *out_pitch);
int64_t sys_gui_flush(const void *user_backbuffer, uint64_t size,
                      const wgf_rect_t *user_damage);
int64_t sys_poll_event(struct user_event *ev);
extern struct limine_framebuffer_request framebuffer_request;

/* System call handler table */
static syscall_handler_t syscall_handlers[SYSCALL_MAX];

#define WISTAR_MAX_FDS 32
#define WISTAR_FILE_BUFFER_SIZE WFS_MAX_FILE_SIZE
/* SYSCALL masks interrupts; keep large file scratch space off the 8 KiB entry stack. */
static uint8_t syscall_file_buffer[WISTAR_FILE_BUFFER_SIZE];
/* sys_exec runs synchronously and nested exec is rejected, so one shared image
 * buffer avoids placing a 48 KiB ELF image on the small syscall stack. */
static uint8_t syscall_exec_image[WFS_MAX_FILE_SIZE];

struct wistar_fd {
    uint8_t used;
    uint32_t flags;
    uint64_t offset;
    struct wfs_inode *inode;
};
static struct wistar_fd fd_table[WISTAR_MAX_FDS];

struct exec_region {
    uintptr_t address;
    uint64_t size;
};

static void release_exec_regions(struct VirtualMemoryManager *vmm,
                                const struct exec_region *regions,
                                uint32_t count)
{
    while (count > 0) {
        --count;
        vmm_release_user_region(vmm, regions[count].address, regions[count].size);
    }
}

/* Remove a userspace alias without freeing the kernel-owned GUI surface. */
static void unmap_user_framebuffer(struct VirtualMemoryManager *vmm,
                                   uintptr_t address, uint64_t page_count)
{
    for (uint64_t i = 0; i < page_count; ++i)
        vmm_unmap(vmm, address + i * 0x1000ULL);
}

static uint8_t map_user_framebuffer(struct VirtualMemoryManager *vmm,
                                    uintptr_t address, uintptr_t kernel_surface,
                                    uint64_t page_count,
                                    uint64_t *mapped_pages)
{
    *mapped_pages = 0;
    for (uint64_t i = 0; i < page_count; ++i) {
        uintptr_t user_page = address + i * 0x1000ULL;
        uintptr_t source_page = kernel_surface + i * 0x1000ULL;
        uint64_t physical = vmm_translate(vmm, source_page);
        if (!physical || vmm_translate(vmm, user_page) != 0) goto fail;
        vmm_map(vmm, user_page, (uintptr_t)physical & ~0xFFFULL,
                PAGE_USER | PAGE_WRITE | PAGE_NX);
        ++*mapped_pages;
        if (!vmm_user_range_writable(vmm, user_page, 0x1000ULL)) goto fail;
    }
    return 1;

fail:
    unmap_user_framebuffer(vmm, address, *mapped_pages);
    *mapped_pages = 0;
    return 0;
}

static uint8_t syscall_user_range_valid(const void *pointer, uint64_t size)
{
    if (size == 0) return 1;
    if (process_get_current() == 0) return pointer != 0;
    return vmm_user_range_valid(vmm_get_active(), (uintptr_t)pointer, size);
}

static uint8_t syscall_user_range_writable(const void *pointer, uint64_t size)
{
    if (size == 0) return 1;
    if (process_get_current() == 0) return pointer != 0;
    return vmm_user_range_writable(vmm_get_active(), (uintptr_t)pointer, size);
}

static uint8_t syscall_user_string_valid(const char *string, uint64_t limit)
{
    if (!string) return 0;
    for (uint64_t i = 0; i < limit; ++i) {
        if (!syscall_user_range_valid(string + i, 1)) return 0;
        if (string[i] == '\0') return 1;
    }
    return 0;
}

static struct wfs_inode *resolve_directory_path(const char *path)
{
    struct wfs_inode *directory = wfs_get_root_directory();
    if (!directory || !path) return 0;

    const char *cursor = path;
    while (*cursor == '/') cursor++;
    if (*cursor == '\0') return directory;

    while (*cursor) {
        char component[WFS_MAX_FILENAME];
        uint64_t length = 0;
        while (cursor[length] && cursor[length] != '/') {
            if (length >= WFS_MAX_FILENAME - 1) return 0;
            component[length] = cursor[length];
            length++;
        }
        if (length == 0) return 0;
        component[length] = '\0';
        if (strcmp(component, ".") == 0 || strcmp(component, "..") == 0) return 0;

        directory = wfs_find_in_directory(directory, component);
        if (!directory || directory->type != WFS_TYPE_DIRECTORY) return 0;
        cursor += length;
        while (*cursor == '/') cursor++;
    }
    return directory;
}

static uint8_t split_file_path(const char *path, char parent[256],
                               char name[WFS_MAX_FILENAME])
{
    if (!path) return 0;
    uint64_t length = 0;
    while (length < 256 && path[length]) length++;
    if (length == 0 || length == 256) return 0;

    char copy[256];
    memcpy(copy, path, length + 1);
    char *last_slash = 0;
    for (uint64_t i = 0; i < length; ++i)
        if (copy[i] == '/') last_slash = &copy[i];

    const char *leaf = copy;
    if (last_slash) {
        leaf = last_slash + 1;
        if (last_slash == copy) {
            parent[0] = '/';
            parent[1] = '\0';
        } else {
            *last_slash = '\0';
            strcpy(parent, copy);
        }
    } else {
        parent[0] = '/';
        parent[1] = '\0';
    }

    if (*leaf == '\0' || strcmp(leaf, ".") == 0 || strcmp(leaf, "..") == 0)
        return 0;
    uint64_t name_length = 0;
    while (leaf[name_length]) {
        if (name_length >= WFS_MAX_FILENAME - 1) return 0;
        name[name_length] = leaf[name_length];
        name_length++;
    }
    name[name_length] = '\0';
    return 1;
}

/* Initialize system call subsystem */
void syscall_init(void)
{
    debug_write("syscall: initializing system call interface\n");

    /* Clear handler table */
    for (int i = 0; i < SYSCALL_MAX; i++) {
        syscall_handlers[i] = 0;
    }
    memset(fd_table, 0, sizeof(fd_table));

    /* Register handlers with (void*) cast to suppress GCC function-type warnings */
    syscall_handlers[SYSCALL_EXIT]     = (syscall_handler_t)(void*)sys_exit;
    syscall_handlers[SYSCALL_READ]     = (syscall_handler_t)(void*)sys_read;
    syscall_handlers[SYSCALL_WRITE]    = (syscall_handler_t)(void*)sys_write;
    syscall_handlers[SYSCALL_OPEN]     = (syscall_handler_t)(void*)sys_open;
    syscall_handlers[SYSCALL_CLOSE]    = (syscall_handler_t)(void*)sys_close;
    syscall_handlers[SYSCALL_LSEEK]    = (syscall_handler_t)(void*)sys_lseek;
    syscall_handlers[SYSCALL_MMAP]     = (syscall_handler_t)(void*)sys_mmap;
    syscall_handlers[SYSCALL_MUNMAP]   = (syscall_handler_t)(void*)sys_munmap;
    syscall_handlers[SYSCALL_BRK]      = (syscall_handler_t)(void*)sys_brk;
    syscall_handlers[SYSCALL_IOCTL]    = (syscall_handler_t)(void*)sys_ioctl;
    syscall_handlers[SYSCALL_GETPID]   = (syscall_handler_t)(void*)sys_getpid;
    syscall_handlers[SYSCALL_FORK]     = (syscall_handler_t)(void*)sys_fork;
    syscall_handlers[SYSCALL_EXEC]     = (syscall_handler_t)(void*)sys_exec;
    syscall_handlers[SYSCALL_WAIT]     = (syscall_handler_t)(void*)sys_wait;
    syscall_handlers[SYSCALL_KILL]     = (syscall_handler_t)(void*)sys_kill;
    syscall_handlers[SYSCALL_YIELD]    = (syscall_handler_t)(void*)sys_yield;
    syscall_handlers[SYSCALL_SLEEP]    = (syscall_handler_t)(void*)sys_sleep;
    syscall_handlers[SYSCALL_GETTIME]  = (syscall_handler_t)(void*)sys_gettime;
    syscall_handlers[SYSCALL_SOCKET]   = (syscall_handler_t)(void*)sys_socket;
    syscall_handlers[SYSCALL_BIND]     = (syscall_handler_t)(void*)sys_bind;
    syscall_handlers[SYSCALL_LISTEN]   = (syscall_handler_t)(void*)sys_listen;
    syscall_handlers[SYSCALL_ACCEPT]   = (syscall_handler_t)(void*)sys_accept;
    syscall_handlers[SYSCALL_CONNECT]  = (syscall_handler_t)(void*)sys_connect;
    syscall_handlers[SYSCALL_SEND]     = (syscall_handler_t)(void*)sys_send;
    syscall_handlers[SYSCALL_RECV]     = (syscall_handler_t)(void*)sys_recv;
    syscall_handlers[SYSCALL_SHUTDOWN] = (syscall_handler_t)(void*)sys_shutdown;
    syscall_handlers[SYSCALL_GUI_FLUSH]  = (syscall_handler_t)(void*)sys_gui_flush;
    syscall_handlers[SYSCALL_POLL_EVENT] = (syscall_handler_t)(void*)sys_poll_event;
    syscall_handlers[SYSCALL_GUI_INFO]   = (syscall_handler_t)(void*)sys_gui_info;
    syscall_handlers[SYSCALL_GUI_TEXT]   = (syscall_handler_t)(void*)sys_gui_text;
    syscall_handlers[SYSCALL_READDIR]    = (syscall_handler_t)(void*)sys_readdir;
    syscall_handlers[SYSCALL_UNLINK]     = (syscall_handler_t)(void*)sys_unlink;
    syscall_handlers[SYSCALL_POWER_OFF]  = (syscall_handler_t)(void*)sys_power_off;

    /* Hardware MSR Settings (x86_64 SYSCALL Activation) */

uint64_t efer = rdmsr(0xC0000080);
efer |= 1ULL;              /* SCE = 1, NXE gibi diğer bitleri koru */
wrmsr(0xC0000080, efer);

wrmsr(0xC0000081,
      ((uint64_t)0x10 << 48) |
      ((uint64_t)0x08 << 32));

wrmsr(0xC0000082, (uint64_t)syscall_entry);

wrmsr(0xC0000084, 0x200);
    debug_write("syscall: system call interface & MSRs ready\n");
}

/* Dispatch system call */
int64_t syscall_dispatch(uint64_t syscall_num, uint64_t arg1, uint64_t arg2, uint64_t arg3, uint64_t arg4, uint64_t arg5)
{
    if (syscall_num >= SYSCALL_MAX) {
        debug_write("syscall: invalid syscall number=");
        debug_write_hex64(syscall_num);
        debug_write("\n");
        return SYSCALL_ERROR;
    }

    syscall_handler_t handler = syscall_handlers[syscall_num];
    if (!handler) {
        debug_write("syscall: unimplemented syscall=");
        debug_write_hex64(syscall_num);
        debug_write("\n");
        return SYSCALL_ERROR;
    }

    return handler(arg1, arg2, arg3, arg4, arg5);
}

/* File operations */
int64_t sys_read(int fd, void *buffer, uint64_t count)
{
    debug_write("syscall: read fd=");
    debug_write_hex32(fd);
    debug_write("\n");

    if (fd == 0) {
        if (!buffer || !syscall_user_range_writable(buffer, 1)) return SYSCALL_ERROR;
        char ch;
        if (keyboard_read_char(&ch)) {
            *(char *)buffer = ch;
            return 1;
        }
        return 0;
    }

    if (fd >= 3 && fd < WISTAR_MAX_FDS && fd_table[fd].used &&
        syscall_user_range_writable(buffer, count)) {
        if ((fd_table[fd].flags & O_RDWR) == O_WRONLY) return SYSCALL_ERROR;
        struct wfs_inode *inode = fd_table[fd].inode;
        if (inode->size > sizeof(syscall_file_buffer)) return SYSCALL_ERROR;
        if (!wfs_read(inode, syscall_file_buffer, sizeof(syscall_file_buffer)) ||
            fd_table[fd].offset >= inode->size) return 0;
        uint64_t available = inode->size - fd_table[fd].offset;
        if (count > available) count = available;
        memcpy(buffer, syscall_file_buffer + fd_table[fd].offset, count);
        fd_table[fd].offset += count;
        return (int64_t)count;
    }

    return SYSCALL_ERROR;
}

int64_t sys_write(int fd, const void *buffer, uint64_t count)
{
    debug_write("syscall: write fd=");
    debug_write_hex32(fd);
    debug_write("\n");

    if (!syscall_user_range_valid(buffer, count)) return SYSCALL_ERROR;
    if (fd == 1 || fd == 2) {
        for (uint64_t i = 0; i < count; i++) {
            char character[2] = { ((const char *)buffer)[i], '\0' };
            debug_write(character);
        }
        return count;
    }

    if (fd >= 3 && fd < WISTAR_MAX_FDS && fd_table[fd].used && buffer) {
        if ((fd_table[fd].flags & O_RDWR) == O_RDONLY) return SYSCALL_ERROR;
        struct wfs_inode *inode = fd_table[fd].inode;
        uint64_t old_size = inode->size;
        if (old_size > sizeof(syscall_file_buffer) ||
            fd_table[fd].offset > sizeof(syscall_file_buffer) ||
            count > sizeof(syscall_file_buffer) - fd_table[fd].offset)
            return SYSCALL_ERROR;
        memset(syscall_file_buffer, 0, sizeof(syscall_file_buffer));
        if (old_size && !wfs_read(inode, syscall_file_buffer, sizeof(syscall_file_buffer)))
            return SYSCALL_ERROR;
        memcpy(syscall_file_buffer + fd_table[fd].offset, buffer, count);
        uint64_t new_size = old_size;
        if (fd_table[fd].offset + count > new_size) new_size = fd_table[fd].offset + count;
        if (!wfs_write(inode, syscall_file_buffer, new_size)) return SYSCALL_ERROR;
        fd_table[fd].offset += count;
        return (int64_t)count;
    }

    return SYSCALL_ERROR;
}

int64_t sys_open(const char *filename, uint32_t flags)
{
    if (!syscall_user_string_valid(filename, 256) ||
        (flags & O_RDWR) == 0 || (flags & ~(O_RDWR | O_CREAT | O_TRUNC | O_APPEND)))
        return SYSCALL_ERROR;
    char parent_path[256];
    char name[WFS_MAX_FILENAME];
    if (!split_file_path(filename, parent_path, name)) return SYSCALL_ERROR;
    struct wfs_inode *parent = resolve_directory_path(parent_path);
    if (!parent) return SYSCALL_ERROR;
    debug_write("syscall: open filename=");
    debug_write(filename);
    debug_write("\n");
    struct wfs_inode *inode = wfs_find_in_directory(parent, name);
    if (!inode && (flags & O_CREAT)) inode = wfs_create_in_directory(parent, name);
    if (!inode || inode->type != WFS_TYPE_FILE) return SYSCALL_ERROR;
    if (flags & O_TRUNC) {
        if (!wfs_write(inode, 0, 0)) return SYSCALL_ERROR;
    }
    for (int fd = 3; fd < WISTAR_MAX_FDS; ++fd) {
        if (!fd_table[fd].used) {
            fd_table[fd].used = 1;
            fd_table[fd].flags = flags;
            fd_table[fd].offset = (flags & O_APPEND) ? inode->size : 0;
            fd_table[fd].inode = inode;
            return fd;
        }
    }
    return SYSCALL_ERROR;
}

int64_t sys_close(int fd)
{
    debug_write("syscall: close fd=");
    debug_write_hex32(fd);
    debug_write("\n");
    if (fd < 3 || fd >= WISTAR_MAX_FDS || !fd_table[fd].used) return SYSCALL_ERROR;
    memset(&fd_table[fd], 0, sizeof(fd_table[fd]));
    return SYSCALL_SUCCESS;
}

int64_t sys_readdir(const char *path, void *entries, uint64_t capacity)
{
    if (!syscall_user_string_valid(path, 256) || capacity > 16 ||
        (capacity && (!entries || capacity > UINT64_MAX / sizeof(struct wfs_dirent) ||
          !syscall_user_range_writable(entries,
              capacity * sizeof(struct wfs_dirent)))))
        return SYSCALL_ERROR;

    struct wfs_inode *directory = resolve_directory_path(path);
    if (!directory) return SYSCALL_ERROR;
    if (capacity == 0) return 0;

    struct wfs_dirent kernel_entries[16];
    uint32_t count = wfs_list_directory(directory, kernel_entries, (uint32_t)capacity);
    memcpy(entries, kernel_entries, (uint64_t)count * sizeof(struct wfs_dirent));
    return count;
}

int64_t sys_unlink(const char *path)
{
    if (!syscall_user_string_valid(path, 256)) return SYSCALL_ERROR;
    char parent_path[256];
    char name[WFS_MAX_FILENAME];
    if (!split_file_path(path, parent_path, name)) return SYSCALL_ERROR;
    struct wfs_inode *parent = resolve_directory_path(parent_path);
    struct wfs_inode *inode = wfs_find_in_directory(parent, name);
    if (!inode || !wfs_delete_in_directory(parent, inode)) return SYSCALL_ERROR;
    return SYSCALL_SUCCESS;
}

int64_t sys_lseek(int fd, int64_t offset, int whence)
{
    if (fd < 3 || fd >= WISTAR_MAX_FDS || !fd_table[fd].used) return SYSCALL_ERROR;
    int64_t base = 0;
    if (whence == SEEK_CUR) base = (int64_t)fd_table[fd].offset;
    else if (whence == SEEK_END) base = (int64_t)fd_table[fd].inode->size;
    else if (whence != SEEK_SET) return SYSCALL_ERROR;
    if (base < 0 || offset < -base || offset > INT64_MAX - base)
        return SYSCALL_ERROR;
    int64_t next = base + offset;
    fd_table[fd].offset = (uint64_t)next;
    return next;
}

/* Memory operations */
int64_t sys_mmap(void *addr, uint64_t length, uint32_t prot, uint32_t flags, int fd, uint64_t offset)
{
    (void)addr; (void)prot; (void)flags; (void)fd; (void)offset;
    (void)length;
    /* User mappings need a process-owned address space; kernel heap pointers
     * must never be returned as if they were valid user virtual addresses. */
    return SYSCALL_ERROR;
}

int64_t sys_munmap(void *addr, uint64_t length)
{
    (void)addr; (void)length;
    return SYSCALL_ERROR;
}

int64_t sys_brk(void *addr)
{
    if (addr == 0) {
        return SYSCALL_ERROR;
    }
    return SYSCALL_ERROR;
}

/* Process operations */
int64_t sys_exit(int exit_code)
{
    uint32_t pid = process_get_current();
    if (pid == 0) return SYSCALL_ERROR;
    for (int fd = 3; fd < WISTAR_MAX_FDS; ++fd)
        memset(&fd_table[fd], 0, sizeof(fd_table[fd]));
    process_mark_zombie(pid);
    debug_write("process: exit code=");
    debug_write_hex64((uint64_t)exit_code);
    debug_write("\n");
    return SYSCALL_RETURN_TO_KERNEL;
}

int64_t sys_getpid(void)
{
    return process_get_current();
}

int64_t sys_fork(void)
{
    /* task_fork is not a process fork and does not create an address space. */
    return SYSCALL_ERROR;
}

int64_t sys_exec(const char *path, char *const argv[])
{
    (void)argv;
    if (!syscall_user_string_valid(path, 256)) return SYSCALL_ERROR;
    if (process_get_current() != 0) {
        debug_write("exec: nested execution is not supported yet\n");
        return SYSCALL_ERROR;
    }

    struct wfs_inode *inode = wfs_find(path);
    if (!inode) {
        struct wfs_inode *program_dir = wfs_find("Program");
        const char *name = path;
        for (const char *p = path; *p; ++p) if (*p == '/') name = p + 1;
        inode = wfs_find_in_directory(program_dir, name);
    }
    if (!inode || inode->type != WFS_TYPE_FILE || inode->size < sizeof(struct elf64_header)) {
        debug_write("exec: file not found or too small: ");
        debug_write(path);
        debug_write("\n");
        return SYSCALL_ERROR;
    }

    uint8_t *image = syscall_exec_image;
    if (inode->size > WFS_MAX_FILE_SIZE || !wfs_read(inode, image, WFS_MAX_FILE_SIZE))
        return SYSCALL_ERROR;
    struct elf64_header *header = (struct elf64_header *)image;
    if (header->ident[0] != ELF_MAGIC0 || header->ident[1] != ELF_MAGIC1 ||
        header->ident[2] != ELF_MAGIC2 || header->ident[3] != ELF_MAGIC3 ||
        header->ident[4] != ELFCLASS64 || header->ident[5] != ELFDATA2LSB ||
        header->ident[6] != 1 || header->version != 1 ||
        header->ehsize != sizeof(struct elf64_header) ||
        header->machine != EM_X86_64 ||
        header->type != ET_EXEC) {
        debug_write("exec: unsupported ELF: ");
        debug_write(path);
        debug_write("\n");
        return SYSCALL_ERROR;
    }

    if (header->phentsize != sizeof(struct elf64_program_header) ||
        header->phnum == 0 || header->phnum > 32 ||
        header->phoff > inode->size ||
        (uint64_t)header->phnum * header->phentsize > inode->size - header->phoff) {
        debug_write("exec: invalid program header table\n");
        return SYSCALL_ERROR;
    }

    uint32_t load_count = 0;
    uint8_t entry_executable = 0;
    for (uint16_t i = 0; i < header->phnum; ++i) {
        struct elf64_program_header *program =
            (struct elf64_program_header *)(image + header->phoff +
                                            (uint64_t)i * header->phentsize);
        if (program->type != PT_LOAD) continue;
        if (program->filesz > program->memsz ||
            program->offset > inode->size ||
            program->filesz > inode->size - program->offset ||
            program->memsz == 0 ||
            program->vaddr > UINT64_MAX - program->memsz ||
            ((program->flags & PF_W) && (program->flags & PF_X))) {
            debug_write("exec: invalid load segment\n");
            return SYSCALL_ERROR;
        }
        if ((program->flags & PF_X) && header->entry >= program->vaddr &&
            header->entry - program->vaddr < program->memsz)
            entry_executable = 1;
        load_count++;
    }
    if (load_count == 0 || !entry_executable) return SYSCALL_ERROR;

    struct VirtualMemoryManager *vmm = vmm_get_active();
    if (!vmm) return SYSCALL_ERROR;
    struct exec_region loaded_regions[33];
    uint32_t loaded_region_count = 0;

    struct limine_framebuffer_response *fb_response =
        framebuffer_request.response;
    if (!fb_response || fb_response->framebuffer_count == 0 ||
        !fb_response->framebuffers[0] || !fb_response->framebuffers[0]->address)
        return SYSCALL_ERROR;

    uint64_t framebuffer_pitch = fb_response->framebuffers[0]->pitch;
    uint64_t framebuffer_height = fb_response->framebuffers[0]->height;
    if (framebuffer_height && framebuffer_pitch > UINT64_MAX / framebuffer_height)
        return SYSCALL_ERROR;
    uint64_t framebuffer_size = framebuffer_pitch * framebuffer_height;
    if (framebuffer_size == 0 || framebuffer_size > 64 * 1024 * 1024ULL)
        return SYSCALL_ERROR;

    for (uint16_t i = 0; i < header->phnum; ++i) {
        struct elf64_program_header *program =
            (struct elf64_program_header *)(image + header->phoff +
                                            (uint64_t)i * header->phentsize);
        if (program->type != PT_LOAD) continue;
        uint64_t flags = (program->flags & PF_X) ? 0 : PAGE_NX;
        if (program->flags & PF_W) flags |= PAGE_WRITE;
        if (!vmm_load_user_region(vmm, program->vaddr, image + program->offset,
                                  program->filesz, program->memsz, flags)) {
            release_exec_regions(vmm, loaded_regions, loaded_region_count);
            return SYSCALL_ERROR;
        }
        loaded_regions[loaded_region_count++] = (struct exec_region) {
            .address = program->vaddr, .size = program->memsz
        };
    }

    /* Reserve a user stack below the canonical upper-half boundary. */
    const uintptr_t user_stack_top = 0x00007FFFFFFF0000ULL;
    const uint64_t user_stack_size = 16 * 0x1000ULL;
    if (!vmm_load_user_region(vmm, user_stack_top - user_stack_size, 0,
                              0, user_stack_size, PAGE_NX | PAGE_WRITE)) {
        release_exec_regions(vmm, loaded_regions, loaded_region_count);
        return SYSCALL_ERROR;
    }
    loaded_regions[loaded_region_count++] = (struct exec_region) {
        .address = user_stack_top - user_stack_size, .size = user_stack_size
    };

    if (vmm_translate(vmm, header->entry) == 0) {
        debug_write("exec: entry point is not mapped\n");
        release_exec_regions(vmm, loaded_regions, loaded_region_count);
        return SYSCALL_ERROR;
    }

    const uintptr_t user_gui_address = 0x0000000040000000ULL;
    uint64_t gui_pages = (framebuffer_size + 0xFFFULL) & ~0xFFFULL;
    if (gui_pages > UINT64_MAX - 0xFFFULL) {
        release_exec_regions(vmm, loaded_regions, loaded_region_count);
        return SYSCALL_ERROR;
    }
    uint64_t gui_allocation_size = gui_pages + 0xFFFULL;
    void *gui_surface_allocation = kmalloc((size_t)gui_allocation_size);
    if (!gui_surface_allocation) {
        release_exec_regions(vmm, loaded_regions, loaded_region_count);
        return SYSCALL_ERROR;
    }
    uintptr_t gui_surface = ((uintptr_t)gui_surface_allocation + 0xFFFULL) &
                            ~0xFFFULL;
    memset((void *)gui_surface, 0, framebuffer_size);

    uint64_t mapped_gui_pages = 0;
    if (!map_user_framebuffer(vmm, user_gui_address,
            gui_surface, gui_pages / 0x1000ULL,
            &mapped_gui_pages) ||
        !vmm_user_range_valid(vmm, user_gui_address, framebuffer_size)) {
        unmap_user_framebuffer(vmm, user_gui_address, mapped_gui_pages);
        kfree(gui_surface_allocation);
        release_exec_regions(vmm, loaded_regions, loaded_region_count);
        return SYSCALL_ERROR;
    }

    debug_write("exec: launching x86_64 ELF entry=0x");
    debug_write_hex64(header->entry);
    debug_write(" load_segments=");
    debug_write_hex32(load_count);
    debug_write("\n");
    int32_t pid = process_reserve(path, header->entry, inode->size);
    if (pid < 0) {
        unmap_user_framebuffer(vmm, user_gui_address, mapped_gui_pages);
        kfree(gui_surface_allocation);
        release_exec_regions(vmm, loaded_regions, loaded_region_count);
        return SYSCALL_ERROR;
    }

    process_set_memory((uint32_t)pid, user_stack_top, vmm->pml4_phys);
    process_set_current((uint32_t)pid);
    pending_event_read = pending_event_write;
    user_mouse_sampled = 0;
    gui_cursor_reset();
    debug_write("exec: entering user mode pid=");
    debug_write_hex32((uint32_t)pid);
    debug_write("\n");
    enter_user_mode(header->entry, user_stack_top);

    /* The user process has returned through SYSCALL_EXIT. */
    gui_cursor_reset();
    unmap_user_framebuffer(vmm, user_gui_address, mapped_gui_pages);
    kfree(gui_surface_allocation);
    release_exec_regions(vmm, loaded_regions, loaded_region_count);
    process_mark_zombie((uint32_t)pid);
    process_set_current(0);
    return SYSCALL_SUCCESS;
}

int64_t sys_wait(int *status)
{
    (void)status;
    return SYSCALL_ERROR;
}

int64_t sys_kill(uint32_t pid, int signal)
{
    (void)pid; (void)signal;
    return SYSCALL_ERROR;
}

int64_t sys_yield(void)
{
    task_yield();
    return SYSCALL_SUCCESS;
}

int64_t sys_sleep(uint64_t milliseconds)
{
    task_sleep(milliseconds);
    return SYSCALL_SUCCESS;
}

/* Time operations */
int64_t sys_gettime(void)
{
    return pit_get_ticks() * 20;
}

/* Network operations */
int64_t sys_socket(int domain, int type, int protocol)
{
    (void)domain; (void)type; (void)protocol;
    return SYSCALL_ERROR;
}

int64_t sys_bind(int sockfd, const void *addr, uint32_t addrlen)
{
    (void)sockfd; (void)addr; (void)addrlen;
    return SYSCALL_ERROR;
}

int64_t sys_listen(int sockfd, int backlog)
{
    (void)sockfd; (void)backlog;
    return SYSCALL_ERROR;
}

int64_t sys_accept(int sockfd, void *addr, uint32_t *addrlen)
{
    (void)sockfd; (void)addr; (void)addrlen;
    return SYSCALL_ERROR;
}

int64_t sys_connect(int sockfd, const void *addr, uint32_t addrlen)
{
    (void)sockfd; (void)addr; (void)addrlen;
    return SYSCALL_ERROR;
}

int64_t sys_send(int sockfd, const void *buffer, uint64_t length, int flags)
{
    (void)sockfd; (void)buffer; (void)length; (void)flags;
    return SYSCALL_ERROR;
}

int64_t sys_recv(int sockfd, void *buffer, uint64_t length, int flags)
{
    (void)sockfd; (void)buffer; (void)length; (void)flags;
    return SYSCALL_ERROR;
}

int64_t sys_shutdown(int sockfd, int how)
{
    (void)sockfd; (void)how;
    return SYSCALL_ERROR;
}

int64_t sys_power_off(void)
{
    debug_write("power: flushing filesystem and storage\n");
    if (!wfs_sync()) {
        debug_write("power: storage flush failed; power-off cancelled\n");
        return SYSCALL_ERROR;
    }
    if (!acpi_power_off()) {
        debug_write("power: ACPI S5 power-off is unavailable\n");
        return SYSCALL_ERROR;
    }
    return SYSCALL_SUCCESS;
}

/* Device I/O */
int64_t sys_ioctl(int fd, uint64_t request, void *arg)
{
    (void)fd; (void)request; (void)arg;
    return SYSCALL_ERROR;
}

/* GUI / Event Stubs */
int64_t sys_gui_info(uint64_t *out_width, uint64_t *out_height, uint64_t *out_pitch)
{
    struct limine_framebuffer_response *response = framebuffer_request.response;
    if (!out_width || !out_height || !out_pitch ||
        !syscall_user_range_writable(out_width, sizeof(*out_width)) ||
        !syscall_user_range_writable(out_height, sizeof(*out_height)) ||
        !syscall_user_range_writable(out_pitch, sizeof(*out_pitch)) || !response ||
        response->framebuffer_count == 0 || !response->framebuffers[0])
        return SYSCALL_ERROR;

    struct limine_framebuffer *framebuffer = response->framebuffers[0];
    *out_width = framebuffer->width;
    *out_height = framebuffer->height;
    *out_pitch = framebuffer->pitch;
    return SYSCALL_SUCCESS;
}

int64_t sys_gui_text(uint64_t x, uint64_t y, const char *text, uint32_t color)
{
    struct limine_framebuffer_response *response = framebuffer_request.response;
    if (!syscall_user_string_valid(text, 256) || !response ||
        response->framebuffer_count == 0 || !response->framebuffers[0] ||
        !response->framebuffers[0]->address)
        return SYSCALL_ERROR;

    struct limine_framebuffer *framebuffer = response->framebuffers[0];
    if (framebuffer->width > INT32_MAX || framebuffer->height > INT32_MAX)
        return SYSCALL_ERROR;
    int64_t screen_width = (int64_t)framebuffer->width;
    int64_t screen_height = (int64_t)framebuffer->height;
    if (x >= framebuffer->width || y >= framebuffer->height) return SYSCALL_SUCCESS;
    if (framebuffer->height && framebuffer->pitch > UINT64_MAX / framebuffer->height)
        return SYSCALL_ERROR;
    uint64_t gui_size = framebuffer->pitch * framebuffer->height;
    const uintptr_t gui_address = 0x0000000040000000ULL;
    if (!syscall_user_range_writable((void *)gui_address, gui_size))
        return SYSCALL_ERROR;
    void *display_buffer = (void *)gui_address;

    int64_t cursor_x = (int64_t)x;
    int64_t cursor_y = (int64_t)y;
    int64_t line_x = cursor_x;
    for (uint64_t index = 0; text[index]; ++index) {
        uint8_t character = (uint8_t)text[index];
        if (character == '\n') {
            cursor_x = line_x;
            cursor_y += WGF_FONT_LINE_HEIGHT;
            if (cursor_y >= screen_height) break;
            continue;
        }
        if (cursor_x >= screen_width || cursor_y >= screen_height)
            break;
        uint8_t glyph = character >= WGF_FONT_FIRST_CHAR && character < 127
            ? (uint8_t)(character - WGF_FONT_FIRST_CHAR)
            : (uint8_t)('?' - WGF_FONT_FIRST_CHAR);
        for (uint32_t row = 0; row < WGF_FONT_HEIGHT; ++row) {
            int64_t py = cursor_y + row;
            if (py < 0 || py >= screen_height) continue;
            for (uint32_t column = 0; column < WGF_FONT_WIDTH; ++column) {
                uint32_t alpha = wgf_font_coverage[glyph][row][column];
                int64_t px = cursor_x + column;
                if (!alpha || px < 0 || px >= screen_width) continue;
                uint32_t *pixel = (uint32_t *)((uint8_t *)display_buffer +
                    (uint64_t)py * framebuffer->pitch + (uint64_t)px * 4);
                uint32_t background = *pixel;
                uint32_t inverse = 255u - alpha;
                uint32_t red = (((color >> 16) & 0xffu) * alpha +
                                ((background >> 16) & 0xffu) * inverse + 127u) / 255u;
                uint32_t green = (((color >> 8) & 0xffu) * alpha +
                                  ((background >> 8) & 0xffu) * inverse + 127u) / 255u;
                uint32_t blue = ((color & 0xffu) * alpha +
                                 (background & 0xffu) * inverse + 127u) / 255u;
                *pixel = 0xff000000u | (red << 16) | (green << 8) | blue;
            }
        }
        cursor_x += WGF_FONT_ADVANCE;
    }
    return SYSCALL_SUCCESS;
}

static uint8_t gui_clip_rect(const struct limine_framebuffer *framebuffer,
                             const wgf_rect_t *rect, wgf_rect_t *clipped)
{
    if (!framebuffer || !rect || !clipped || !rect->width || !rect->height ||
        framebuffer->width > INT32_MAX || framebuffer->height > INT32_MAX)
        return 0;
    int64_t x0 = rect->x;
    int64_t y0 = rect->y;
    int64_t x1 = x0 + (int64_t)rect->width;
    int64_t y1 = y0 + (int64_t)rect->height;
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > (int64_t)framebuffer->width)
        x1 = (int64_t)framebuffer->width;
    if (y1 > (int64_t)framebuffer->height)
        y1 = (int64_t)framebuffer->height;
    if (x0 >= x1 || y0 >= y1)
        return 0;
    *clipped = (wgf_rect_t){ (int32_t)x0, (int32_t)y0,
                             (uint32_t)(x1 - x0),
                             (uint32_t)(y1 - y0) };
    return 1;
}

static void gui_copy_rect(void *destination, const void *source,
                          uint64_t pitch, const wgf_rect_t *rect)
{
    if (!destination || !source || !rect)
        return;
    uint64_t bytes = (uint64_t)rect->width * sizeof(uint32_t);
    uint64_t x_offset = (uint64_t)(uint32_t)rect->x * sizeof(uint32_t);
    for (uint32_t row = 0; row < rect->height; ++row) {
        uint64_t y = (uint64_t)(uint32_t)rect->y + row;
        volatile uint8_t *out = (volatile uint8_t *)destination +
                                y * pitch + x_offset;
        const volatile uint8_t *in = (const volatile uint8_t *)source +
                                     y * pitch + x_offset;
        for (uint64_t byte = 0; byte < bytes; ++byte)
            out[byte] = in[byte];
    }
}

static void gui_rect_union(wgf_rect_t *bounds, uint8_t *has_bounds,
                           const wgf_rect_t *rect)
{
    if (!rect || !rect->width || !rect->height)
        return;
    if (!*has_bounds) {
        *bounds = *rect;
        *has_bounds = 1;
        return;
    }

    int64_t x0 = bounds->x < rect->x ? bounds->x : rect->x;
    int64_t y0 = bounds->y < rect->y ? bounds->y : rect->y;
    int64_t bounds_x1 = (int64_t)bounds->x + bounds->width;
    int64_t bounds_y1 = (int64_t)bounds->y + bounds->height;
    int64_t rect_x1 = (int64_t)rect->x + rect->width;
    int64_t rect_y1 = (int64_t)rect->y + rect->height;
    int64_t x1 = bounds_x1 > rect_x1 ? bounds_x1 : rect_x1;
    int64_t y1 = bounds_y1 > rect_y1 ? bounds_y1 : rect_y1;
    *bounds = (wgf_rect_t){ (int32_t)x0, (int32_t)y0,
                            (uint32_t)(x1 - x0),
                            (uint32_t)(y1 - y0) };
}

int64_t sys_gui_flush(const void *user_backbuffer, uint64_t size,
                      const wgf_rect_t *user_damage)
{
    struct limine_framebuffer_response *response = framebuffer_request.response;
    if (!user_backbuffer || !response || response->framebuffer_count == 0 ||
        !response->framebuffers[0] || !response->framebuffers[0]->address)
        return SYSCALL_ERROR;

    struct limine_framebuffer *framebuffer = response->framebuffers[0];
    if (framebuffer->height && framebuffer->pitch > UINT64_MAX / framebuffer->height)
        return SYSCALL_ERROR;
    uint64_t framebuffer_size = framebuffer->pitch * framebuffer->height;
    if (size < framebuffer_size || size > 64 * 1024 * 1024ULL)
        return SYSCALL_ERROR;
    if (!syscall_user_range_valid(user_backbuffer, framebuffer_size))
        return SYSCALL_ERROR;

    const uintptr_t user_gui_address = 0x0000000040000000ULL;
    uintptr_t source_address = (uintptr_t)user_backbuffer;
    if (source_address != user_gui_address)
        return SYSCALL_ERROR;

    wgf_rect_t full = {0, 0, framebuffer->width, framebuffer->height};
    wgf_rect_t damage = full;
    uint8_t full_damage = user_damage == NULL;
    uint8_t has_damage = 1;
    if (user_damage) {
        if (!syscall_user_range_valid(user_damage, sizeof(*user_damage)))
            return SYSCALL_ERROR;
        wgf_rect_t requested = *user_damage;
        has_damage = gui_clip_rect(framebuffer, &requested, &damage);
        full_damage = has_damage && damage.x == 0 && damage.y == 0 &&
                      damage.width == framebuffer->width &&
                      damage.height == framebuffer->height;
    }

    void *display_buffer = display_get_backbuffer();
    if (!display_buffer) display_buffer = framebuffer->address;
    int16_t mouse_x = gui_cursor_x;
    int16_t mouse_y = gui_cursor_y;
    uint8_t current_cursor_valid = mouse_get_position(&mouse_x, &mouse_y);
    if (!current_cursor_valid && gui_cursor_valid) {
        mouse_x = gui_cursor_x;
        mouse_y = gui_cursor_y;
        current_cursor_valid = 1;
    }
    wgf_rect_t new_cursor = {0, 0, 0, 0};
    uint8_t cursor_drawn = current_cursor_valid &&
        gui_clip_rect(framebuffer,
                      &(wgf_rect_t){mouse_x, mouse_y, 16, 16},
                      &new_cursor);

    /* The app's userspace surface is the authoritative clean image. Recopy
     * the whole changed footprint from it instead of restoring cursor pixels
     * saved several frames earlier; that snapshot could hide app edits made
     * while the pointer sat still. One merged transfer also avoids multiple
     * VirtIO queue submissions for a single frame. */
    wgf_rect_t composed = {0, 0, 0, 0};
    uint8_t has_composed = 0;
    wgf_rect_t old_cursor = {0, 0, 0, 0};
    if (gui_cursor_valid)
        (void)gui_clip_rect(framebuffer,
            &(wgf_rect_t){gui_cursor_x, gui_cursor_y, 16, 16}, &old_cursor);
    if (full_damage)
        gui_rect_union(&composed, &has_composed, &full);
    else {
        if (has_damage)
            gui_rect_union(&composed, &has_composed, &damage);
        gui_rect_union(&composed, &has_composed, &old_cursor);
        gui_rect_union(&composed, &has_composed, &new_cursor);
    }
    if (has_composed)
        gui_copy_rect(display_buffer, user_backbuffer, framebuffer->pitch,
                      &composed);
    if (cursor_drawn) {
        cursor_draw_direct(display_buffer, framebuffer->pitch,
                           framebuffer->width, framebuffer->height,
                           mouse_x, mouse_y);
    }

    if (has_composed) {
        if (display_get_backbuffer()) {
            if (full_damage) display_backbuffer_flip();
            else display_backbuffer_flip_region(&composed);
        } else if (virtio_gpu_is_active()) {
            const wgf_rect_t *present_rect = full_damage ? &full : &composed;
            (void)virtio_gpu_present_buffer(display_buffer,
                                            framebuffer->width,
                                            framebuffer->height,
                                            framebuffer->pitch, present_rect);
        }
    }

    gui_cursor_valid = cursor_drawn;
    if (cursor_drawn) {
        gui_cursor_x = mouse_x;
        gui_cursor_y = mouse_y;
    }
    return SYSCALL_SUCCESS;
}

int64_t sys_poll_event(struct user_event *ev)
{
    if (!ev || !syscall_user_range_writable(ev, sizeof(*ev))) return SYSCALL_ERROR;

    /* The UI loop is suspended while a process runs. Poll both mouse backends
     * here so xHCI transfer events continue to reach foreground applications. */
    mouse_poll();
    usb_mouse_poll();

    while (pending_event_read != pending_event_write) {
        *ev = pending_user_events[pending_event_read];
        pending_event_read = (uint8_t)((pending_event_read + 1) % 64);
        return 1;
    }

    int16_t mouse_x = 0;
    int16_t mouse_y = 0;
    if (mouse_get_position(&mouse_x, &mouse_y)) {
        uint8_t buttons = mouse_get_buttons();
        if (!user_mouse_sampled) {
            user_mouse_x = mouse_x;
            user_mouse_y = mouse_y;
            user_mouse_buttons = buttons;
            user_mouse_sampled = 1;
        } else if (mouse_x != user_mouse_x || mouse_y != user_mouse_y ||
                   buttons != user_mouse_buttons) {
            *ev = (struct user_event) {
                .type = 1,
                .mouse_x = mouse_x,
                .mouse_y = mouse_y,
                .mouse_buttons = buttons
            };
            user_mouse_x = mouse_x;
            user_mouse_y = mouse_y;
            user_mouse_buttons = buttons;
            return 1;
        }
    }

    char ch;
    if (keyboard_read_char(&ch)) {
        *ev = (struct user_event){ .type = 2, .key_char = ch };
        return 1;
    }
    return 0;
}

void syscall_queue_mouse_event(int16_t x, int16_t y, uint8_t buttons)
{
    struct user_event event = {
        .type = 1,
        .mouse_x = x,
        .mouse_y = y,
        .mouse_buttons = buttons
    };
    queue_user_event(&event);
}
