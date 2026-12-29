// src/sha256.h: SHA-256 per FIPS 180-4, section 6.2
// Caller must feed fewer than 2^61 bytes between sha256_start and sha256_finish
#pragma once
#include <stddef.h>
#include <stdint.h>

#define SHA256_TEXT 65u

typedef struct {
    uint32_t words[8];    // running hash words H0 to H7
    uint8_t block[64];    // bytes waiting for a full 64-byte block
    uint64_t byte_count;  // total bytes added so far, below 2^61
} sha256_t;

void sha256_start(sha256_t *sum);
void sha256_add(sha256_t *sum, const void *bytes, size_t count);
void sha256_finish(sha256_t *sum, char text[SHA256_TEXT]);
