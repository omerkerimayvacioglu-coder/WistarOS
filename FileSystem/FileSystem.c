#include "FileSystem.h"
#include "../driver/storage.h"
#include "../include/debug.h"
#include "../include/string.h"

static struct wfs_superblock superblock;
static struct wfs_inode inode_cache[WFS_MAX_INODES];
static uint8_t mounted = 0;
static uint64_t inode_slot_limit = 0;

#define WFS_INODES_PER_BLOCK (WFS_BLOCK_SIZE / sizeof(struct wfs_inode))
_Static_assert(sizeof(struct wfs_inode) == 320,
               "WFS v1 inode layout must remain 320 bytes");

/* Reuse eight reserved inode bytes so the WFS v1 on-disk layout stays intact. */
static uint64_t inode_indirect_block(const struct wfs_inode *inode)
{
    uint64_t block = 0;
    memcpy(&block, inode->reserved, sizeof(block));
    return block;
}

static void inode_set_indirect_block(struct wfs_inode *inode, uint64_t block)
{
    memcpy(inode->reserved, &block, sizeof(block));
}

/*
 * Bitmap helpers
 */

static uint8_t bitmap_get(uint64_t block)
{
    if (block >= superblock.total_blocks ||
        block / 4096 >= superblock.bitmap_blocks) {
        return 1;
    }

    uint8_t bitmap[WFS_BLOCK_SIZE];
    uint64_t bitmap_block = superblock.bitmap_start + (block / 4096);
    uint64_t bit = block % 4096;

    if (!storage_read_block(bitmap_block, bitmap)) {
        return 1;
    }

    return (bitmap[bit / 8] >> (bit % 8)) & 1;
}

static uint8_t bitmap_set(uint64_t block, uint8_t value)
{
    if (block >= superblock.total_blocks ||
        block / 4096 >= superblock.bitmap_blocks) {
        return 0;
    }

    uint8_t bitmap[WFS_BLOCK_SIZE];
    uint64_t bitmap_block = superblock.bitmap_start + (block / 4096);
    uint64_t bit = block % 4096;

    if (!storage_read_block(bitmap_block, bitmap)) {
        return 0;
    }

    if (value) {
        bitmap[bit / 8] |= (1 << (bit % 8));
    } else {
        bitmap[bit / 8] &= ~(1 << (bit % 8));
    }

    return storage_write_block(bitmap_block, bitmap);
}

static uint64_t allocate_block(void)
{
    uint64_t bitmap_limit = superblock.bitmap_blocks * 4096;
    uint64_t block_limit = superblock.total_blocks < bitmap_limit
        ? superblock.total_blocks : bitmap_limit;
    for (uint64_t block = superblock.data_start; block < block_limit; block++) {
        if (!bitmap_get(block)) {
            if (!bitmap_set(block, 1)) {
                return 0;
            }

            if (superblock.free_blocks > 0) {
                superblock.free_blocks--;
            }
            return block;
        }
    }

    return 0;
}

static uint8_t valid_data_block(uint64_t block)
{
    return block >= superblock.data_start &&
        block < superblock.total_blocks &&
        block / 4096 < superblock.bitmap_blocks;
}

static uint8_t load_indirect_table(const struct wfs_inode *inode,
                                   uint64_t table[WFS_INDIRECT_BLOCKS])
{
    uint64_t indirect_block = inode_indirect_block(inode);
    memset(table, 0, WFS_BLOCK_SIZE);
    if (!indirect_block) return 1;
    if (!valid_data_block(indirect_block) ||
        !storage_read_block(indirect_block, table)) {
        debug_write("wfs: invalid or unreadable indirect block\n");
        return 0;
    }
    return 1;
}

static uint8_t valid_directory_block(uint64_t block)
{
    return block == superblock.root_dir_block || valid_data_block(block);
}

/*
 * Superblock operations
 */

static uint8_t save_superblock(void)
{
    uint8_t buffer[WFS_BLOCK_SIZE];
    memset(buffer, 0, WFS_BLOCK_SIZE);
    memcpy(buffer, &superblock, sizeof(struct wfs_superblock));
    return storage_write_block(0, buffer);
}

/*
 * Inode operations (the current 320-byte inode uses one 512-byte block)
 */

static uint8_t save_inode(struct wfs_inode *inode)
{
    if (!inode || inode->id == 0 || inode->id > inode_slot_limit ||
        WFS_INODES_PER_BLOCK == 0) {
        return 0;
    }

    uint64_t index = inode->id - 1;
    uint64_t inodes_per_block = WFS_BLOCK_SIZE / sizeof(struct wfs_inode);
    uint64_t block = superblock.inode_start + (index / inodes_per_block);
    uint64_t offset = (index % inodes_per_block) * sizeof(struct wfs_inode);

    uint8_t buffer[WFS_BLOCK_SIZE];
    if (!storage_read_block(block, buffer)) {
        return 0;
    }

    memcpy(&buffer[offset], inode, sizeof(struct wfs_inode));
    return storage_write_block(block, buffer);
}

static uint8_t load_inode(uint64_t id, struct wfs_inode *inode)
{
    if (id == 0 || id > inode_slot_limit || !inode ||
        WFS_INODES_PER_BLOCK == 0) {
        return 0;
    }

    uint64_t index = id - 1;
    uint64_t inodes_per_block = WFS_BLOCK_SIZE / sizeof(struct wfs_inode);
    uint64_t block = superblock.inode_start + (index / inodes_per_block);
    uint64_t offset = (index % inodes_per_block) * sizeof(struct wfs_inode);

    uint8_t buffer[WFS_BLOCK_SIZE];
    if (!storage_read_block(block, buffer)) {
        return 0;
    }

    memcpy(inode, &buffer[offset], sizeof(struct wfs_inode));
    return 1;
}

/*
 * Directory operations
 */

static uint8_t directory_add(struct wfs_inode *directory, const char *name,
                             uint64_t inode_id, uint8_t type)
{
    if (!directory || !directory->used || directory->type != WFS_TYPE_DIRECTORY ||
        !name || name[0] == '\0' || inode_id == 0) {
        return 0;
    }
    uint64_t name_length = 0;
    while (name_length < WFS_MAX_FILENAME && name[name_length]) name_length++;
    if (name_length == WFS_MAX_FILENAME) return 0;

    uint8_t buffer[WFS_BLOCK_SIZE];
    uint64_t entry_count = WFS_BLOCK_SIZE / sizeof(struct wfs_dirent);
    for (uint64_t direct = 0; direct < WFS_DIRECT_BLOCKS; ++direct) {
        if (directory->direct[direct] == 0) {
            directory->direct[direct] = allocate_block();
            if (!directory->direct[direct]) return 0;
            memset(buffer, 0, sizeof(buffer));
        } else if (!storage_read_block(directory->direct[direct], buffer)) {
            return 0;
        }
        struct wfs_dirent *entries = (struct wfs_dirent *)buffer;
        for (uint64_t i = 0; i < entry_count; i++) {
            if (entries[i].used) continue;

        memset(&entries[i], 0, sizeof(struct wfs_dirent));
        entries[i].inode_id = inode_id;
        entries[i].type = type;
        entries[i].used = 1;
        strncpy(entries[i].name, name, WFS_MAX_FILENAME - 1);
        entries[i].name[WFS_MAX_FILENAME - 1] = '\0';

        if (!storage_write_block(directory->direct[direct], buffer)) {
            return 0;
        }

        directory->size += sizeof(struct wfs_dirent);
        return save_inode(directory);
        }
    }

    return 0;
}

static uint8_t directory_remove_from(struct wfs_inode *directory, const char *name)
{
    if (!directory || !directory->used || directory->type != WFS_TYPE_DIRECTORY || !name) {
        return 0;
    }

    uint8_t buffer[WFS_BLOCK_SIZE];
    uint64_t entry_count = WFS_BLOCK_SIZE / sizeof(struct wfs_dirent);
    for (uint64_t direct = 0; direct < WFS_DIRECT_BLOCKS; ++direct) {
        if (!valid_directory_block(directory->direct[direct]) ||
            !storage_read_block(directory->direct[direct], buffer)) continue;
        struct wfs_dirent *entries = (struct wfs_dirent *)buffer;
        for (uint64_t i = 0; i < entry_count; i++) {
            if (!entries[i].used || strcmp(entries[i].name, name) != 0) continue;
            memset(&entries[i], 0, sizeof(struct wfs_dirent));
            if (!storage_write_block(directory->direct[direct], buffer)) return 0;
            if (directory->size >= sizeof(struct wfs_dirent)) {
                directory->size -= sizeof(struct wfs_dirent);
            }
            return save_inode(directory);
        }
    }

    return 0;
}

/*
 * Format filesystem
 */

uint8_t wfs_format(void)
{
    debug_write("wfs: formatting filesystem\n");
    mounted = 0;
    inode_slot_limit = 0;

    uint64_t total_blocks = storage_get_total_blocks();
    if (storage_get_block_size() != WFS_BLOCK_SIZE || total_blocks < 64 ||
        WFS_INODES_PER_BLOCK == 0) {
        debug_write("wfs: disk too small (less than 64 blocks)\n");
        return 0;
    }

    memset(&superblock, 0, sizeof(superblock));
    superblock.magic = WFS_MAGIC;
    superblock.version = WFS_VERSION;
    superblock.block_size = WFS_BLOCK_SIZE;
    superblock.total_blocks = total_blocks;
    superblock.bitmap_start = 1;

    /* One bitmap block tracks 4096 storage blocks. */
    superblock.bitmap_blocks = total_blocks / 4096 +
        ((total_blocks % 4096) != 0);

    superblock.inode_start = superblock.bitmap_start + superblock.bitmap_blocks;
    /* Inodes may not straddle storage blocks; the current inode is 320 bytes. */
    superblock.inode_blocks = WFS_MAX_INODES / WFS_INODES_PER_BLOCK +
        ((WFS_MAX_INODES % WFS_INODES_PER_BLOCK) != 0);

    superblock.root_dir_block = superblock.inode_start + superblock.inode_blocks;
    superblock.data_start = superblock.root_dir_block + 1;
    if (superblock.bitmap_blocks == 0 || superblock.data_start >= total_blocks) {
        debug_write("wfs: disk too small for filesystem metadata\n");
        return 0;
    }
    superblock.free_blocks = total_blocks > superblock.data_start ? (total_blocks - superblock.data_start) : 0;

    debug_write("wfs: total_blocks=");
    debug_write_hex64(total_blocks);
    debug_write(" data_start=");
    debug_write_hex64(superblock.data_start);
    debug_write(" free_blocks=");
    debug_write_hex64(superblock.free_blocks);
    debug_write("\n");

    /* Clear bitmap blocks */
    uint8_t zero[WFS_BLOCK_SIZE];
    memset(zero, 0, WFS_BLOCK_SIZE);

    for (uint64_t i = 0; i < superblock.bitmap_blocks; i++) {
        if (!storage_write_block(superblock.bitmap_start + i, zero)) {
            debug_write("wfs: failed to clear bitmap\n");
            return 0;
        }
    }

    /* Mark metadata blocks (0 .. data_start - 1) as used in bitmap */
    for (uint64_t block = 0; block < superblock.data_start; block++) {
        if (!bitmap_set(block, 1)) {
            debug_write("wfs: failed to mark metadata blocks\n");
            return 0;
        }
    }

    /* Clear inode table blocks */
    for (uint64_t i = 0; i < superblock.inode_blocks; i++) {
        if (!storage_write_block(superblock.inode_start + i, zero)) {
            debug_write("wfs: failed to clear inode table\n");
            return 0;
        }
    }

    /* Clear root directory block */
    if (!storage_write_block(superblock.root_dir_block, zero)) {
        debug_write("wfs: failed to clear root directory block\n");
        return 0;
    }

    /* Initialize inode cache */
    memset(inode_cache, 0, sizeof(inode_cache));
    inode_slot_limit = WFS_MAX_INODES;

    /* Root directory inode (ID = 1) */
    inode_cache[0].id = WFS_ROOT_INODE;
    inode_cache[0].size = 0;
    inode_cache[0].type = WFS_TYPE_DIRECTORY;
    inode_cache[0].flags = 0;
    inode_cache[0].used = 1;
    inode_cache[0].direct[0] = superblock.root_dir_block;

    for (uint64_t i = 1; i < WFS_MAX_INODES; i++) {
        inode_cache[i].id = i + 1;
        inode_cache[i].used = 0;
    }

    if (!save_inode(&inode_cache[0])) {
        debug_write("wfs: failed to save root inode\n");
        return 0;
    }

    if (!save_superblock()) {
        debug_write("wfs: failed to save superblock\n");
        return 0;
    }

    mounted = 1;
    debug_write("wfs: format complete successfully\n");
    return 1;
}

/*
 * Mount filesystem
 */

uint8_t wfs_mount(void)
{
    mounted = 0;
    inode_slot_limit = 0;
    uint8_t buffer[WFS_BLOCK_SIZE];

    if (!storage_read_block(0, buffer)) {
        debug_write("wfs: failed to read superblock from disk\n");
        return 0;
    }

    memcpy(&superblock, buffer, sizeof(struct wfs_superblock));

    if (superblock.magic != WFS_MAGIC) {
        debug_write("wfs: invalid filesystem magic (0x");
        debug_write_hex32(superblock.magic);
        debug_write(" != 0x");
        debug_write_hex32(WFS_MAGIC);
        debug_write(")\n");
        return 0;
    }

    if (superblock.version != WFS_VERSION) {
        debug_write("wfs: unsupported filesystem version\n");
        return 0;
    }

    uint64_t device_blocks = storage_get_total_blocks();
    if (superblock.block_size != WFS_BLOCK_SIZE ||
        superblock.total_blocks < 64 || superblock.total_blocks > device_blocks ||
        superblock.bitmap_start != 1 || superblock.bitmap_blocks == 0 ||
        superblock.bitmap_blocks > superblock.total_blocks - superblock.bitmap_start ||
        superblock.inode_start != superblock.bitmap_start + superblock.bitmap_blocks ||
        superblock.inode_blocks == 0 ||
        superblock.inode_blocks > superblock.total_blocks - superblock.inode_start ||
        superblock.root_dir_block != superblock.inode_start + superblock.inode_blocks ||
        superblock.root_dir_block >= superblock.total_blocks - 1 ||
        superblock.data_start != superblock.root_dir_block + 1) {
        debug_write("wfs: invalid filesystem geometry\n");
        return 0;
    }

    inode_slot_limit = superblock.inode_blocks * WFS_INODES_PER_BLOCK;
    if (inode_slot_limit > WFS_MAX_INODES) inode_slot_limit = WFS_MAX_INODES;
    if (inode_slot_limit == 0) {
        debug_write("wfs: inode table is empty\n");
        return 0;
    }

    /* Load all inodes from disk */
    memset(inode_cache, 0, sizeof(inode_cache));
    for (uint64_t i = 0; i < inode_slot_limit; i++) {
        if (!load_inode(i + 1, &inode_cache[i])) {
            inode_slot_limit = 0;
            debug_write("wfs: failed to load inode table\n");
            return 0;
        }
    }

    /* Verify root directory inode */
    if (!inode_cache[0].used || inode_cache[0].type != WFS_TYPE_DIRECTORY) {
        debug_write("wfs: invalid root directory inode on disk\n");
        return 0;
    }

    mounted = 1;
    debug_write("wfs: filesystem mounted successfully\n");
    return 1;
}

uint8_t wfs_mount_or_format_volatile(void)
{
    if (wfs_mount()) return 1;

    if (!storage_is_volatile()) {
        debug_write("wfs: disk is unformatted or invalid; preserving its contents\n");
        return 0;
    }

    debug_write("wfs: initializing fresh RAM-backed storage\n");
    if (!wfs_format()) return 0;
    return wfs_mount();
}

uint8_t wfs_sync(void)
{
    if (mounted && !save_superblock()) return 0;
    return storage_flush();
}

/*
 * Create file
 */

struct wfs_inode *wfs_create(const char *name)
{
    if (!mounted || !name || name[0] == '\0') {
        return 0;
    }
    uint64_t name_length = 0;
    while (name_length < WFS_MAX_FILENAME && name[name_length]) name_length++;
    if (name_length == WFS_MAX_FILENAME) return 0;

    /* Check if file with same name already exists */
    if (wfs_find(name)) {
        debug_write("wfs: file already exists\n");
        return 0;
    }

    /* Scan for free inode (Index 1..31, Inode ID 2..32) */
    for (uint64_t i = 1; i < inode_slot_limit; i++) {
        if (!inode_cache[i].used) {
            struct wfs_inode *inode = &inode_cache[i];
            memset(inode, 0, sizeof(struct wfs_inode));

            inode->id = i + 1;
            inode->size = 0;
            inode->type = WFS_TYPE_FILE;
            inode->flags = 0;
            inode->used = 1;

            if (!save_inode(inode)) {
                inode->used = 0;
                debug_write("wfs: failed to save new inode\n");
                return 0;
            }

            if (!directory_add(&inode_cache[WFS_ROOT_INODE - 1], name, inode->id, WFS_TYPE_FILE)) {
                inode->used = 0;
                save_inode(inode);
                debug_write("wfs: failed to add directory entry\n");
                return 0;
            }

            debug_write("wfs: created file '");
            debug_write(name);
            debug_write("' (inode=");
            debug_write_hex64(inode->id);
            debug_write(")\n");

            return inode;
        }
    }

    debug_write("wfs: no free inodes\n");
    return 0;
}

struct wfs_inode *wfs_create_in_directory(struct wfs_inode *directory, const char *name)
{
    if (!mounted || !directory || !name || name[0] == '\0' ||
        directory->type != WFS_TYPE_DIRECTORY ||
        !directory->used || wfs_find_in_directory(directory, name)) return 0;
    uint64_t name_length = 0;
    while (name_length < WFS_MAX_FILENAME && name[name_length]) name_length++;
    if (name_length == WFS_MAX_FILENAME) return 0;

    for (uint64_t i = 1; i < inode_slot_limit; ++i) {
        if (inode_cache[i].used) continue;
        struct wfs_inode *inode = &inode_cache[i];
        memset(inode, 0, sizeof(*inode));
        inode->id = i + 1;
        inode->type = WFS_TYPE_FILE;
        inode->used = 1;
        if (!save_inode(inode) || !directory_add(directory, name, inode->id, WFS_TYPE_FILE)) {
            memset(inode, 0, sizeof(*inode));
            inode->id = i + 1;
            save_inode(inode);
            return 0;
        }
        return inode;
    }
    return 0;
}

/* Create a root-level directory and allocate its first directory block. */
struct wfs_inode *wfs_mkdir(const char *name)
{
    if (!mounted || !name || name[0] == '\0' || wfs_find(name)) {
        return 0;
    }
    uint64_t name_length = 0;
    while (name_length < WFS_MAX_FILENAME && name[name_length]) name_length++;
    if (name_length == WFS_MAX_FILENAME) return 0;

    for (uint64_t i = 1; i < inode_slot_limit; ++i) {
        if (inode_cache[i].used) continue;

        uint64_t block = allocate_block();
        if (block == 0) return 0;

        struct wfs_inode *inode = &inode_cache[i];
        memset(inode, 0, sizeof(*inode));
        inode->id = i + 1;
        inode->type = WFS_TYPE_DIRECTORY;
        inode->used = 1;
        inode->direct[0] = block;

        uint8_t zero[WFS_BLOCK_SIZE];
        memset(zero, 0, sizeof(zero));
        if (!storage_write_block(block, zero) || !save_inode(inode) ||
            !directory_add(&inode_cache[WFS_ROOT_INODE - 1], name, inode->id, WFS_TYPE_DIRECTORY)) {
            bitmap_set(block, 0);
            superblock.free_blocks++;
            memset(inode, 0, sizeof(*inode));
            inode->id = i + 1;
            save_superblock();
            return 0;
        }

        save_superblock();
        return inode;
    }
    return 0;
}

/*
 * Write to file
 */

uint8_t wfs_write(struct wfs_inode *inode, const void *buffer, uint64_t size)
{
    if (!mounted || !inode || !inode->used || (!buffer && size > 0)) {
        return 0;
    }

    if (size > WFS_MAX_FILE_SIZE || inode->type != WFS_TYPE_FILE) {
        debug_write("wfs: file too large (max 48 KiB) or not a file\n");
        return 0;
    }

    uint64_t block_count = (size + WFS_BLOCK_SIZE - 1) / WFS_BLOCK_SIZE;
    uint64_t direct[WFS_DIRECT_BLOCKS];
    uint64_t indirect[WFS_INDIRECT_BLOCKS];
    uint64_t old_indirect[WFS_INDIRECT_BLOCKS];
    memcpy(direct, inode->direct, sizeof(direct));
    if (!load_indirect_table(inode, indirect)) return 0;
    memcpy(old_indirect, indirect, sizeof(indirect));
    struct wfs_inode original_inode;
    memcpy(&original_inode, inode, sizeof(original_inode));

    uint64_t indirect_block = inode_indirect_block(inode);
    uint64_t newly_allocated[WFS_MAX_FILE_BLOCKS + 1];
    uint64_t newly_allocated_count = 0;
    if (block_count > WFS_DIRECT_BLOCKS && !indirect_block) {
        indirect_block = allocate_block();
        if (!indirect_block) {
            debug_write("wfs: disk full allocating indirect block\n");
            return 0;
        }
        newly_allocated[newly_allocated_count++] = indirect_block;
    }

    const uint8_t *src = (const uint8_t *)buffer;

    for (uint64_t i = 0; i < block_count; i++) {
        uint64_t *block_pointer = i < WFS_DIRECT_BLOCKS
            ? &direct[i] : &indirect[i - WFS_DIRECT_BLOCKS];
        if (*block_pointer == 0) {
            *block_pointer = allocate_block();
            if (*block_pointer == 0) {
                debug_write("wfs: disk full during write\n");
                goto rollback_allocations;
            }
            newly_allocated[newly_allocated_count++] = *block_pointer;
        } else if (!valid_data_block(*block_pointer)) {
            debug_write("wfs: invalid data block in inode\n");
            goto rollback_allocations;
        }

        uint8_t block[WFS_BLOCK_SIZE];
        memset(block, 0, WFS_BLOCK_SIZE);

        uint64_t remaining = size - (i * WFS_BLOCK_SIZE);
        uint64_t copy_size = remaining < WFS_BLOCK_SIZE ? remaining : WFS_BLOCK_SIZE;
        memcpy(block, src + (i * WFS_BLOCK_SIZE), copy_size);

        if (!storage_write_block(*block_pointer, block)) {
            debug_write("wfs: write block failed\n");
            goto rollback_allocations;
        }
    }

    /* Drop pointers to unused blocks in the new indirect table.  The old blocks
     * stay allocated until the inode update commits successfully. */
    uint64_t direct_keep = block_count < WFS_DIRECT_BLOCKS
        ? block_count : WFS_DIRECT_BLOCKS;
    for (uint64_t i = direct_keep; i < WFS_DIRECT_BLOCKS; i++) {
        direct[i] = 0;
    }

    uint64_t indirect_keep = block_count > WFS_DIRECT_BLOCKS
        ? block_count - WFS_DIRECT_BLOCKS : 0;
    for (uint64_t i = indirect_keep; i < WFS_INDIRECT_BLOCKS; i++) {
        indirect[i] = 0;
    }

    uint8_t has_indirect_data = 0;
    for (uint64_t i = 0; i < WFS_INDIRECT_BLOCKS; ++i)
        if (indirect[i]) { has_indirect_data = 1; break; }
    if (has_indirect_data && !storage_write_block(indirect_block, indirect))
        goto rollback_allocations;

    memcpy(inode->direct, direct, sizeof(direct));
    inode_set_indirect_block(inode, has_indirect_data ? indirect_block : 0);
    inode->size = size;
    if (!save_inode(inode)) {
        memcpy(inode, &original_inode, sizeof(*inode));
        (void)save_inode(inode);
        uint64_t old_indirect_block = inode_indirect_block(&original_inode);
        if (old_indirect_block && has_indirect_data)
            (void)storage_write_block(old_indirect_block, old_indirect);
        goto rollback_allocations;
    }

    /* The inode no longer references these old blocks, so they can be freed. */
    for (uint64_t i = direct_keep; i < WFS_DIRECT_BLOCKS; ++i) {
        uint64_t old_block = original_inode.direct[i];
        if (old_block && valid_data_block(old_block) && bitmap_set(old_block, 0))
            superblock.free_blocks++;
    }
    for (uint64_t i = indirect_keep; i < WFS_INDIRECT_BLOCKS; ++i) {
        uint64_t old_block = old_indirect[i];
        if (old_block && valid_data_block(old_block) && bitmap_set(old_block, 0))
            superblock.free_blocks++;
    }
    uint64_t old_indirect_block = inode_indirect_block(&original_inode);
    if (old_indirect_block && !has_indirect_data &&
        valid_data_block(old_indirect_block) &&
        bitmap_set(old_indirect_block, 0))
        superblock.free_blocks++;

    if (!save_superblock())
        debug_write("wfs: file saved but free-space metadata could not be synced\n");
    return 1;

rollback_allocations:
    /* The inode still points at its original blocks; release this write's allocations. */
    while (newly_allocated_count) {
        uint64_t block = newly_allocated[--newly_allocated_count];
        if (bitmap_set(block, 0)) superblock.free_blocks++;
    }
    return 0;
}

/*
 * Read from file
 */

uint8_t wfs_read(struct wfs_inode *inode, void *buffer, uint64_t capacity)
{
    if (!mounted || !inode || !inode->used || inode->type != WFS_TYPE_FILE ||
        (!buffer && inode->size > 0) ||
        inode->size > capacity ||
        inode->size > WFS_MAX_FILE_SIZE) {
        return 0;
    }

    if (inode->size == 0) {
        return 1;
    }

    uint8_t *dst = (uint8_t *)buffer;
    uint64_t block_count = (inode->size + WFS_BLOCK_SIZE - 1) / WFS_BLOCK_SIZE;
    uint64_t indirect[WFS_INDIRECT_BLOCKS];
    if (!load_indirect_table(inode, indirect) ||
        (block_count > WFS_DIRECT_BLOCKS && !inode_indirect_block(inode))) return 0;

    for (uint64_t i = 0; i < block_count; i++) {
        uint64_t block_number = i < WFS_DIRECT_BLOCKS
            ? inode->direct[i] : indirect[i - WFS_DIRECT_BLOCKS];
        if (!valid_data_block(block_number)) {
            return 0;
        }

        uint8_t block[WFS_BLOCK_SIZE];
        if (!storage_read_block(block_number, block)) {
            debug_write("wfs: read block failed\n");
            return 0;
        }

        uint64_t remaining = inode->size - (i * WFS_BLOCK_SIZE);
        uint64_t copy_size = remaining < WFS_BLOCK_SIZE ? remaining : WFS_BLOCK_SIZE;
        memcpy(dst + (i * WFS_BLOCK_SIZE), block, copy_size);
    }

    return 1;
}

/*
 * Find file by name
 */

struct wfs_inode *wfs_find(const char *name)
{
    if (!mounted || !name) {
        return 0;
    }

    struct wfs_inode *root = &inode_cache[WFS_ROOT_INODE - 1];
    if (!root->used || root->type != WFS_TYPE_DIRECTORY) {
        return 0;
    }

    uint8_t buffer[WFS_BLOCK_SIZE];
    uint64_t entry_count = WFS_BLOCK_SIZE / sizeof(struct wfs_dirent);
    for (uint64_t direct = 0; direct < WFS_DIRECT_BLOCKS; ++direct) {
        if (!valid_directory_block(root->direct[direct]) ||
            !storage_read_block(root->direct[direct], buffer)) continue;
        struct wfs_dirent *entries = (struct wfs_dirent *)buffer;
        for (uint64_t i = 0; i < entry_count; i++) {
        if (!entries[i].used) {
            continue;
        }

        if (strcmp(entries[i].name, name) == 0) {
            uint64_t inode_id = entries[i].inode_id;
            if (inode_id >= 1 && inode_id <= inode_slot_limit &&
                inode_cache[inode_id - 1].used) {
                return &inode_cache[inode_id - 1];
            }
            return 0;
        }
        }
    }

    return 0;
}

uint32_t wfs_list_directory(struct wfs_inode *directory,
                            struct wfs_dirent *out, uint32_t max_entries)
{
    if (!mounted || !directory || !out || max_entries == 0) return 0;
    if (!directory->used || directory->type != WFS_TYPE_DIRECTORY) return 0;

    uint32_t count = 0;
    uint8_t buffer[WFS_BLOCK_SIZE];
    uint64_t entry_count = WFS_BLOCK_SIZE / sizeof(struct wfs_dirent);
    for (uint64_t direct = 0; direct < WFS_DIRECT_BLOCKS && count < max_entries; ++direct) {
        if (!valid_directory_block(directory->direct[direct]) ||
            !storage_read_block(directory->direct[direct], buffer)) continue;
        struct wfs_dirent *entries = (struct wfs_dirent *)buffer;
        for (uint64_t i = 0; i < entry_count && count < max_entries; ++i) {
            if (!entries[i].used) continue;
            memcpy(&out[count++], &entries[i], sizeof(struct wfs_dirent));
        }
    }
    return count;
}

struct wfs_inode *wfs_find_in_directory(struct wfs_inode *directory, const char *name)
{
    if (!mounted || !directory || !directory->used || !name ||
        directory->type != WFS_TYPE_DIRECTORY) return 0;
    uint8_t buffer[WFS_BLOCK_SIZE];
    uint64_t entry_count = WFS_BLOCK_SIZE / sizeof(struct wfs_dirent);
    for (uint64_t direct = 0; direct < WFS_DIRECT_BLOCKS; ++direct) {
        if (!directory->direct[direct] || !storage_read_block(directory->direct[direct], buffer)) continue;
        struct wfs_dirent *entries = (struct wfs_dirent *)buffer;
        for (uint64_t i = 0; i < entry_count; ++i) {
            if (entries[i].used && strcmp(entries[i].name, name) == 0 &&
                entries[i].inode_id >= 1 && entries[i].inode_id <= inode_slot_limit &&
                inode_cache[entries[i].inode_id - 1].used)
                return &inode_cache[entries[i].inode_id - 1];
        }
    }
    return 0;
}

struct wfs_inode *wfs_get_root_directory(void)
{
    if (!mounted || !inode_cache[WFS_ROOT_INODE - 1].used ||
        inode_cache[WFS_ROOT_INODE - 1].type != WFS_TYPE_DIRECTORY) return 0;
    return &inode_cache[WFS_ROOT_INODE - 1];
}

static uint8_t directory_is_empty(struct wfs_inode *directory)
{
    uint8_t buffer[WFS_BLOCK_SIZE];
    uint64_t entry_count = WFS_BLOCK_SIZE / sizeof(struct wfs_dirent);
    for (uint64_t direct = 0; direct < WFS_DIRECT_BLOCKS; ++direct) {
        if (!valid_directory_block(directory->direct[direct]) ||
            !storage_read_block(directory->direct[direct], buffer)) continue;
        struct wfs_dirent *entries = (struct wfs_dirent *)buffer;
        for (uint64_t i = 0; i < entry_count; ++i)
            if (entries[i].used) return 0;
    }
    return 1;
}

/*
 * Delete file
 */

uint8_t wfs_delete_in_directory(struct wfs_inode *directory, struct wfs_inode *inode)
{
    if (!mounted || !directory || !directory->used ||
        directory->type != WFS_TYPE_DIRECTORY || !inode || !inode->used ||
        inode->id == WFS_ROOT_INODE || inode->id > inode_slot_limit ||
        &inode_cache[inode->id - 1] != inode ||
        (inode->type != WFS_TYPE_FILE && inode->type != WFS_TYPE_DIRECTORY) ||
        (inode->type == WFS_TYPE_DIRECTORY && !directory_is_empty(inode))) {
        return 0;
    }

    /* Validate data pointers and locate the exact directory entry first. */
    uint8_t buffer[WFS_BLOCK_SIZE];
    char entry_name[WFS_MAX_FILENAME] = {0};
    uint8_t found = 0;
    for (uint64_t i = 0; i < WFS_DIRECT_BLOCKS; ++i) {
        if (inode->direct[i] && !valid_data_block(inode->direct[i])) return 0;
    }
    uint64_t indirect[WFS_INDIRECT_BLOCKS];
    if (!load_indirect_table(inode, indirect)) return 0;
    for (uint64_t i = 0; i < WFS_INDIRECT_BLOCKS; ++i) {
        if (indirect[i] && !valid_data_block(indirect[i])) return 0;
    }
    for (uint64_t direct = 0; direct < WFS_DIRECT_BLOCKS; ++direct) {
        if (valid_directory_block(directory->direct[direct]) &&
            storage_read_block(directory->direct[direct], buffer)) {
        struct wfs_dirent *entries = (struct wfs_dirent *)buffer;
        uint64_t entry_count = WFS_BLOCK_SIZE / sizeof(struct wfs_dirent);
        for (uint64_t i = 0; i < entry_count; i++) {
            if (entries[i].used && entries[i].inode_id == inode->id) {
                memcpy(entry_name, entries[i].name, sizeof(entry_name));
                entry_name[sizeof(entry_name) - 1] = '\0';
                found = 1;
                break;
            }
        }
        }
        if (found) break;
    }
    if (!found || !directory_remove_from(directory, entry_name)) return 0;

    /* Free all allocated data blocks */
    for (uint64_t i = 0; i < WFS_DIRECT_BLOCKS; i++) {
        if (inode->direct[i] != 0) {
            if (!bitmap_set(inode->direct[i], 0)) return 0;
            inode->direct[i] = 0;
            superblock.free_blocks++;
        }
    }
    for (uint64_t i = 0; i < WFS_INDIRECT_BLOCKS; ++i) {
        if (indirect[i]) {
            if (!bitmap_set(indirect[i], 0)) return 0;
            indirect[i] = 0;
            superblock.free_blocks++;
        }
    }
    uint64_t indirect_block = inode_indirect_block(inode);
    if (indirect_block) {
        if (!bitmap_set(indirect_block, 0)) return 0;
        inode_set_indirect_block(inode, 0);
        superblock.free_blocks++;
    }

    inode->size = 0;
    inode->used = 0;

    save_superblock();
    return save_inode(inode);
}

uint8_t wfs_delete(struct wfs_inode *inode)
{
    return wfs_delete_in_directory(wfs_get_root_directory(), inode);
}
