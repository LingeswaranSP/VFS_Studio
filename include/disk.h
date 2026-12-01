/**
 * @file disk.h
 * @brief Virtual Disk Abstraction Layer
 * 
 * Emulates a physical block-level storage device using a binary file.
 * All I/O operations are performed in units of fixed-size blocks (sectors).
 */

#ifndef DISK_H
#define DISK_H

#include <stdint.h>
#include <stddef.h>

#define DISK_BLOCK_SIZE     512     /* Standard sector/block size in bytes */
#define DISK_DEFAULT_BLOCKS 2048    /* Default disk size: 2048 * 512 = 1 MB */
#define DISK_MAX_BLOCKS     65536   /* Max supported blocks (32 MB) */

/* Disk status error codes */
#define DISK_SUCCESS         0
#define DISK_ERR_IO         -1
#define DISK_ERR_INVALID    -2
#define DISK_ERR_NOT_MOUNTED -3

/* Statistics tracking for OS evaluation */
typedef struct {
    uint64_t reads_count;
    uint64_t writes_count;
    uint64_t bytes_read;
    uint64_t bytes_written;
} DiskStats;

/**
 * @brief Initialize and format a new virtual disk file with zeroed blocks.
 * @param path Path to virtual disk file (e.g., "disk.img")
 * @param num_blocks Number of 512-byte blocks
 * @return DISK_SUCCESS on success, negative error code on failure.
 */
int disk_create(const char *path, uint32_t num_blocks);

/**
 * @brief Open/mount an existing virtual disk image.
 * @param path Path to virtual disk file
 * @return DISK_SUCCESS on success, negative error code on failure.
 */
int disk_open(const char *path);

/**
 * @brief Flush buffers and close the virtual disk image.
 * @return DISK_SUCCESS on success.
 */
int disk_close(void);

/**
 * @brief Check if a virtual disk is currently mounted.
 * @return 1 if mounted, 0 otherwise.
 */
int disk_is_mounted(void);

/**
 * @brief Read a single block (512 bytes) from the virtual disk.
 * @param block_num The block index (0 to num_blocks - 1)
 * @param buffer Output buffer (must be at least DISK_BLOCK_SIZE bytes)
 * @return DISK_SUCCESS on success, negative error code on failure.
 */
int disk_read_block(uint32_t block_num, void *buffer);

/**
 * @brief Write a single block (512 bytes) to the virtual disk.
 * @param block_num The block index (0 to num_blocks - 1)
 * @param buffer Input buffer containing data to write
 * @return DISK_SUCCESS on success, negative error code on failure.
 */
int disk_write_block(uint32_t block_num, const void *buffer);

/**
 * @brief Get total number of blocks on current disk.
 * @return Total block count, or 0 if not mounted.
 */
uint32_t disk_get_total_blocks(void);

/**
 * @brief Get disk I/O performance statistics.
 * @param stats Output struct pointer
 */
void disk_get_stats(DiskStats *stats);

/**
 * @brief Reset disk I/O performance statistics.
 */
void disk_reset_stats(void);

#endif /* DISK_H */
