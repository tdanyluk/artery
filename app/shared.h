// The part of shared.c that each system has in its own way.
#pragma once
#include <stddef.h>
#include <stdint.h>

// Makes a page process's block readable here. NULL when there is none of that name, or when it's smaller than `size`.
const uint8_t *shared_map(const uint8_t *name, size_t n, uint64_t size);
void shared_unmap(const uint8_t *at, uint64_t size);
void shared_lock(void);
void shared_unlock(void);
uint64_t shared_ms(void);
