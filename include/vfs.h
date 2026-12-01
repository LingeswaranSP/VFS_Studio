/**
 * @file vfs.h
 * @brief Virtual File System API - High Level File & Directory Operations
 */

#ifndef VFS_H
#define VFS_H

#include <stdint.h>
#include "fs_types.h"

/* Error Codes */
#define VFS_SUCCESS             0
#define VFS_ERR_NOT_MOUNTED    -1
#define VFS_ERR_ALREADY_MOUNTED -2
#define VFS_ERR_NOT_FOUND      -3
#define VFS_ERR_EXISTS         -4
#define VFS_ERR_NO_SPACE       -5
#define VFS_ERR_NO_INODES      -6
#define VFS_ERR_NOT_DIR        -7
#define VFS_ERR_IS_DIR         -8
#define VFS_ERR_DIR_NOT_EMPTY  -9
#define VFS_ERR_NAME_TOO_LONG  -10
#define VFS_ERR_INVALID_PATH   -11
#define VFS_ERR_IO             -12
#define VFS_ERR_FILE_TOO_LARGE -13

#define VFS_MAX_PATH           256

/**
 * @brief Format a new virtual disk file with the file system layout.
 * @param disk_path Path to the binary disk image
 * @param num_blocks Total blocks (e.g., 2048 for 1MB disk)
 * @return VFS_SUCCESS or negative error code.
 */
int vfs_format(const char *disk_path, uint32_t num_blocks);

/**
 * @brief Mount an existing formatted file system.
 */
int vfs_mount(const char *disk_path);

/**
 * @brief Unmount and sync changes to disk.
 */
int vfs_unmount(void);

/**
 * @brief Check if file system is mounted.
 */
int vfs_is_mounted(void);

/**
 * @brief Get copy of current Superblock.
 */
const Superblock* vfs_get_superblock(void);

/* ========================================================================= */
/*                          FILE MANAGEMENT                                  */
/* ========================================================================= */

/**
 * @brief Create a new empty regular file.
 * @param path Absolute or relative path to the new file
 * @return VFS_SUCCESS or negative error code.
 */
int vfs_create(const char *path);

/**
 * @brief Write data to an existing file at a specified offset.
 * Automatically allocates direct and indirect blocks as the file expands.
 * @param path Path to file
 * @param data Data buffer to write
 * @param size Number of bytes to write
 * @param offset Starting byte offset
 * @return Bytes written on success, or negative error code.
 */
int vfs_write(const char *path, const void *data, uint32_t size, uint32_t offset);

/**
 * @brief Append data to the end of an existing file.
 */
int vfs_append(const char *path, const void *data, uint32_t size);

/**
 * @brief Read data from a file starting at offset.
 * @param path Path to file
 * @param buffer Output buffer
 * @param size Max bytes to read
 * @param offset Starting byte offset
 * @param bytes_read Pointer to store actual number of bytes read
 * @return VFS_SUCCESS or negative error code.
 */
int vfs_read(const char *path, void *buffer, uint32_t size, uint32_t offset, uint32_t *bytes_read);

/**
 * @brief Delete (unlink) a regular file and reclaim its data blocks.
 */
int vfs_delete(const char *path);

/**
 * @brief Get metadata for a file or directory.
 */
int vfs_stat(const char *path, Inode *out_inode);

/**
 * @brief Copy a file within the VFS.
 */
int vfs_copy(const char *src_path, const char *dest_path);

/**
 * @brief Move/rename a file or directory.
 */
int vfs_move(const char *src_path, const char *dest_path);

/* ========================================================================= */
/*                        DIRECTORY STRUCTURE                                */
/* ========================================================================= */

/**
 * @brief Create a new directory.
 */
int vfs_mkdir(const char *path);

/**
 * @brief Remove an empty directory.
 */
int vfs_rmdir(const char *path);

/**
 * @brief Recursively remove a file or directory tree.
 */
int vfs_rm_recursive(const char *path);

/**
 * @brief List contents of a directory.
 * @param path Directory path (NULL or "" for current directory)
 * @param detailed 1 for long listing (permissions, size, blocks, time), 0 for simple
 */
int vfs_list(const char *path, int detailed);

/**
 * @brief Recursively print the directory tree structure.
 */
int vfs_tree(const char *path);

/**
 * @brief Change current working directory.
 */
int vfs_change_dir(const char *path);

/**
 * @brief Get current working directory path string.
 */
const char* vfs_get_cwd(void);

/**
 * @brief Resolve a path into its target inode, parent inode, and filename.
 */
int vfs_resolve_path(const char *path, uint32_t *out_inode, uint32_t *out_parent_inode, char *out_basename);

/* ========================================================================= */
/*                   INSPECTION, IMPORT & EXPORT                             */
/* ========================================================================= */

/**
 * @brief Print disk usage summary (df).
 */
void vfs_df(void);

/**
 * @brief Print visual ASCII disk block map.
 */
void vfs_visualize_blocks(void);

/**
 * @brief Import a file from host filesystem into VFS.
 */
int vfs_import(const char *host_path, const char *vfs_path);

/**
 * @brief Export a file from VFS to host filesystem.
 */
int vfs_export(const char *vfs_path, const char *host_path);

/**
 * @brief Convert error code to human-readable string.
 */
const char* vfs_strerror(int err);

#endif /* VFS_H */
