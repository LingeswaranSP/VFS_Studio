/**
 * @file fs_types.h
 * @brief Core File System Structures, Constants, and Inode Layout
 * 
 * Defines the on-disk format for the Unix-style hierarchical File System:
 * - Superblock (Disk layout and metadata)
 * - Inode (File Control Block with direct and single indirect pointers)
 * - Directory Entry (dirent for hierarchical directory tree)
 * - Free space bitmap structures
 */

#ifndef FS_TYPES_H
#define FS_TYPES_H

#include <stdint.h>

#define FS_MAGIC            0x56465331  /* "VFS1" */
#define FS_BLOCK_SIZE       512         /* 512 bytes per block */
#define FS_MAX_INODES       128         /* 128 inodes */
#define FS_INODE_SIZE       64          /* Exactly 64 bytes per Inode (8 inodes per block) */
#define FS_INODES_PER_BLOCK (FS_BLOCK_SIZE / FS_INODE_SIZE) /* 8 */

#define FS_DIRECT_BLOCKS    8           /* 8 direct block pointers (4 KB) */
#define FS_PTRS_PER_BLOCK   (FS_BLOCK_SIZE / sizeof(uint32_t)) /* 128 pointers */
#define FS_MAX_FILE_BLOCKS  (FS_DIRECT_BLOCKS + FS_PTRS_PER_BLOCK) /* 8 + 128 = 136 blocks (~68 KB) */
#define FS_MAX_FILE_SIZE    (FS_MAX_FILE_BLOCKS * FS_BLOCK_SIZE)

#define FS_MAX_FILENAME     27          /* Max name length (27 chars + '\0' = 28 bytes) */
#define FS_DIRENT_SIZE      32          /* Exactly 32 bytes (16 entries per block) */
#define FS_DIRENTS_PER_BLOCK (FS_BLOCK_SIZE / FS_DIRENT_SIZE) /* 16 */

#define FS_INVALID_INODE    0xFFFFFFFF
#define FS_INVALID_BLOCK    0xFFFFFFFF
#define FS_ROOT_INODE       0

/* File Types */
#define FS_TYPE_FREE        0
#define FS_TYPE_FILE        1
#define FS_TYPE_DIR         2

/* Standard Permissions */
#define FS_PERM_DEFAULT_FILE 0644
#define FS_PERM_DEFAULT_DIR  0755

#pragma pack(push, 1)

/**
 * @brief Superblock - Block 0 of the File System.
 * Contains global metadata, geometry, and layout pointers.
 * Exactly 512 bytes.
 */
typedef struct {
    uint32_t magic;                 /* Magic number (FS_MAGIC) */
    uint32_t block_size;            /* Block size in bytes (512) */
    uint32_t total_blocks;          /* Total blocks on disk */
    uint32_t free_blocks_count;     /* Available data blocks */
    uint32_t total_inodes;          /* Total inodes (128) */
    uint32_t free_inodes_count;     /* Available inodes */
    
    uint32_t inode_bitmap_block;    /* Block index of inode bitmap (Block 1) */
    uint32_t data_bitmap_block;     /* Block index of data bitmap (Block 2) */
    uint32_t inode_table_start;     /* Block index where inode table begins (Block 3) */
    uint32_t inode_table_blocks;    /* Number of blocks for inode table (16) */
    uint32_t data_blocks_start;     /* Block index where data blocks begin (Block 19) */
    uint32_t data_blocks_count;     /* Number of data blocks */
    uint32_t root_inode;            /* Root directory inode (0) */
    
    uint8_t  padding[512 - (13 * sizeof(uint32_t))]; /* Exactly 460 bytes padding to reach 512 */
} Superblock;

/**
 * @brief Inode (File Control Block / FCB) - Exactly 64 bytes.
 * Holds file attributes, size, timestamps, and block pointers.
 */
typedef struct {
    uint32_t inode_id;                      /* Unique Inode number (4 bytes) */
    uint8_t  type;                          /* FS_TYPE_FILE or FS_TYPE_DIR (1 byte) */
    uint8_t  reserved1;                     /* Alignment padding (1 byte) */
    uint16_t permissions;                   /* Unix permissions (2 bytes) */
    uint32_t size;                          /* File size in bytes (4 bytes) */
    uint32_t blocks_count;                  /* Number of data blocks allocated (4 bytes) */
    uint32_t direct_blocks[FS_DIRECT_BLOCKS]; /* 8 Direct block indices (32 bytes) */
    uint32_t indirect_block;                /* Single indirect block index (4 bytes) */
    uint32_t created_at;                    /* Creation timestamp (4 bytes) */
    uint32_t modified_at;                   /* Last modified timestamp (4 bytes) */
    uint8_t  padding[4];                    /* Exactly 4 bytes padding -> Total 64 bytes */
} Inode;

/**
 * @brief Directory Entry (dirent) - Exactly 32 bytes.
 * Represents a single file or subdirectory entry within a directory.
 */
typedef struct {
    uint32_t inode_num;                     /* Target inode number (0xFFFFFFFF = empty) */
    char     name[FS_MAX_FILENAME + 1];     /* File/folder name (28 bytes null-terminated) */
} DirectoryEntry;

#pragma pack(pop)

#endif /* FS_TYPES_H */
