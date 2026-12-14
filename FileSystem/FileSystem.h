#pragma once

#include <stdint.h>

#define WFS_MAGIC           0x57534653  /* "WSFS" */
#define WFS_VERSION         1

#define WFS_BLOCK_SIZE      512
#define WFS_MAX_INODES      32
#define WFS_MAX_FILENAME    64
#define WFS_DIRECT_BLOCKS   32
#define WFS_INDIRECT_BLOCKS (WFS_BLOCK_SIZE / sizeof(uint64_t))
#define WFS_MAX_FILE_BLOCKS (WFS_DIRECT_BLOCKS + WFS_INDIRECT_BLOCKS)
#define WFS_MAX_FILE_SIZE   ((uint64_t)WFS_MAX_FILE_BLOCKS * WFS_BLOCK_SIZE)

#define WFS_TYPE_FILE       1
#define WFS_TYPE_DIRECTORY  2
#define WFS_ROOT_INODE      1

/* Directory entry: 128 bytes (4 per 512-byte block) */
struct wfs_dirent {
    uint64_t inode_id;
    uint8_t type;
    uint8_t used;
    uint8_t reserved[54];
    char name[WFS_MAX_FILENAME];
} __attribute__((packed));

/* Superblock: 512 bytes (Block 0) */
struct wfs_superblock {
    uint32_t magic;
    uint32_t version;
    uint32_t block_size;
    uint32_t reserved0;

    uint64_t total_blocks;
    uint64_t free_blocks;

    uint64_t bitmap_start;
    uint64_t bitmap_blocks;

    uint64_t inode_start;
    uint64_t inode_blocks;

    uint64_t root_dir_block;
    uint64_t data_start;

    uint8_t reserved[432];
} __attribute__((packed));

/* Inode: 320 bytes. Keep this exact on-disk layout for WFS v1 compatibility. */
struct wfs_inode {
    uint64_t id;
    uint64_t size;

    uint32_t type;
    uint32_t flags;

    uint64_t direct[WFS_DIRECT_BLOCKS];

    uint8_t used;
    uint8_t reserved[39];
} __attribute__((packed));

uint8_t wfs_format(void);
uint8_t wfs_mount(void);
/* Format automatically only when the active backend is a fresh RAM disk. */
uint8_t wfs_mount_or_format_volatile(void);
uint8_t wfs_sync(void);

struct wfs_inode *wfs_create(const char *name);
struct wfs_inode *wfs_create_in_directory(struct wfs_inode *directory, const char *name);
/* Create a directory in the root namespace (e.g. Program, Drivers). */
struct wfs_inode *wfs_mkdir(const char *name);
uint8_t wfs_write(struct wfs_inode *inode, const void *buffer, uint64_t size);
uint8_t wfs_read(struct wfs_inode *inode, void *buffer, uint64_t capacity);
struct wfs_inode *wfs_find(const char *name);
struct wfs_inode *wfs_get_root_directory(void);
uint32_t wfs_list_directory(struct wfs_inode *directory,
                            struct wfs_dirent *out, uint32_t max_entries);
struct wfs_inode *wfs_find_in_directory(struct wfs_inode *directory, const char *name);
uint8_t wfs_delete(struct wfs_inode *inode);
uint8_t wfs_delete_in_directory(struct wfs_inode *directory, struct wfs_inode *inode);
