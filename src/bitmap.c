/**
 * @file bitmap.c
 * @brief Free Space Management using Bitmaps
 */

#include "bitmap.h"

int bitmap_get(const uint8_t *bitmap, uint32_t index) {
    if (!bitmap) return 0;
    return (bitmap[index / 8] >> (index % 8)) & 1;
}

void bitmap_set(uint8_t *bitmap, uint32_t index) {
    if (!bitmap) return;
    bitmap[index / 8] |= (uint8_t)(1 << (index % 8));
}

void bitmap_clear(uint8_t *bitmap, uint32_t index) {
    if (!bitmap) return;
    bitmap[index / 8] &= (uint8_t)~(1 << (index % 8));
}

int32_t bitmap_find_first_free(const uint8_t *bitmap, uint32_t total_bits) {
    if (!bitmap) return -1;

    uint32_t total_bytes = (total_bits + 7) / 8;
    for (uint32_t byte_idx = 0; byte_idx < total_bytes; byte_idx++) {
        /* If all 8 bits are 1 (allocated), skip entire byte quickly */
        if (bitmap[byte_idx] == 0xFF) continue;

        for (uint32_t bit_idx = 0; bit_idx < 8; bit_idx++) {
            uint32_t bit = byte_idx * 8 + bit_idx;
            if (bit >= total_bits) return -1;
            if (((bitmap[byte_idx] >> bit_idx) & 1) == 0) {
                return (int32_t)bit;
            }
        }
    }
    return -1;
}

uint32_t bitmap_count_free(const uint8_t *bitmap, uint32_t total_bits) {
    if (!bitmap) return 0;
    uint32_t free_count = 0;
    for (uint32_t i = 0; i < total_bits; i++) {
        if (bitmap_get(bitmap, i) == 0) {
            free_count++;
        }
    }
    return free_count;
}
