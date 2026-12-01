/**
 * @file bitmap.h
 * @brief Bit array manipulation for Inode and Block free space management.
 */

#ifndef BITMAP_H
#define BITMAP_H

#include <stdint.h>

/**
 * @brief Test if bit at index is set (1 = used, 0 = free).
 */
int bitmap_get(const uint8_t *bitmap, uint32_t index);

/**
 * @brief Set bit at index to 1 (mark as allocated).
 */
void bitmap_set(uint8_t *bitmap, uint32_t index);

/**
 * @brief Clear bit at index to 0 (mark as free).
 */
void bitmap_clear(uint8_t *bitmap, uint32_t index);

/**
 * @brief Find the first unset bit (0) starting from index 0.
 * @return Index of the first free bit, or -1 if full.
 */
int32_t bitmap_find_first_free(const uint8_t *bitmap, uint32_t total_bits);

/**
 * @brief Count total free (0) bits in bitmap.
 */
uint32_t bitmap_count_free(const uint8_t *bitmap, uint32_t total_bits);

#endif /* BITMAP_H */
