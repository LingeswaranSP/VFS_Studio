/**
 * @file disk.c
 * @brief Virtual Disk Abstraction Layer Implementation
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "disk.h"

static FILE *g_disk_file = NULL;
static uint32_t g_num_blocks = 0;
static DiskStats g_stats = {0, 0, 0, 0};

int disk_create(const char *path, uint32_t num_blocks) {
    if (!path || num_blocks == 0 || num_blocks > DISK_MAX_BLOCKS) {
        return DISK_ERR_INVALID;
    }

    FILE *fp = fopen(path, "wb");
    if (!fp) {
        return DISK_ERR_IO;
    }

    uint8_t zero_block[DISK_BLOCK_SIZE];
    memset(zero_block, 0, sizeof(zero_block));

    for (uint32_t i = 0; i < num_blocks; i++) {
        if (fwrite(zero_block, 1, DISK_BLOCK_SIZE, fp) != DISK_BLOCK_SIZE) {
            fclose(fp);
            return DISK_ERR_IO;
        }
    }

    fclose(fp);
    return DISK_SUCCESS;
}

int disk_open(const char *path) {
    if (!path) return DISK_ERR_INVALID;
    if (g_disk_file) {
        disk_close();
    }

    FILE *fp = fopen(path, "r+b");
    if (!fp) {
        return DISK_ERR_IO;
    }

    /* Determine file size and block count */
    if (fseek(fp, 0, SEEK_END) != 0) {
        fclose(fp);
        return DISK_ERR_IO;
    }

    long file_size = ftell(fp);
    if (file_size < 0 || (file_size % DISK_BLOCK_SIZE) != 0) {
        fclose(fp);
        return DISK_ERR_INVALID;
    }

    g_num_blocks = (uint32_t)(file_size / DISK_BLOCK_SIZE);
    g_disk_file = fp;
    disk_reset_stats();

    return DISK_SUCCESS;
}

int disk_close(void) {
    if (g_disk_file) {
        fflush(g_disk_file);
        fclose(g_disk_file);
        g_disk_file = NULL;
        g_num_blocks = 0;
    }
    return DISK_SUCCESS;
}

int disk_is_mounted(void) {
    return (g_disk_file != NULL);
}

int disk_read_block(uint32_t block_num, void *buffer) {
    if (!g_disk_file) return DISK_ERR_NOT_MOUNTED;
    if (block_num >= g_num_blocks || !buffer) return DISK_ERR_INVALID;

    long offset = (long)block_num * DISK_BLOCK_SIZE;
    if (fseek(g_disk_file, offset, SEEK_SET) != 0) {
        return DISK_ERR_IO;
    }

    size_t read_bytes = fread(buffer, 1, DISK_BLOCK_SIZE, g_disk_file);
    if (read_bytes != DISK_BLOCK_SIZE) {
        return DISK_ERR_IO;
    }

    g_stats.reads_count++;
    g_stats.bytes_read += DISK_BLOCK_SIZE;
    return DISK_SUCCESS;
}

int disk_write_block(uint32_t block_num, const void *buffer) {
    if (!g_disk_file) return DISK_ERR_NOT_MOUNTED;
    if (block_num >= g_num_blocks || !buffer) return DISK_ERR_INVALID;

    long offset = (long)block_num * DISK_BLOCK_SIZE;
    if (fseek(g_disk_file, offset, SEEK_SET) != 0) {
        return DISK_ERR_IO;
    }

    size_t written_bytes = fwrite(buffer, 1, DISK_BLOCK_SIZE, g_disk_file);
    if (written_bytes != DISK_BLOCK_SIZE) {
        return DISK_ERR_IO;
    }

    fflush(g_disk_file);
    g_stats.writes_count++;
    g_stats.bytes_written += DISK_BLOCK_SIZE;
    return DISK_SUCCESS;
}

uint32_t disk_get_total_blocks(void) {
    return g_num_blocks;
}

void disk_get_stats(DiskStats *stats) {
    if (stats) {
        *stats = g_stats;
    }
}

void disk_reset_stats(void) {
    memset(&g_stats, 0, sizeof(g_stats));
}
