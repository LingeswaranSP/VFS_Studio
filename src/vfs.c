/**
 * @file vfs.c
 * @brief Virtual File System Implementation
 * 
 * Implements hierarchical Unix-style filesystem:
 * - Superblock management
 * - Inode & Data Block Bitmap allocation
 * - Direct (8) and Single Indirect (128) block mapping
 * - Hierarchical directory tree (dirent array, '.', '..')
 * - Full path resolution (absolute and relative)
 * - File operations (create, read, write, append, delete, copy, move)
 * - Directory operations (mkdir, rmdir, recursive rm, ls, tree, cd, pwd)
 * - Inspection & ASCII block map visualization
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "vfs.h"
#include "disk.h"
#include "bitmap.h"

/* In-memory filesystem state */
static Superblock g_sb;
static uint8_t g_inode_bitmap[FS_BLOCK_SIZE];
static uint8_t g_data_bitmap[FS_BLOCK_SIZE];
static int g_mounted = 0;

static uint32_t g_cwd_inode = FS_ROOT_INODE;
static char g_cwd_path[VFS_MAX_PATH] = "/";

/* ========================================================================= */
/*                       LOW-LEVEL DISK & INODE HELPERS                      */
/* ========================================================================= */

static int sync_superblock(void) {
    return disk_write_block(0, &g_sb);
}

static int sync_inode_bitmap(void) {
    return disk_write_block(g_sb.inode_bitmap_block, g_inode_bitmap);
}

static int sync_data_bitmap(void) {
    return disk_write_block(g_sb.data_bitmap_block, g_data_bitmap);
}

static int read_inode(uint32_t inode_num, Inode *inode) {
    if (inode_num >= g_sb.total_inodes || !inode) return VFS_ERR_INVALID_PATH;

    uint32_t block_idx = g_sb.inode_table_start + (inode_num / FS_INODES_PER_BLOCK);
    uint32_t offset_in_block = (inode_num % FS_INODES_PER_BLOCK) * FS_INODE_SIZE;

    uint8_t buffer[FS_BLOCK_SIZE];
    if (disk_read_block(block_idx, buffer) != DISK_SUCCESS) {
        return VFS_ERR_IO;
    }

    memcpy(inode, buffer + offset_in_block, sizeof(Inode));
    return VFS_SUCCESS;
}

static int write_inode(uint32_t inode_num, const Inode *inode) {
    if (inode_num >= g_sb.total_inodes || !inode) return VFS_ERR_INVALID_PATH;

    uint32_t block_idx = g_sb.inode_table_start + (inode_num / FS_INODES_PER_BLOCK);
    uint32_t offset_in_block = (inode_num % FS_INODES_PER_BLOCK) * FS_INODE_SIZE;

    uint8_t buffer[FS_BLOCK_SIZE];
    if (disk_read_block(block_idx, buffer) != DISK_SUCCESS) {
        return VFS_ERR_IO;
    }

    memcpy(buffer + offset_in_block, inode, sizeof(Inode));
    if (disk_write_block(block_idx, buffer) != DISK_SUCCESS) {
        return VFS_ERR_IO;
    }

    return VFS_SUCCESS;
}

/* Allocate a free data block, returns physical block number or FS_INVALID_BLOCK */
static uint32_t alloc_data_block(void) {
    int32_t free_bit = bitmap_find_first_free(g_data_bitmap, g_sb.data_blocks_count);
    if (free_bit < 0 || g_sb.free_blocks_count == 0) {
        return FS_INVALID_BLOCK;
    }

    bitmap_set(g_data_bitmap, (uint32_t)free_bit);
    g_sb.free_blocks_count--;

    uint32_t phys_block = g_sb.data_blocks_start + (uint32_t)free_bit;

    /* Zero out the allocated block */
    uint8_t zero_buf[FS_BLOCK_SIZE];
    memset(zero_buf, 0, sizeof(zero_buf));
    disk_write_block(phys_block, zero_buf);

    sync_data_bitmap();
    sync_superblock();
    return phys_block;
}

/* Free an allocated data block */
static void free_data_block(uint32_t phys_block) {
    if (phys_block < g_sb.data_blocks_start || 
        phys_block >= g_sb.data_blocks_start + g_sb.data_blocks_count) {
        return;
    }

    uint32_t bit = phys_block - g_sb.data_blocks_start;
    if (bitmap_get(g_data_bitmap, bit)) {
        bitmap_clear(g_data_bitmap, bit);
        g_sb.free_blocks_count++;
        sync_data_bitmap();
        sync_superblock();
    }
}

/* Allocate a free inode, returns inode number or FS_INVALID_INODE */
static uint32_t alloc_inode(uint8_t type, uint16_t permissions) {
    int32_t free_bit = bitmap_find_first_free(g_inode_bitmap, g_sb.total_inodes);
    if (free_bit < 0 || g_sb.free_inodes_count == 0) {
        return FS_INVALID_INODE;
    }

    uint32_t inode_num = (uint32_t)free_bit;
    bitmap_set(g_inode_bitmap, inode_num);
    g_sb.free_inodes_count--;

    Inode inode;
    memset(&inode, 0, sizeof(Inode));
    inode.inode_id = inode_num;
    inode.type = type;
    inode.permissions = permissions;
    inode.size = 0;
    inode.blocks_count = 0;
    for (int i = 0; i < FS_DIRECT_BLOCKS; i++) {
        inode.direct_blocks[i] = FS_INVALID_BLOCK;
    }
    inode.indirect_block = FS_INVALID_BLOCK;
    inode.created_at = (uint32_t)time(NULL);
    inode.modified_at = inode.created_at;

    write_inode(inode_num, &inode);
    sync_inode_bitmap();
    sync_superblock();

    return inode_num;
}

/* Free an inode and all of its associated data blocks */
static void free_inode(uint32_t inode_num) {
    if (inode_num >= g_sb.total_inodes) return;

    Inode inode;
    if (read_inode(inode_num, &inode) != VFS_SUCCESS) return;

    /* Free all direct data blocks */
    for (int i = 0; i < FS_DIRECT_BLOCKS; i++) {
        if (inode.direct_blocks[i] != FS_INVALID_BLOCK) {
            free_data_block(inode.direct_blocks[i]);
            inode.direct_blocks[i] = FS_INVALID_BLOCK;
        }
    }

    /* Free single indirect blocks */
    if (inode.indirect_block != FS_INVALID_BLOCK) {
        uint32_t indirect_ptrs[FS_PTRS_PER_BLOCK];
        if (disk_read_block(inode.indirect_block, indirect_ptrs) == DISK_SUCCESS) {
            for (uint32_t i = 0; i < FS_PTRS_PER_BLOCK; i++) {
                if (indirect_ptrs[i] != FS_INVALID_BLOCK) {
                    free_data_block(indirect_ptrs[i]);
                }
            }
        }
        free_data_block(inode.indirect_block);
        inode.indirect_block = FS_INVALID_BLOCK;
    }

    memset(&inode, 0, sizeof(Inode));
    inode.type = FS_TYPE_FREE;
    write_inode(inode_num, &inode);

    bitmap_clear(g_inode_bitmap, inode_num);
    g_sb.free_inodes_count++;
    sync_inode_bitmap();
    sync_superblock();
}

/**
 * @brief Get physical disk block for logical file block index.
 * If allocate is 1, allocates new physical block when missing.
 */
static uint32_t inode_get_block(Inode *inode, uint32_t logical_block, int allocate) {
    if (logical_block < FS_DIRECT_BLOCKS) {
        if (inode->direct_blocks[logical_block] != FS_INVALID_BLOCK) {
            return inode->direct_blocks[logical_block];
        }
        if (!allocate) return FS_INVALID_BLOCK;

        uint32_t new_blk = alloc_data_block();
        if (new_blk == FS_INVALID_BLOCK) return FS_INVALID_BLOCK;

        inode->direct_blocks[logical_block] = new_blk;
        inode->blocks_count++;
        return new_blk;
    }

    /* Indirect block logic */
    uint32_t indirect_idx = logical_block - FS_DIRECT_BLOCKS;
    if (indirect_idx >= FS_PTRS_PER_BLOCK) {
        return FS_INVALID_BLOCK; /* File exceeds max size (~68 KB) */
    }

    if (inode->indirect_block == FS_INVALID_BLOCK) {
        if (!allocate) return FS_INVALID_BLOCK;

        uint32_t ind_blk = alloc_data_block();
        if (ind_blk == FS_INVALID_BLOCK) return FS_INVALID_BLOCK;

        inode->indirect_block = ind_blk;
        inode->blocks_count++;

        uint32_t ptrs[FS_PTRS_PER_BLOCK];
        for (uint32_t i = 0; i < FS_PTRS_PER_BLOCK; i++) {
            ptrs[i] = FS_INVALID_BLOCK;
        }
        disk_write_block(ind_blk, ptrs);
    }

    uint32_t ptrs[FS_PTRS_PER_BLOCK];
    if (disk_read_block(inode->indirect_block, ptrs) != DISK_SUCCESS) {
        return FS_INVALID_BLOCK;
    }

    if (ptrs[indirect_idx] != FS_INVALID_BLOCK) {
        return ptrs[indirect_idx];
    }

    if (!allocate) return FS_INVALID_BLOCK;

    uint32_t new_blk = alloc_data_block();
    if (new_blk == FS_INVALID_BLOCK) return FS_INVALID_BLOCK;

    ptrs[indirect_idx] = new_blk;
    inode->blocks_count++;
    disk_write_block(inode->indirect_block, ptrs);

    return new_blk;
}

/* ========================================================================= */
/*                          DIRECTORY HELPERS                                */
/* ========================================================================= */

/**
 * @brief Search directory for an entry with a specific name.
 * @return target inode number or FS_INVALID_INODE if not found.
 */
static uint32_t dir_find_entry(const Inode *dir_inode, const char *name) {
    if (dir_inode->type != FS_TYPE_DIR) return FS_INVALID_INODE;

    uint32_t total_entries = dir_inode->size / sizeof(DirectoryEntry);
    uint32_t entries_checked = 0;

    for (uint32_t blk_idx = 0; entries_checked < total_entries; blk_idx++) {
        uint32_t phys_blk = (blk_idx < FS_DIRECT_BLOCKS) ? 
                            dir_inode->direct_blocks[blk_idx] : FS_INVALID_BLOCK;
        if (phys_blk == FS_INVALID_BLOCK) break;

        DirectoryEntry entries[FS_DIRENTS_PER_BLOCK];
        if (disk_read_block(phys_blk, entries) != DISK_SUCCESS) break;

        for (uint32_t i = 0; i < FS_DIRENTS_PER_BLOCK && entries_checked < total_entries; i++) {
            if (entries[i].inode_num != FS_INVALID_INODE) {
                if (strcmp(entries[i].name, name) == 0) {
                    return entries[i].inode_num;
                }
            }
            entries_checked++;
        }
    }
    return FS_INVALID_INODE;
}

/**
 * @brief Add a directory entry into parent directory.
 */
static int dir_add_entry(uint32_t dir_inode_num, Inode *dir_inode, const char *name, uint32_t target_inode_num) {
    if (strlen(name) > FS_MAX_FILENAME) return VFS_ERR_NAME_TOO_LONG;
    if (dir_find_entry(dir_inode, name) != FS_INVALID_INODE) return VFS_ERR_EXISTS;

    /* Scan existing blocks for an unused slot (FS_INVALID_INODE) */
    uint32_t total_blocks = (dir_inode->size + FS_BLOCK_SIZE - 1) / FS_BLOCK_SIZE;
    for (uint32_t b = 0; b < total_blocks; b++) {
        uint32_t phys_block = inode_get_block(dir_inode, b, 0);
        if (phys_block == FS_INVALID_BLOCK) continue;

        DirectoryEntry entries[FS_DIRENTS_PER_BLOCK];
        if (disk_read_block(phys_block, entries) != DISK_SUCCESS) return VFS_ERR_IO;

        for (uint32_t i = 0; i < FS_DIRENTS_PER_BLOCK; i++) {
            if (entries[i].inode_num == FS_INVALID_INODE) {
                entries[i].inode_num = target_inode_num;
                strncpy(entries[i].name, name, FS_MAX_FILENAME);
                entries[i].name[FS_MAX_FILENAME] = '\0';
                disk_write_block(phys_block, entries);

                dir_inode->modified_at = (uint32_t)time(NULL);
                write_inode(dir_inode_num, dir_inode);
                return VFS_SUCCESS;
            }
        }
    }

    /* No free slot in existing blocks; allocate new block */
    uint32_t new_logical_blk = total_blocks;
    uint32_t new_phys_blk = inode_get_block(dir_inode, new_logical_blk, 1);
    if (new_phys_blk == FS_INVALID_BLOCK) return VFS_ERR_NO_SPACE;

    DirectoryEntry entries[FS_DIRENTS_PER_BLOCK];
    for (uint32_t i = 0; i < FS_DIRENTS_PER_BLOCK; i++) {
        entries[i].inode_num = FS_INVALID_INODE;
        memset(entries[i].name, 0, sizeof(entries[i].name));
    }

    entries[0].inode_num = target_inode_num;
    strncpy(entries[0].name, name, FS_MAX_FILENAME);
    entries[0].name[FS_MAX_FILENAME] = '\0';
    disk_write_block(new_phys_blk, entries);

    dir_inode->size += FS_BLOCK_SIZE;
    dir_inode->modified_at = (uint32_t)time(NULL);
    write_inode(dir_inode_num, dir_inode);

    return VFS_SUCCESS;
}

/**
 * @brief Remove a directory entry from parent directory.
 */
static int dir_remove_entry(uint32_t dir_inode_num, Inode *dir_inode, const char *name) {
    uint32_t total_blocks = (dir_inode->size + FS_BLOCK_SIZE - 1) / FS_BLOCK_SIZE;

    for (uint32_t b = 0; b < total_blocks; b++) {
        uint32_t phys_block = inode_get_block(dir_inode, b, 0);
        if (phys_block == FS_INVALID_BLOCK) continue;

        DirectoryEntry entries[FS_DIRENTS_PER_BLOCK];
        if (disk_read_block(phys_block, entries) != DISK_SUCCESS) return VFS_ERR_IO;

        for (uint32_t i = 0; i < FS_DIRENTS_PER_BLOCK; i++) {
            if (entries[i].inode_num != FS_INVALID_INODE && strcmp(entries[i].name, name) == 0) {
                entries[i].inode_num = FS_INVALID_INODE;
                memset(entries[i].name, 0, sizeof(entries[i].name));
                disk_write_block(phys_block, entries);

                dir_inode->modified_at = (uint32_t)time(NULL);
                write_inode(dir_inode_num, dir_inode);
                return VFS_SUCCESS;
            }
        }
    }

    return VFS_ERR_NOT_FOUND;
}

/**
 * @brief Check if directory is empty (contains only '.' and '..').
 */
static int dir_is_empty(const Inode *dir_inode) {
    uint32_t total_blocks = (dir_inode->size + FS_BLOCK_SIZE - 1) / FS_BLOCK_SIZE;

    for (uint32_t b = 0; b < total_blocks; b++) {
        uint32_t phys_block = (b < FS_DIRECT_BLOCKS) ? dir_inode->direct_blocks[b] : FS_INVALID_BLOCK;
        if (phys_block == FS_INVALID_BLOCK) continue;

        DirectoryEntry entries[FS_DIRENTS_PER_BLOCK];
        if (disk_read_block(phys_block, entries) != DISK_SUCCESS) return 0;

        for (uint32_t i = 0; i < FS_DIRENTS_PER_BLOCK; i++) {
            if (entries[i].inode_num != FS_INVALID_INODE) {
                if (strcmp(entries[i].name, ".") != 0 && strcmp(entries[i].name, "..") != 0) {
                    return 0; /* Found a real entry, not empty */
                }
            }
        }
    }
    return 1;
}

/* ========================================================================= */
/*                          PATH RESOLUTION                                  */
/* ========================================================================= */

int vfs_resolve_path(const char *path, uint32_t *out_inode, uint32_t *out_parent_inode, char *out_basename) {
    if (!g_mounted) return VFS_ERR_NOT_MOUNTED;
    if (!path || strlen(path) == 0) return VFS_ERR_INVALID_PATH;

    char path_buf[VFS_MAX_PATH];
    strncpy(path_buf, path, sizeof(path_buf) - 1);
    path_buf[sizeof(path_buf) - 1] = '\0';

    /* Remove trailing slashes (except if path is "/") */
    size_t len = strlen(path_buf);
    while (len > 1 && path_buf[len - 1] == '/') {
        path_buf[len - 1] = '\0';
        len--;
    }

    uint32_t current_inode = (path_buf[0] == '/') ? FS_ROOT_INODE : g_cwd_inode;
    uint32_t parent_inode = current_inode;

    /* Handle root path "/" specifically */
    if (strcmp(path_buf, "/") == 0) {
        if (out_inode) *out_inode = FS_ROOT_INODE;
        if (out_parent_inode) *out_parent_inode = FS_ROOT_INODE;
        if (out_basename) strcpy(out_basename, "/");
        return VFS_SUCCESS;
    }

    char *token = strtok(path_buf, "/");
    char last_token[FS_MAX_FILENAME + 1] = "";

    while (token != NULL) {
        if (strlen(token) > FS_MAX_FILENAME) {
            return VFS_ERR_NAME_TOO_LONG;
        }

        strncpy(last_token, token, FS_MAX_FILENAME);
        last_token[FS_MAX_FILENAME] = '\0';

        char *next_token = strtok(NULL, "/");

        Inode dir_in;
        if (read_inode(current_inode, &dir_in) != VFS_SUCCESS) {
            return VFS_ERR_IO;
        }

        if (dir_in.type != FS_TYPE_DIR) {
            return VFS_ERR_NOT_DIR;
        }

        parent_inode = current_inode;
        uint32_t next_inode = dir_find_entry(&dir_in, token);

        if (next_token == NULL) {
            /* Last component */
            if (out_parent_inode) *out_parent_inode = parent_inode;
            if (out_basename) strcpy(out_basename, last_token);

            if (next_inode != FS_INVALID_INODE) {
                if (out_inode) *out_inode = next_inode;
                return VFS_SUCCESS;
            } else {
                if (out_inode) *out_inode = FS_INVALID_INODE;
                return VFS_ERR_NOT_FOUND;
            }
        }

        /* Intermediate directory */
        if (next_inode == FS_INVALID_INODE) {
            return VFS_ERR_NOT_FOUND;
        }

        current_inode = next_inode;
        token = next_token;
    }

    return VFS_ERR_INVALID_PATH;
}

/* ========================================================================= */
/*                   FORMAT, MOUNT & SUPERBLOCK APIS                         */
/* ========================================================================= */

int vfs_format(const char *disk_path, uint32_t num_blocks) {
    if (g_mounted) {
        vfs_unmount();
    }

    if (num_blocks < 64) num_blocks = DISK_DEFAULT_BLOCKS;

    if (disk_create(disk_path, num_blocks) != DISK_SUCCESS) {
        return VFS_ERR_IO;
    }

    if (disk_open(disk_path) != DISK_SUCCESS) {
        return VFS_ERR_IO;
    }

    Superblock sb;
    memset(&sb, 0, sizeof(Superblock));
    sb.magic = FS_MAGIC;
    sb.block_size = FS_BLOCK_SIZE;
    sb.total_blocks = num_blocks;
    sb.total_inodes = FS_MAX_INODES;
    sb.free_inodes_count = FS_MAX_INODES;

    sb.inode_bitmap_block = 1;
    sb.data_bitmap_block = 2;
    sb.inode_table_start = 3;
    sb.inode_table_blocks = (FS_MAX_INODES * FS_INODE_SIZE + FS_BLOCK_SIZE - 1) / FS_BLOCK_SIZE; /* 16 */
    sb.data_blocks_start = sb.inode_table_start + sb.inode_table_blocks; /* Block 19 */
    sb.data_blocks_count = num_blocks - sb.data_blocks_start;
    sb.free_blocks_count = sb.data_blocks_count;
    sb.root_inode = FS_ROOT_INODE;

    /* Write Superblock */
    disk_write_block(0, &sb);

    /* Zero out bitmaps */
    uint8_t zero_buf[FS_BLOCK_SIZE];
    memset(zero_buf, 0, sizeof(zero_buf));
    disk_write_block(sb.inode_bitmap_block, zero_buf);
    disk_write_block(sb.data_bitmap_block, zero_buf);

    /* Zero out Inode Table */
    for (uint32_t i = 0; i < sb.inode_table_blocks; i++) {
        disk_write_block(sb.inode_table_start + i, zero_buf);
    }

    disk_close();
    return VFS_SUCCESS;
}

int vfs_mount(const char *disk_path) {
    if (g_mounted) {
        vfs_unmount();
    }

    if (disk_open(disk_path) != DISK_SUCCESS) {
        return VFS_ERR_IO;
    }

    if (disk_read_block(0, &g_sb) != DISK_SUCCESS) {
        disk_close();
        return VFS_ERR_IO;
    }

    if (g_sb.magic != FS_MAGIC) {
        disk_close();
        return VFS_ERR_IO; /* Invalid filesystem */
    }

    /* Load bitmaps into memory */
    disk_read_block(g_sb.inode_bitmap_block, g_inode_bitmap);
    disk_read_block(g_sb.data_bitmap_block, g_data_bitmap);

    g_mounted = 1;
    g_cwd_inode = FS_ROOT_INODE;
    strcpy(g_cwd_path, "/");

    /* Ensure Root directory exists (Inode 0) */
    if (bitmap_get(g_inode_bitmap, FS_ROOT_INODE) == 0) {
        uint32_t root = alloc_inode(FS_TYPE_DIR, FS_PERM_DEFAULT_DIR);
        Inode root_in;
        read_inode(root, &root_in);

        /* Initialize root directory with '.' and '..' */
        uint32_t phys_block = inode_get_block(&root_in, 0, 1);
        DirectoryEntry entries[FS_DIRENTS_PER_BLOCK];
        for (int i = 0; i < FS_DIRENTS_PER_BLOCK; i++) {
            entries[i].inode_num = FS_INVALID_INODE;
            memset(entries[i].name, 0, sizeof(entries[i].name));
        }

        entries[0].inode_num = FS_ROOT_INODE;
        strcpy(entries[0].name, ".");
        entries[1].inode_num = FS_ROOT_INODE;
        strcpy(entries[1].name, "..");
        disk_write_block(phys_block, entries);

        root_in.size = FS_BLOCK_SIZE;
        write_inode(root, &root_in);
    }

    return VFS_SUCCESS;
}

int vfs_unmount(void) {
    if (!g_mounted) return VFS_SUCCESS;

    sync_superblock();
    sync_inode_bitmap();
    sync_data_bitmap();

    disk_close();
    g_mounted = 0;
    g_cwd_inode = FS_ROOT_INODE;
    strcpy(g_cwd_path, "/");
    return VFS_SUCCESS;
}

int vfs_is_mounted(void) {
    return g_mounted;
}

const Superblock* vfs_get_superblock(void) {
    if (!g_mounted) return NULL;
    return &g_sb;
}

/* ========================================================================= */
/*                          FILE MANAGEMENT                                  */
/* ========================================================================= */

int vfs_create(const char *path) {
    if (!g_mounted) return VFS_ERR_NOT_MOUNTED;

    uint32_t existing_inode = FS_INVALID_INODE;
    uint32_t parent_inode = FS_INVALID_INODE;
    char filename[FS_MAX_FILENAME + 1] = "";

    int res = vfs_resolve_path(path, &existing_inode, &parent_inode, filename);
    if (res == VFS_SUCCESS) {
        return VFS_ERR_EXISTS;
    }
    if (res != VFS_ERR_NOT_FOUND) {
        return res;
    }

    Inode parent_in;
    if (read_inode(parent_inode, &parent_in) != VFS_SUCCESS) {
        return VFS_ERR_IO;
    }

    uint32_t new_inode = alloc_inode(FS_TYPE_FILE, FS_PERM_DEFAULT_FILE);
    if (new_inode == FS_INVALID_INODE) {
        return VFS_ERR_NO_INODES;
    }

    res = dir_add_entry(parent_inode, &parent_in, filename, new_inode);
    if (res != VFS_SUCCESS) {
        free_inode(new_inode);
        return res;
    }

    return VFS_SUCCESS;
}

int vfs_write(const char *path, const void *data, uint32_t size, uint32_t offset) {
    if (!g_mounted) return VFS_ERR_NOT_MOUNTED;
    if (!data && size > 0) return VFS_ERR_INVALID_PATH;

    uint32_t file_inode_num = FS_INVALID_INODE;
    int res = vfs_resolve_path(path, &file_inode_num, NULL, NULL);
    if (res != VFS_SUCCESS) return res;

    Inode file_in;
    if (read_inode(file_inode_num, &file_in) != VFS_SUCCESS) return VFS_ERR_IO;
    if (file_in.type != FS_TYPE_FILE) return VFS_ERR_IS_DIR;

    if (offset + size > FS_MAX_FILE_SIZE) {
        return VFS_ERR_FILE_TOO_LARGE;
    }

    const uint8_t *src = (const uint8_t *)data;
    uint32_t bytes_written = 0;

    while (bytes_written < size) {
        uint32_t current_pos = offset + bytes_written;
        uint32_t logical_block = current_pos / FS_BLOCK_SIZE;
        uint32_t block_offset = current_pos % FS_BLOCK_SIZE;

        uint32_t chunk_size = FS_BLOCK_SIZE - block_offset;
        if (chunk_size > (size - bytes_written)) {
            chunk_size = size - bytes_written;
        }

        uint32_t phys_block = inode_get_block(&file_in, logical_block, 1);
        if (phys_block == FS_INVALID_BLOCK) {
            /* Out of disk space */
            break;
        }

        uint8_t buffer[FS_BLOCK_SIZE];
        if (block_offset > 0 || chunk_size < FS_BLOCK_SIZE) {
            disk_read_block(phys_block, buffer);
        }

        memcpy(buffer + block_offset, src + bytes_written, chunk_size);
        disk_write_block(phys_block, buffer);

        bytes_written += chunk_size;
    }

    if (offset + bytes_written > file_in.size) {
        file_in.size = offset + bytes_written;
    }
    file_in.modified_at = (uint32_t)time(NULL);
    write_inode(file_inode_num, &file_in);

    return (bytes_written > 0 || size == 0) ? (int)bytes_written : VFS_ERR_NO_SPACE;
}

int vfs_append(const char *path, const void *data, uint32_t size) {
    Inode file_in;
    uint32_t file_inode = FS_INVALID_INODE;
    int res = vfs_resolve_path(path, &file_inode, NULL, NULL);
    if (res != VFS_SUCCESS) return res;

    read_inode(file_inode, &file_in);
    return vfs_write(path, data, size, file_in.size);
}

int vfs_read(const char *path, void *buffer, uint32_t size, uint32_t offset, uint32_t *bytes_read) {
    if (!g_mounted) return VFS_ERR_NOT_MOUNTED;
    if (!buffer) return VFS_ERR_INVALID_PATH;

    uint32_t file_inode_num = FS_INVALID_INODE;
    int res = vfs_resolve_path(path, &file_inode_num, NULL, NULL);
    if (res != VFS_SUCCESS) return res;

    Inode file_in;
    if (read_inode(file_inode_num, &file_in) != VFS_SUCCESS) return VFS_ERR_IO;
    if (file_in.type != FS_TYPE_FILE) return VFS_ERR_IS_DIR;

    if (offset >= file_in.size) {
        if (bytes_read) *bytes_read = 0;
        return VFS_SUCCESS;
    }

    uint32_t available = file_in.size - offset;
    uint32_t to_read = (size < available) ? size : available;
    uint8_t *dest = (uint8_t *)buffer;
    uint32_t total_read = 0;

    while (total_read < to_read) {
        uint32_t current_pos = offset + total_read;
        uint32_t logical_block = current_pos / FS_BLOCK_SIZE;
        uint32_t block_offset = current_pos % FS_BLOCK_SIZE;

        uint32_t chunk_size = FS_BLOCK_SIZE - block_offset;
        if (chunk_size > (to_read - total_read)) {
            chunk_size = to_read - total_read;
        }

        uint32_t phys_block = inode_get_block(&file_in, logical_block, 0);
        if (phys_block == FS_INVALID_BLOCK) {
            memset(dest + total_read, 0, chunk_size);
        } else {
            uint8_t block_buf[FS_BLOCK_SIZE];
            disk_read_block(phys_block, block_buf);
            memcpy(dest + total_read, block_buf + block_offset, chunk_size);
        }

        total_read += chunk_size;
    }

    if (bytes_read) *bytes_read = total_read;
    return VFS_SUCCESS;
}

int vfs_delete(const char *path) {
    if (!g_mounted) return VFS_ERR_NOT_MOUNTED;

    uint32_t target_inode = FS_INVALID_INODE;
    uint32_t parent_inode = FS_INVALID_INODE;
    char filename[FS_MAX_FILENAME + 1] = "";

    int res = vfs_resolve_path(path, &target_inode, &parent_inode, filename);
    if (res != VFS_SUCCESS) return res;

    Inode target_in;
    if (read_inode(target_inode, &target_in) != VFS_SUCCESS) return VFS_ERR_IO;
    if (target_in.type != FS_TYPE_FILE) return VFS_ERR_IS_DIR;

    Inode parent_in;
    if (read_inode(parent_inode, &parent_in) != VFS_SUCCESS) return VFS_ERR_IO;

    dir_remove_entry(parent_inode, &parent_in, filename);
    free_inode(target_inode);

    return VFS_SUCCESS;
}

int vfs_stat(const char *path, Inode *out_inode) {
    if (!g_mounted) return VFS_ERR_NOT_MOUNTED;

    uint32_t inode_num = FS_INVALID_INODE;
    int res = vfs_resolve_path(path, &inode_num, NULL, NULL);
    if (res != VFS_SUCCESS) return res;

    return read_inode(inode_num, out_inode);
}

int vfs_copy(const char *src_path, const char *dest_path) {
    Inode src_in;
    int res = vfs_stat(src_path, &src_in);
    if (res != VFS_SUCCESS) return res;
    if (src_in.type != FS_TYPE_FILE) return VFS_ERR_IS_DIR;

    res = vfs_create(dest_path);
    if (res != VFS_SUCCESS && res != VFS_ERR_EXISTS) return res;

    uint8_t buf[FS_BLOCK_SIZE];
    uint32_t offset = 0;
    while (offset < src_in.size) {
        uint32_t read_bytes = 0;
        vfs_read(src_path, buf, sizeof(buf), offset, &read_bytes);
        if (read_bytes == 0) break;
        vfs_write(dest_path, buf, read_bytes, offset);
        offset += read_bytes;
    }

    return VFS_SUCCESS;
}

int vfs_move(const char *src_path, const char *dest_path) {
    int res = vfs_copy(src_path, dest_path);
    if (res != VFS_SUCCESS) return res;
    return vfs_delete(src_path);
}

/* ========================================================================= */
/*                        DIRECTORY STRUCTURE                                */
/* ========================================================================= */

int vfs_mkdir(const char *path) {
    if (!g_mounted) return VFS_ERR_NOT_MOUNTED;

    uint32_t existing_inode = FS_INVALID_INODE;
    uint32_t parent_inode = FS_INVALID_INODE;
    char dirname[FS_MAX_FILENAME + 1] = "";

    int res = vfs_resolve_path(path, &existing_inode, &parent_inode, dirname);
    if (res == VFS_SUCCESS) return VFS_ERR_EXISTS;
    if (res != VFS_ERR_NOT_FOUND) return res;

    Inode parent_in;
    if (read_inode(parent_inode, &parent_in) != VFS_SUCCESS) return VFS_ERR_IO;

    uint32_t new_dir_inode = alloc_inode(FS_TYPE_DIR, FS_PERM_DEFAULT_DIR);
    if (new_dir_inode == FS_INVALID_INODE) return VFS_ERR_NO_INODES;

    Inode new_in;
    read_inode(new_dir_inode, &new_in);

    /* Allocate block for directory entries '.' and '..' */
    uint32_t phys_block = inode_get_block(&new_in, 0, 1);
    if (phys_block == FS_INVALID_BLOCK) {
        free_inode(new_dir_inode);
        return VFS_ERR_NO_SPACE;
    }

    DirectoryEntry entries[FS_DIRENTS_PER_BLOCK];
    for (int i = 0; i < FS_DIRENTS_PER_BLOCK; i++) {
        entries[i].inode_num = FS_INVALID_INODE;
        memset(entries[i].name, 0, sizeof(entries[i].name));
    }

    entries[0].inode_num = new_dir_inode;
    strcpy(entries[0].name, ".");
    entries[1].inode_num = parent_inode;
    strcpy(entries[1].name, "..");
    disk_write_block(phys_block, entries);

    new_in.size = FS_BLOCK_SIZE;
    write_inode(new_dir_inode, &new_in);

    res = dir_add_entry(parent_inode, &parent_in, dirname, new_dir_inode);
    if (res != VFS_SUCCESS) {
        free_inode(new_dir_inode);
        return res;
    }

    return VFS_SUCCESS;
}

int vfs_rmdir(const char *path) {
    if (!g_mounted) return VFS_ERR_NOT_MOUNTED;

    uint32_t dir_inode_num = FS_INVALID_INODE;
    uint32_t parent_inode = FS_INVALID_INODE;
    char dirname[FS_MAX_FILENAME + 1] = "";

    int res = vfs_resolve_path(path, &dir_inode_num, &parent_inode, dirname);
    if (res != VFS_SUCCESS) return res;

    if (dir_inode_num == FS_ROOT_INODE) {
        return VFS_ERR_INVALID_PATH; /* Cannot delete root */
    }

    if (dir_inode_num == g_cwd_inode) {
        return VFS_ERR_INVALID_PATH; /* Cannot delete current directory */
    }

    Inode dir_in;
    if (read_inode(dir_inode_num, &dir_in) != VFS_SUCCESS) return VFS_ERR_IO;
    if (dir_in.type != FS_TYPE_DIR) return VFS_ERR_NOT_DIR;

    if (!dir_is_empty(&dir_in)) {
        return VFS_ERR_DIR_NOT_EMPTY;
    }

    Inode parent_in;
    read_inode(parent_inode, &parent_in);

    dir_remove_entry(parent_inode, &parent_in, dirname);
    free_inode(dir_inode_num);

    return VFS_SUCCESS;
}

int vfs_rm_recursive(const char *path) {
    uint32_t target_inode = FS_INVALID_INODE;
    int res = vfs_resolve_path(path, &target_inode, NULL, NULL);
    if (res != VFS_SUCCESS) return res;

    Inode in;
    read_inode(target_inode, &in);
    if (in.type == FS_TYPE_FILE) {
        return vfs_delete(path);
    }

    /* Iterate through directory children recursively */
    uint32_t total_blocks = (in.size + FS_BLOCK_SIZE - 1) / FS_BLOCK_SIZE;
    for (uint32_t b = 0; b < total_blocks; b++) {
        uint32_t phys_block = (b < FS_DIRECT_BLOCKS) ? in.direct_blocks[b] : FS_INVALID_BLOCK;
        if (phys_block == FS_INVALID_BLOCK) continue;

        DirectoryEntry entries[FS_DIRENTS_PER_BLOCK];
        disk_read_block(phys_block, entries);

        for (uint32_t i = 0; i < FS_DIRENTS_PER_BLOCK; i++) {
            if (entries[i].inode_num != FS_INVALID_INODE) {
                if (strcmp(entries[i].name, ".") != 0 && strcmp(entries[i].name, "..") != 0) {
                    char child_path[VFS_MAX_PATH];
                    snprintf(child_path, sizeof(child_path), "%s/%s", path, entries[i].name);
                    vfs_rm_recursive(child_path);
                }
            }
        }
    }

    return vfs_rmdir(path);
}

int vfs_list(const char *path, int detailed) {
    if (!g_mounted) return VFS_ERR_NOT_MOUNTED;

    const char *target = (path && strlen(path) > 0) ? path : g_cwd_path;
    uint32_t dir_inode_num = FS_INVALID_INODE;
    int res = vfs_resolve_path(target, &dir_inode_num, NULL, NULL);
    if (res != VFS_SUCCESS) return res;

    Inode dir_in;
    read_inode(dir_inode_num, &dir_in);
    if (dir_in.type != FS_TYPE_DIR) return VFS_ERR_NOT_DIR;

    printf("\nDirectory listing for: %s\n", target);
    if (detailed) {
        printf("%-5s %-10s %-8s %-6s %-20s %s\n",
               "Inode", "Type/Perm", "Size(B)", "Blocks", "Modified", "Name");
        printf("----------------------------------------------------------------------\n");
    }

    uint32_t total_blocks = (dir_in.size + FS_BLOCK_SIZE - 1) / FS_BLOCK_SIZE;
    uint32_t count = 0;

    for (uint32_t b = 0; b < total_blocks; b++) {
        uint32_t phys_block = (b < FS_DIRECT_BLOCKS) ? dir_in.direct_blocks[b] : FS_INVALID_BLOCK;
        if (phys_block == FS_INVALID_BLOCK) continue;

        DirectoryEntry entries[FS_DIRENTS_PER_BLOCK];
        if (disk_read_block(phys_block, entries) != DISK_SUCCESS) break;

        for (uint32_t i = 0; i < FS_DIRENTS_PER_BLOCK; i++) {
            if (entries[i].inode_num != FS_INVALID_INODE) {
                count++;
                Inode entry_in;
                read_inode(entries[i].inode_num, &entry_in);

                if (detailed) {
                    char type_char = (entry_in.type == FS_TYPE_DIR) ? 'd' : '-';
                    char perm_str[16];
                    snprintf(perm_str, sizeof(perm_str), "%crw-r--r--", type_char);
                    if (entry_in.type == FS_TYPE_DIR) perm_str[3] = 'x';

                    time_t mod_time = (time_t)entry_in.modified_at;
                    struct tm *tm_info = localtime(&mod_time);
                    char time_buf[24];
                    strftime(time_buf, sizeof(time_buf), "%Y-%m-%d %H:%M", tm_info);

                    printf("%-5u %-10s %-8u %-6u %-20s %s%s\n",
                           entries[i].inode_num, perm_str, entry_in.size, entry_in.blocks_count,
                           time_buf, entries[i].name,
                           (entry_in.type == FS_TYPE_DIR) ? "/" : "");
                } else {
                    printf("  %s%s\n", entries[i].name,
                           (entry_in.type == FS_TYPE_DIR) ? "/" : "");
                }
            }
        }
    }
    printf("Total entries: %u\n\n", count);
    return VFS_SUCCESS;
}

static void tree_recursive(uint32_t dir_inode_num, const char *prefix) {
    Inode dir_in;
    if (read_inode(dir_inode_num, &dir_in) != VFS_SUCCESS) return;

    /* Collect all valid child entries first to determine last child */
    typedef struct {
        uint32_t inode_num;
        char name[FS_MAX_FILENAME + 1];
        uint8_t type;
    } ChildEntry;

    ChildEntry children[64];
    uint32_t num_children = 0;

    uint32_t total_blocks = (dir_in.size + FS_BLOCK_SIZE - 1) / FS_BLOCK_SIZE;
    for (uint32_t b = 0; b < total_blocks; b++) {
        uint32_t phys_block = (b < FS_DIRECT_BLOCKS) ? dir_in.direct_blocks[b] : FS_INVALID_BLOCK;
        if (phys_block == FS_INVALID_BLOCK) continue;

        DirectoryEntry entries[FS_DIRENTS_PER_BLOCK];
        disk_read_block(phys_block, entries);

        for (uint32_t i = 0; i < FS_DIRENTS_PER_BLOCK; i++) {
            if (entries[i].inode_num != FS_INVALID_INODE) {
                if (strcmp(entries[i].name, ".") != 0 && strcmp(entries[i].name, "..") != 0) {
                    if (num_children < 64) {
                        children[num_children].inode_num = entries[i].inode_num;
                        strncpy(children[num_children].name, entries[i].name, FS_MAX_FILENAME);
                        children[num_children].name[FS_MAX_FILENAME] = '\0';

                        Inode child_in;
                        read_inode(entries[i].inode_num, &child_in);
                        children[num_children].type = child_in.type;
                        num_children++;
                    }
                }
            }
        }
    }

    for (uint32_t i = 0; i < num_children; i++) {
        int is_last = (i == num_children - 1);
        printf("%s%s%s%s\n", prefix, is_last ? "└── " : "├── ",
               children[i].name, (children[i].type == FS_TYPE_DIR) ? "/" : "");

        if (children[i].type == FS_TYPE_DIR) {
            char next_prefix[VFS_MAX_PATH];
            snprintf(next_prefix, sizeof(next_prefix), "%s%s", prefix, is_last ? "    " : "│   ");
            tree_recursive(children[i].inode_num, next_prefix);
        }
    }
}

int vfs_tree(const char *path) {
    if (!g_mounted) return VFS_ERR_NOT_MOUNTED;

    const char *target = (path && strlen(path) > 0) ? path : g_cwd_path;
    uint32_t dir_inode_num = FS_INVALID_INODE;
    int res = vfs_resolve_path(target, &dir_inode_num, NULL, NULL);
    if (res != VFS_SUCCESS) return res;

    printf("\n%s\n", target);
    tree_recursive(dir_inode_num, "");
    printf("\n");
    return VFS_SUCCESS;
}

int vfs_change_dir(const char *path) {
    if (!g_mounted) return VFS_ERR_NOT_MOUNTED;
    if (!path || strlen(path) == 0) return VFS_SUCCESS;

    uint32_t target_inode = FS_INVALID_INODE;
    int res = vfs_resolve_path(path, &target_inode, NULL, NULL);
    if (res != VFS_SUCCESS) return res;

    Inode in;
    read_inode(target_inode, &in);
    if (in.type != FS_TYPE_DIR) return VFS_ERR_NOT_DIR;

    g_cwd_inode = target_inode;

    /* Update canonical g_cwd_path string */
    if (path[0] == '/') {
        strncpy(g_cwd_path, path, sizeof(g_cwd_path) - 1);
        g_cwd_path[sizeof(g_cwd_path) - 1] = '\0';
    } else {
        if (strcmp(path, ".") == 0) {
            /* no change */
        } else if (strcmp(path, "..") == 0) {
            char *last_slash = strrchr(g_cwd_path, '/');
            if (last_slash && last_slash != g_cwd_path) {
                *last_slash = '\0';
            } else {
                strcpy(g_cwd_path, "/");
            }
        } else {
            if (strcmp(g_cwd_path, "/") != 0) {
                strncat(g_cwd_path, "/", sizeof(g_cwd_path) - strlen(g_cwd_path) - 1);
            }
            strncat(g_cwd_path, path, sizeof(g_cwd_path) - strlen(g_cwd_path) - 1);
        }
    }

    return VFS_SUCCESS;
}

const char* vfs_get_cwd(void) {
    return g_cwd_path;
}

/* ========================================================================= */
/*                   INSPECTION, IMPORT & EXPORT                             */
/* ========================================================================= */

void vfs_df(void) {
    if (!g_mounted) {
        printf("Error: File system not mounted.\n");
        return;
    }

    uint32_t used_blocks = g_sb.data_blocks_count - g_sb.free_blocks_count;
    double block_usage_pct = (double)used_blocks / g_sb.data_blocks_count * 100.0;

    uint32_t used_inodes = g_sb.total_inodes - g_sb.free_inodes_count;
    double inode_usage_pct = (double)used_inodes / g_sb.total_inodes * 100.0;

    printf("\n=== Virtual File System Disk Usage (df) ===\n");
    printf("Block Size:               %u bytes\n", g_sb.block_size);
    printf("Total Disk Blocks:        %u (%u KB)\n", g_sb.total_blocks, (g_sb.total_blocks * g_sb.block_size) / 1024);
    printf("Data Blocks (Total/Free): %u / %u\n", g_sb.data_blocks_count, g_sb.free_blocks_count);
    printf("Data Block Utilization:   %.2f%% [%u used]\n", block_usage_pct, used_blocks);
    printf("Inodes (Total/Free/Used): %u / %u / %u (%.2f%% used)\n",
           g_sb.total_inodes, g_sb.free_inodes_count, used_inodes, inode_usage_pct);

    DiskStats stats;
    disk_get_stats(&stats);
    printf("Cumulative Disk I/O:      %llu Reads (%llu KB), %llu Writes (%llu KB)\n\n",
           (unsigned long long)stats.reads_count, (unsigned long long)stats.bytes_read / 1024,
           (unsigned long long)stats.writes_count, (unsigned long long)stats.bytes_written / 1024);
}

void vfs_visualize_blocks(void) {
    if (!g_mounted) {
        printf("Error: File system not mounted.\n");
        return;
    }

    printf("\n=== Visual Disk Block Map (First 128 Blocks) ===\n");
    printf("Legend: [S]=Superblock [B]=Bitmap [I]=InodeTable [D]=UsedData [.]=FreeData\n\n");

    uint32_t limit = (g_sb.total_blocks < 128) ? g_sb.total_blocks : 128;
    for (uint32_t i = 0; i < limit; i++) {
        if (i % 32 == 0) {
            printf("\nBlock %04u: ", i);
        }

        if (i == 0) {
            printf("S ");
        } else if (i == g_sb.inode_bitmap_block || i == g_sb.data_bitmap_block) {
            printf("B ");
        } else if (i >= g_sb.inode_table_start && i < g_sb.inode_table_start + g_sb.inode_table_blocks) {
            printf("I ");
        } else {
            uint32_t data_bit = i - g_sb.data_blocks_start;
            if (data_bit < g_sb.data_blocks_count && bitmap_get(g_data_bitmap, data_bit)) {
                printf("D ");
            } else {
                printf(". ");
            }
        }
    }
    printf("\n\n");
}

int vfs_import(const char *host_path, const char *vfs_path) {
    FILE *fp = fopen(host_path, "rb");
    if (!fp) {
        return VFS_ERR_NOT_FOUND;
    }

    fseek(fp, 0, SEEK_END);
    long file_size = ftell(fp);
    fseek(fp, 0, SEEK_SET);

    if (file_size > (long)FS_MAX_FILE_SIZE) {
        fclose(fp);
        return VFS_ERR_FILE_TOO_LARGE;
    }

    vfs_create(vfs_path);

    uint8_t buffer[FS_BLOCK_SIZE];
    size_t offset = 0;
    while (offset < (size_t)file_size) {
        size_t n = fread(buffer, 1, sizeof(buffer), fp);
        if (n == 0) break;
        vfs_write(vfs_path, buffer, (uint32_t)n, (uint32_t)offset);
        offset += n;
    }

    fclose(fp);
    return VFS_SUCCESS;
}

int vfs_export(const char *vfs_path, const char *host_path) {
    Inode in;
    int res = vfs_stat(vfs_path, &in);
    if (res != VFS_SUCCESS) return res;
    if (in.type != FS_TYPE_FILE) return VFS_ERR_IS_DIR;

    FILE *fp = fopen(host_path, "wb");
    if (!fp) return VFS_ERR_IO;

    uint8_t buffer[FS_BLOCK_SIZE];
    uint32_t offset = 0;
    while (offset < in.size) {
        uint32_t bytes_read = 0;
        vfs_read(vfs_path, buffer, sizeof(buffer), offset, &bytes_read);
        if (bytes_read == 0) break;
        fwrite(buffer, 1, bytes_read, fp);
        offset += bytes_read;
    }

    fclose(fp);
    return VFS_SUCCESS;
}

const char* vfs_strerror(int err) {
    switch (err) {
        case VFS_SUCCESS:             return "Success";
        case VFS_ERR_NOT_MOUNTED:    return "Filesystem not mounted";
        case VFS_ERR_ALREADY_MOUNTED: return "Filesystem already mounted";
        case VFS_ERR_NOT_FOUND:      return "No such file or directory";
        case VFS_ERR_EXISTS:         return "File or directory already exists";
        case VFS_ERR_NO_SPACE:       return "No space left on device";
        case VFS_ERR_NO_INODES:      return "No inodes available";
        case VFS_ERR_NOT_DIR:        return "Not a directory";
        case VFS_ERR_IS_DIR:         return "Is a directory";
        case VFS_ERR_DIR_NOT_EMPTY:  return "Directory not empty";
        case VFS_ERR_NAME_TOO_LONG:  return "File name too long";
        case VFS_ERR_INVALID_PATH:   return "Invalid path";
        case VFS_ERR_IO:             return "Disk I/O error";
        case VFS_ERR_FILE_TOO_LARGE: return "File too large (exceeds direct + indirect limit)";
        default:                     return "Unknown error";
    }
}
