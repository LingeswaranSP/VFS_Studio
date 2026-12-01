/**
 * @file test_fs.c
 * @brief Automated Unit and Integration Test Suite for the File System
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <assert.h>
#include "vfs.h"
#include "disk.h"
#include "allocation_sim.h"

#define TEST_DISK "test_disk.bin"

static int g_tests_passed = 0;
static int g_tests_failed = 0;

#define ASSERT_TRUE(cond, msg) do { \
    if (!(cond)) { \
        printf("  [FAIL] %s (Line %d): %s\n", __func__, __LINE__, msg); \
        g_tests_failed++; \
        return; \
    } \
} while(0)

#define TEST_PASS() do { \
    printf("  [PASS] %s\n", __func__); \
    g_tests_passed++; \
} while(0)

static void test_disk_layer(void) {
    remove(TEST_DISK);
    ASSERT_TRUE(disk_create(TEST_DISK, 128) == DISK_SUCCESS, "Disk creation failed");
    ASSERT_TRUE(disk_open(TEST_DISK) == DISK_SUCCESS, "Disk open failed");
    ASSERT_TRUE(disk_get_total_blocks() == 128, "Disk block count mismatch");

    uint8_t write_buf[DISK_BLOCK_SIZE];
    uint8_t read_buf[DISK_BLOCK_SIZE];
    memset(write_buf, 0xAB, sizeof(write_buf));

    ASSERT_TRUE(disk_write_block(5, write_buf) == DISK_SUCCESS, "Disk write failed");
    ASSERT_TRUE(disk_read_block(5, read_buf) == DISK_SUCCESS, "Disk read failed");
    ASSERT_TRUE(memcmp(write_buf, read_buf, DISK_BLOCK_SIZE) == 0, "Disk read data mismatch");

    disk_close();
    TEST_PASS();
}

static void test_format_and_mount(void) {
    ASSERT_TRUE(vfs_format(TEST_DISK, 512) == VFS_SUCCESS, "VFS format failed");
    ASSERT_TRUE(vfs_mount(TEST_DISK) == VFS_SUCCESS, "VFS mount failed");

    const Superblock *sb = vfs_get_superblock();
    ASSERT_TRUE(sb != NULL, "Superblock is NULL");
    ASSERT_TRUE(sb->magic == FS_MAGIC, "Superblock magic mismatch");
    ASSERT_TRUE(sb->total_blocks == 512, "Total blocks mismatch");
    ASSERT_TRUE(sb->total_inodes == FS_MAX_INODES, "Inode count mismatch");

    /* Check root directory */
    Inode root_in;
    ASSERT_TRUE(vfs_stat("/", &root_in) == VFS_SUCCESS, "Root inode stat failed");
    ASSERT_TRUE(root_in.type == FS_TYPE_DIR, "Root is not directory");

    vfs_unmount();
    TEST_PASS();
}

static void test_file_crud_operations(void) {
    vfs_mount(TEST_DISK);

    /* 1. Create file */
    ASSERT_TRUE(vfs_create("/hello.txt") == VFS_SUCCESS, "Create file failed");
    ASSERT_TRUE(vfs_create("/hello.txt") == VFS_ERR_EXISTS, "Duplicate create should fail");

    /* 2. Write file */
    const char *msg = "Operating Systems: File System Implementation";
    uint32_t len = (uint32_t)strlen(msg);
    int written = vfs_write("/hello.txt", msg, len, 0);
    ASSERT_TRUE(written == (int)len, "Bytes written mismatch");

    /* 3. Read file */
    char read_buf[128];
    memset(read_buf, 0, sizeof(read_buf));
    uint32_t bytes_read = 0;
    ASSERT_TRUE(vfs_read("/hello.txt", read_buf, sizeof(read_buf) - 1, 0, &bytes_read) == VFS_SUCCESS, "Read failed");
    ASSERT_TRUE(bytes_read == len, "Read length mismatch");
    ASSERT_TRUE(strcmp(read_buf, msg) == 0, "Read data mismatch");

    /* 4. Append to file */
    const char *extra = " - Testing Append";
    int app_res = vfs_append("/hello.txt", extra, (uint32_t)strlen(extra));
    ASSERT_TRUE(app_res == (int)strlen(extra), "Append failed");

    Inode in;
    ASSERT_TRUE(vfs_stat("/hello.txt", &in) == VFS_SUCCESS, "Stat failed");
    ASSERT_TRUE(in.size == len + strlen(extra), "Appended size mismatch");

    /* 5. Delete file */
    ASSERT_TRUE(vfs_delete("/hello.txt") == VFS_SUCCESS, "Delete failed");
    ASSERT_TRUE(vfs_stat("/hello.txt", &in) == VFS_ERR_NOT_FOUND, "Deleted file should not exist");

    vfs_unmount();
    TEST_PASS();
}

static void test_block_recycling(void) {
    vfs_mount(TEST_DISK);
    const Superblock *sb = vfs_get_superblock();
    uint32_t initial_free_blocks = sb->free_blocks_count;
    uint32_t initial_free_inodes = sb->free_inodes_count;

    /* Create file and write 3 blocks of data (1536 bytes) */
    vfs_create("/temp.dat");
    uint8_t payload[1536];
    memset(payload, 'Z', sizeof(payload));
    vfs_write("/temp.dat", payload, sizeof(payload), 0);

    ASSERT_TRUE(sb->free_blocks_count == initial_free_blocks - 3, "Free blocks not decremented properly");
    ASSERT_TRUE(sb->free_inodes_count == initial_free_inodes - 1, "Free inodes not decremented properly");

    /* Delete file and ensure all blocks and inode are reclaimed */
    vfs_delete("/temp.dat");
    ASSERT_TRUE(sb->free_blocks_count == initial_free_blocks, "Blocks were not reclaimed after delete");
    ASSERT_TRUE(sb->free_inodes_count == initial_free_inodes, "Inode was not reclaimed after delete");

    vfs_unmount();
    TEST_PASS();
}

static void test_large_file_indirect_indexing(void) {
    vfs_mount(TEST_DISK);

    /* Write a 6 KB file (12 blocks) which exceeds the 8 direct blocks limit */
    uint32_t file_size = 12 * FS_BLOCK_SIZE; /* 6144 bytes */
    uint8_t *large_data = (uint8_t *)malloc(file_size);
    for (uint32_t i = 0; i < file_size; i++) {
        large_data[i] = (uint8_t)(i % 256);
    }

    vfs_create("/large.bin");
    int written = vfs_write("/large.bin", large_data, file_size, 0);
    ASSERT_TRUE(written == (int)file_size, "Failed to write large file with indirect blocks");

    Inode in;
    vfs_stat("/large.bin", &in);
    ASSERT_TRUE(in.size == file_size, "Large file size mismatch");
    ASSERT_TRUE(in.blocks_count == 13, "Block count should be 12 data blocks + 1 indirect block");
    ASSERT_TRUE(in.indirect_block != FS_INVALID_BLOCK, "Indirect block pointer was not allocated");

    /* Read back and verify byte-for-byte */
    uint8_t *read_back = (uint8_t *)malloc(file_size);
    uint32_t bytes_read = 0;
    vfs_read("/large.bin", read_back, file_size, 0, &bytes_read);
    ASSERT_TRUE(bytes_read == file_size, "Failed reading back large file");
    ASSERT_TRUE(memcmp(large_data, read_back, file_size) == 0, "Large file data corrupted in indirect blocks");

    free(large_data);
    free(read_back);
    vfs_delete("/large.bin");
    vfs_unmount();
    TEST_PASS();
}

static void test_hierarchical_directory_tree(void) {
    vfs_mount(TEST_DISK);

    /* Create nested directory structure: /docs/os/lab */
    ASSERT_TRUE(vfs_mkdir("/docs") == VFS_SUCCESS, "mkdir /docs failed");
    ASSERT_TRUE(vfs_mkdir("/docs/os") == VFS_SUCCESS, "mkdir /docs/os failed");
    ASSERT_TRUE(vfs_mkdir("/docs/os/lab") == VFS_SUCCESS, "mkdir /docs/os/lab failed");

    /* Create files at different levels */
    ASSERT_TRUE(vfs_create("/docs/readme.txt") == VFS_SUCCESS, "create /docs/readme.txt failed");
    ASSERT_TRUE(vfs_create("/docs/os/lab/code.c") == VFS_SUCCESS, "create /docs/os/lab/code.c failed");

    /* Test path resolution */
    Inode in;
    ASSERT_TRUE(vfs_stat("/docs/os/lab/code.c", &in) == VFS_SUCCESS, "Nested stat failed");
    ASSERT_TRUE(in.type == FS_TYPE_FILE, "code.c is not a regular file");

    /* Test rmdir non-empty error */
    ASSERT_TRUE(vfs_rmdir("/docs") == VFS_ERR_DIR_NOT_EMPTY, "rmdir on non-empty directory should fail");

    /* Clean up recursively */
    ASSERT_TRUE(vfs_rm_recursive("/docs") == VFS_SUCCESS, "Recursive rm failed");
    ASSERT_TRUE(vfs_stat("/docs", &in) == VFS_ERR_NOT_FOUND, "/docs should be gone");

    vfs_unmount();
    TEST_PASS();
}

int main(void) {
    printf("\n======================================================================\n");
    printf("        RUNNING AUTOMATED TEST SUITE: VIRTUAL FILE SYSTEM\n");
    printf("======================================================================\n\n");

    test_disk_layer();
    test_format_and_mount();
    test_file_crud_operations();
    test_block_recycling();
    test_large_file_indirect_indexing();
    test_hierarchical_directory_tree();

    printf("\n----------------------------------------------------------------------\n");
    printf("Test Results: %d Passed, %d Failed\n", g_tests_passed, g_tests_failed);
    printf("----------------------------------------------------------------------\n\n");

    remove(TEST_DISK);
    return (g_tests_failed == 0) ? 0 : 1;
}
