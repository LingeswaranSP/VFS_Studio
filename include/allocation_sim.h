/**
 * @file allocation_sim.h
 * @brief File Allocation Methods Simulation & Benchmark Engine
 * 
 * Demonstrates and compares the three fundamental OS file allocation methods:
 * 1. Contiguous Allocation (Sequential blocks, external fragmentation, compaction)
 * 2. Linked Allocation (Chained blocks / File Allocation Table, random access overhead)
 * 3. Indexed Allocation (Index block with direct/indirect pointers)
 */

#ifndef ALLOCATION_SIM_H
#define ALLOCATION_SIM_H

#include <stdint.h>

#define SIM_DEFAULT_BLOCKS  64
#define SIM_BLOCK_SIZE      512
#define SIM_MAX_FILES       32

typedef enum {
    ALLOC_CONTIGUOUS = 1,
    ALLOC_LINKED     = 2,
    ALLOC_INDEXED    = 3
} AllocationMethod;

typedef struct {
    char name[16];
    uint32_t start_block;
    uint32_t length;
    uint32_t size_bytes;
    int is_used;
} SimContiguousFile;

typedef struct {
    char name[16];
    uint32_t start_block;
    uint32_t end_block;
    uint32_t block_count;
    uint32_t size_bytes;
    int is_used;
} SimLinkedFile;

typedef struct {
    char name[16];
    uint32_t index_block;
    uint32_t block_count;
    uint32_t size_bytes;
    int is_used;
} SimIndexedFile;

/**
 * @brief Comparative metrics for an allocation scheme.
 */
typedef struct {
    uint32_t total_blocks;
    uint32_t allocated_blocks;
    uint32_t free_blocks;
    uint32_t external_fragmentation_blocks;  /* Isolated free chunks unusable for large files */
    uint32_t internal_fragmentation_bytes;   /* Wasted space in last blocks */
    uint32_t files_allocated;
    uint32_t allocation_failures;            /* Failures due to fragmentation */
    double avg_seeks_for_random_access;      /* Block access lookup complexity */
} AllocationMetrics;

/**
 * @brief Run an interactive demonstration comparing the 3 allocation methods.
 */
void alloc_sim_interactive_demo(void);

/**
 * @brief Run automated benchmark comparing Contiguous, Linked, and Indexed allocation
 * under realistic fragmentation and growth workloads.
 */
void alloc_sim_run_benchmark(void);

/**
 * @brief Print theoretical comparison matrix for OS viva / exam preparation.
 */
void alloc_sim_print_theory(void);

#endif /* ALLOCATION_SIM_H */
