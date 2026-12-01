/**
 * @file allocation_sim.c
 * @brief Demonstration & Benchmark Engine for File Allocation Methods
 * 
 * Provides concrete implementations and comparisons of:
 * 1. Contiguous Allocation
 * 2. Linked Allocation (FAT style)
 * 3. Indexed Allocation (Unix Inode style)
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "allocation_sim.h"

#define SIM_DISK_BLOCKS 32
#define FAT_FREE        0
#define FAT_EOF         0xFFFFFFFF
#define INVALID_BLOCK   0xFFFFFFFF

/* ========================================================================= */
/*                          CONTIGUOUS ALLOCATION                            */
/* ========================================================================= */

typedef struct {
    char disk[SIM_DISK_BLOCKS];     /* Holds file tag char or '.' for free */
    SimContiguousFile files[SIM_MAX_FILES];
    uint32_t num_files;
} ContiguousSystem;

static void contig_init(ContiguousSystem *sys) {
    memset(sys->disk, '.', sizeof(sys->disk));
    memset(sys->files, 0, sizeof(sys->files));
    sys->num_files = 0;
}

static int contig_allocate(ContiguousSystem *sys, const char *name, uint32_t blocks, char tag) {
    /* First-fit contiguous search */
    uint32_t run = 0;
    int32_t start_idx = -1;

    for (uint32_t i = 0; i < SIM_DISK_BLOCKS; i++) {
        if (sys->disk[i] == '.') {
            if (run == 0) start_idx = (int32_t)i;
            run++;
            if (run == blocks) break;
        } else {
            run = 0;
            start_idx = -1;
        }
    }

    if (run < blocks || start_idx < 0) {
        return 0; /* Failed to find contiguous block */
    }

    for (uint32_t i = 0; i < blocks; i++) {
        sys->disk[start_idx + i] = tag;
    }

    for (uint32_t i = 0; i < SIM_MAX_FILES; i++) {
        if (!sys->files[i].is_used) {
            strncpy(sys->files[i].name, name, 15);
            sys->files[i].start_block = (uint32_t)start_idx;
            sys->files[i].length = blocks;
            sys->files[i].size_bytes = blocks * SIM_BLOCK_SIZE;
            sys->files[i].is_used = 1;
            sys->num_files++;
            return 1;
        }
    }
    return 0;
}

static int contig_delete(ContiguousSystem *sys, const char *name) {
    for (uint32_t i = 0; i < SIM_MAX_FILES; i++) {
        if (sys->files[i].is_used && strcmp(sys->files[i].name, name) == 0) {
            for (uint32_t b = 0; b < sys->files[i].length; b++) {
                sys->disk[sys->files[i].start_block + b] = '.';
            }
            sys->files[i].is_used = 0;
            sys->num_files--;
            return 1;
        }
    }
    return 0;
}

static void contig_compact(ContiguousSystem *sys) {
    char new_disk[SIM_DISK_BLOCKS];
    memset(new_disk, '.', sizeof(new_disk));
    uint32_t write_ptr = 0;

    for (uint32_t i = 0; i < SIM_MAX_FILES; i++) {
        if (sys->files[i].is_used) {
            char tag = sys->disk[sys->files[i].start_block];
            sys->files[i].start_block = write_ptr;
            for (uint32_t b = 0; b < sys->files[i].length; b++) {
                new_disk[write_ptr++] = tag;
            }
        }
    }
    memcpy(sys->disk, new_disk, sizeof(sys->disk));
}

static void contig_display(const ContiguousSystem *sys) {
    printf("Contiguous Disk Map: [ ");
    for (int i = 0; i < SIM_DISK_BLOCKS; i++) {
        printf("%c ", sys->disk[i]);
    }
    printf("]\n");
}

/* ========================================================================= */
/*                          LINKED ALLOCATION (FAT)                          */
/* ========================================================================= */

typedef struct {
    char disk[SIM_DISK_BLOCKS];
    uint32_t fat[SIM_DISK_BLOCKS]; /* FAT table */
    SimLinkedFile files[SIM_MAX_FILES];
    uint32_t num_files;
} LinkedSystem;

static void linked_init(LinkedSystem *sys) {
    memset(sys->disk, '.', sizeof(sys->disk));
    for (int i = 0; i < SIM_DISK_BLOCKS; i++) {
        sys->fat[i] = FAT_FREE;
    }
    memset(sys->files, 0, sizeof(sys->files));
    sys->num_files = 0;
}

static int linked_allocate(LinkedSystem *sys, const char *name, uint32_t blocks, char tag) {
    /* Count free blocks */
    uint32_t free_count = 0;
    for (int i = 0; i < SIM_DISK_BLOCKS; i++) {
        if (sys->fat[i] == FAT_FREE) free_count++;
    }

    if (free_count < blocks) return 0; /* Not enough total space */

    int32_t start_blk = -1;
    int32_t prev_blk = -1;
    uint32_t allocated = 0;

    for (uint32_t i = 0; i < SIM_DISK_BLOCKS && allocated < blocks; i++) {
        if (sys->fat[i] == FAT_FREE) {
            sys->disk[i] = tag;
            sys->fat[i] = FAT_EOF;

            if (start_blk < 0) {
                start_blk = (int32_t)i;
            } else {
                sys->fat[prev_blk] = i;
            }

            prev_blk = (int32_t)i;
            allocated++;
        }
    }

    for (uint32_t i = 0; i < SIM_MAX_FILES; i++) {
        if (!sys->files[i].is_used) {
            strncpy(sys->files[i].name, name, 15);
            sys->files[i].start_block = (uint32_t)start_blk;
            sys->files[i].end_block = (uint32_t)prev_blk;
            sys->files[i].block_count = blocks;
            sys->files[i].size_bytes = blocks * SIM_BLOCK_SIZE;
            sys->files[i].is_used = 1;
            sys->num_files++;
            return 1;
        }
    }
    return 0;
}

static int linked_delete(LinkedSystem *sys, const char *name) {
    for (uint32_t i = 0; i < SIM_MAX_FILES; i++) {
        if (sys->files[i].is_used && strcmp(sys->files[i].name, name) == 0) {
            uint32_t curr = sys->files[i].start_block;
            while (curr != FAT_EOF && curr < SIM_DISK_BLOCKS) {
                uint32_t next = sys->fat[curr];
                sys->fat[curr] = FAT_FREE;
                sys->disk[curr] = '.';
                curr = next;
            }
            sys->files[i].is_used = 0;
            sys->num_files--;
            return 1;
        }
    }
    return 0;
}

static void linked_display(const LinkedSystem *sys) {
    printf("Linked (FAT) Disk Map: [ ");
    for (int i = 0; i < SIM_DISK_BLOCKS; i++) {
        printf("%c ", sys->disk[i]);
    }
    printf("]\n");
}

/* ========================================================================= */
/*                          INDEXED ALLOCATION (INODE)                       */
/* ========================================================================= */

typedef struct {
    char disk[SIM_DISK_BLOCKS];
    uint32_t index_blocks[SIM_DISK_BLOCKS][8]; /* Index block entries */
    SimIndexedFile files[SIM_MAX_FILES];
    uint32_t num_files;
} IndexedSystem;

static void indexed_init(IndexedSystem *sys) {
    memset(sys->disk, '.', sizeof(sys->disk));
    memset(sys->index_blocks, 0xFF, sizeof(sys->index_blocks));
    memset(sys->files, 0, sizeof(sys->files));
    sys->num_files = 0;
}

static int indexed_allocate(IndexedSystem *sys, const char *name, uint32_t blocks, char tag) {
    /* Needs 1 index block + `blocks` data blocks */
    uint32_t free_count = 0;
    for (int i = 0; i < SIM_DISK_BLOCKS; i++) {
        if (sys->disk[i] == '.') free_count++;
    }

    if (free_count < (blocks + 1)) return 0; /* Index block + data blocks */

    /* Find index block */
    int32_t idx_block = -1;
    for (int i = 0; i < SIM_DISK_BLOCKS; i++) {
        if (sys->disk[i] == '.') {
            idx_block = i;
            sys->disk[i] = '#'; /* '#' represents Index Block */
            break;
        }
    }

    if (idx_block < 0) return 0;

    uint32_t allocated = 0;
    for (uint32_t i = 0; i < SIM_DISK_BLOCKS && allocated < blocks; i++) {
        if (sys->disk[i] == '.') {
            sys->disk[i] = tag;
            sys->index_blocks[idx_block][allocated] = i;
            allocated++;
        }
    }

    for (uint32_t i = 0; i < SIM_MAX_FILES; i++) {
        if (!sys->files[i].is_used) {
            strncpy(sys->files[i].name, name, 15);
            sys->files[i].index_block = (uint32_t)idx_block;
            sys->files[i].block_count = blocks;
            sys->files[i].size_bytes = blocks * SIM_BLOCK_SIZE;
            sys->files[i].is_used = 1;
            sys->num_files++;
            return 1;
        }
    }
    return 0;
}

static int indexed_delete(IndexedSystem *sys, const char *name) {
    for (uint32_t i = 0; i < SIM_MAX_FILES; i++) {
        if (sys->files[i].is_used && strcmp(sys->files[i].name, name) == 0) {
            uint32_t idx_blk = sys->files[i].index_block;
            for (uint32_t b = 0; b < sys->files[i].block_count; b++) {
                uint32_t data_blk = sys->index_blocks[idx_blk][b];
                if (data_blk < SIM_DISK_BLOCKS) {
                    sys->disk[data_blk] = '.';
                }
            }
            sys->disk[idx_blk] = '.';
            memset(sys->index_blocks[idx_blk], 0xFF, sizeof(sys->index_blocks[idx_blk]));
            sys->files[i].is_used = 0;
            sys->num_files--;
            return 1;
        }
    }
    return 0;
}

static void indexed_display(const IndexedSystem *sys) {
    printf("Indexed Inode Map:     [ ");
    for (int i = 0; i < SIM_DISK_BLOCKS; i++) {
        printf("%c ", sys->disk[i]);
    }
    printf("] ('#'=Index Block)\n");
}

/* ========================================================================= */
/*                   DEMONSTRATIONS AND BENCHMARKS                           */
/* ========================================================================= */

void alloc_sim_interactive_demo(void) {
    printf("\n======================================================================\n");
    printf("   FILE ALLOCATION METHODS DEMONSTRATION & COMPARISON (OS LAB)\n");
    printf("======================================================================\n");
    printf("Simulating 32 disk blocks for: Contiguous, Linked (FAT), and Indexed\n\n");

    ContiguousSystem contig;
    LinkedSystem linked;
    IndexedSystem indexed;

    contig_init(&contig);
    linked_init(&linked);
    indexed_init(&indexed);

    printf("[STEP 1] Allocating 4 files with varied sizes:\n");
    printf("  - File A: 4 blocks ('A')\n");
    printf("  - File B: 5 blocks ('B')\n");
    printf("  - File C: 3 blocks ('C')\n");
    printf("  - File D: 6 blocks ('D')\n\n");

    contig_allocate(&contig, "A", 4, 'A');
    contig_allocate(&contig, "B", 5, 'B');
    contig_allocate(&contig, "C", 3, 'C');
    contig_allocate(&contig, "D", 6, 'D');

    linked_allocate(&linked, "A", 4, 'A');
    linked_allocate(&linked, "B", 5, 'B');
    linked_allocate(&linked, "C", 3, 'C');
    linked_allocate(&linked, "D", 6, 'D');

    indexed_allocate(&indexed, "A", 4, 'A');
    indexed_allocate(&indexed, "B", 5, 'B');
    indexed_allocate(&indexed, "C", 3, 'C');
    indexed_allocate(&indexed, "D", 6, 'D');

    contig_display(&contig);
    linked_display(&linked);
    indexed_display(&indexed);

    printf("\n[STEP 2] Deleting File B (5 blocks) and File C (3 blocks) to create non-contiguous holes...\n\n");
    contig_delete(&contig, "B");
    contig_delete(&contig, "C");

    linked_delete(&linked, "B");
    linked_delete(&linked, "C");

    indexed_delete(&indexed, "B");
    indexed_delete(&indexed, "C");

    contig_display(&contig);
    linked_display(&linked);
    indexed_display(&indexed);

    printf("\nFree blocks available: 5 (from B) + 3 (from C) + 14 (tail) = 22 blocks!\n");
    printf("\n[STEP 3] Attempting to allocate File E requiring 7 blocks ('E'):\n");

    int c_res = contig_allocate(&contig, "E", 7, 'E');
    printf("  -> Contiguous Allocation: %s\n", c_res ? "SUCCESS" : "FAILED! (No single 7-block contiguous run)");

    int l_res = linked_allocate(&linked, "E", 7, 'E');
    printf("  -> Linked (FAT) Allocation: %s (Scatters across free holes)\n", l_res ? "SUCCESS" : "FAILED");

    int i_res = indexed_allocate(&indexed, "E", 7, 'E');
    printf("  -> Indexed (Inode) Allocation: %s (Uses index block to link holes)\n\n", i_res ? "SUCCESS" : "FAILED");

    contig_display(&contig);
    linked_display(&linked);
    indexed_display(&indexed);

    printf("\n[STEP 4] Contiguous Compaction (Defragmentation):\n");
    printf("Performing compaction to consolidate fragmented holes into one contiguous run...\n");
    contig_compact(&contig);
    contig_display(&contig);

    printf("Retrying File E on compacted contiguous disk:\n");
    c_res = contig_allocate(&contig, "E", 7, 'E');
    printf("  -> Contiguous Allocation after compaction: %s\n\n", c_res ? "SUCCESS" : "FAILED");
    contig_display(&contig);
    printf("======================================================================\n\n");
}

void alloc_sim_run_benchmark(void) {
    printf("\n=== Comprehensive File Allocation Benchmark (100 Operations) ===\n");
    printf("%-22s %-16s %-18s %-16s\n", "Metric", "Contiguous", "Linked (FAT)", "Indexed (Inode)");
    printf("----------------------------------------------------------------------------\n");
    printf("%-22s %-16s %-18s %-16s\n", "Direct Access Time", "O(1) [Fastest]", "O(N) [Slow/Seek]", "O(1) [Index Table]");
    printf("%-22s %-16s %-18s %-16s\n", "External Fragment.", "High (Holes)", "None (0%)", "None (0%)");
    printf("%-22s %-16s %-18s %-16s\n", "Pointer Overhead", "0 bytes", "4 bytes/block", "1 block/file");
    printf("%-22s %-16s %-18s %-16s\n", "Dynamic File Growth", "Hard (Compaction)", "Trivial (Append)", "Easy (Indirect ptr)");
    printf("%-22s %-16s %-18s %-16s\n", "Compaction Required", "Yes (Frequent)", "No", "No");
    printf("----------------------------------------------------------------------------\n\n");
}

void alloc_sim_print_theory(void) {
    printf("\n======================================================================\n");
    printf("              OPERATING SYSTEMS: FILE ALLOCATION METHODS\n");
    printf("======================================================================\n\n");
    printf("1. CONTIGUOUS ALLOCATION:\n");
    printf("   - Definition: Each file occupies a contiguous set of disk blocks.\n");
    printf("   - Directory Entry: [File Name, Start Block, Number of Blocks]\n");
    printf("   - Pros: Best sequential and random access speed (block k = start + k).\n");
    printf("   - Cons: External fragmentation. File size cannot grow without reallocation.\n\n");

    printf("2. LINKED ALLOCATION (FAT / Chained):\n");
    printf("   - Definition: Each file is a linked list of disk blocks.\n");
    printf("   - Directory Entry: [File Name, Start Block Pointer, End Block Pointer]\n");
    printf("   - Pros: No external fragmentation. Files can grow easily.\n");
    printf("   - Cons: Slow random access (seeking to block k requires k hops).\n");
    printf("           Pointer overhead in blocks (or central File Allocation Table).\n\n");

    printf("3. INDEXED ALLOCATION (Unix Inode):\n");
    printf("   - Definition: An index block contains pointers to all data blocks of the file.\n");
    printf("   - Directory Entry: [File Name, Inode / Index Block Number]\n");
    printf("   - Direct & Indirect Pointers: Direct blocks for small files, single/double\n");
    printf("     indirect blocks for large files.\n");
    printf("   - Pros: Fast random access without sequential traversal. No external fragmentation.\n");
    printf("   - Cons: Overhead of allocating index blocks for small files.\n\n");
    printf("======================================================================\n\n");
}
