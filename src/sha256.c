// src/sha256.c: pure SHA-256 per FIPS 180-4, section 6.2
#include "sha256.h"

// FIPS 180-4, section 4.2.2: first 32 bits of the fractional parts of the cube roots of the first 64 primes
static const uint32_t ROUND_CONSTANTS[64] = {
    0x428a2f98u, 0x71374491u, 0xb5c0fbcfu, 0xe9b5dba5u, 0x3956c25bu, 0x59f111f1u, 0x923f82a4u, 0xab1c5ed5u,
    0xd807aa98u, 0x12835b01u, 0x243185beu, 0x550c7dc3u, 0x72be5d74u, 0x80deb1feu, 0x9bdc06a7u, 0xc19bf174u,
    0xe49b69c1u, 0xefbe4786u, 0x0fc19dc6u, 0x240ca1ccu, 0x2de92c6fu, 0x4a7484aau, 0x5cb0a9dcu, 0x76f988dau,
    0x983e5152u, 0xa831c66du, 0xb00327c8u, 0xbf597fc7u, 0xc6e00bf3u, 0xd5a79147u, 0x06ca6351u, 0x14292967u,
    0x27b70a85u, 0x2e1b2138u, 0x4d2c6dfcu, 0x53380d13u, 0x650a7354u, 0x766a0abbu, 0x81c2c92eu, 0x92722c85u,
    0xa2bfe8a1u, 0xa81a664bu, 0xc24b8b70u, 0xc76c51a3u, 0xd192e819u, 0xd6990624u, 0xf40e3585u, 0x106aa070u,
    0x19a4c116u, 0x1e376c08u, 0x2748774cu, 0x34b0bcb5u, 0x391c0cb3u, 0x4ed8aa4au, 0x5b9cca4fu, 0x682e6ff3u,
    0x748f82eeu, 0x78a5636fu, 0x84c87814u, 0x8cc70208u, 0x90befffau, 0xa4506cebu, 0xbef9a3f7u, 0xc67178f2u,
};

// FIPS 180-4, section 3.2: circular right shift of a 32-bit word
static uint32_t rotate_right(uint32_t word, unsigned bits) { return (word >> bits) | (word << (32u - bits)); }

// FIPS 180-4, section 6.2.2: 16-word rolling message schedule keeps the stack frame small
static uint32_t next_schedule_word(uint32_t schedule[16], size_t round)
{
    const uint32_t w15 = schedule[(round + 1u) & 15u];
    const uint32_t w2 = schedule[(round + 14u) & 15u];
    const uint32_t w15_rot7 = rotate_right(w15, 7u);
    const uint32_t w15_rot18 = rotate_right(w15, 18u);
    const uint32_t s0 = w15_rot7 ^ w15_rot18 ^ (w15 >> 3);
    const uint32_t w2_rot17 = rotate_right(w2, 17u);
    const uint32_t w2_rot19 = rotate_right(w2, 19u);
    const uint32_t s1 = w2_rot17 ^ w2_rot19 ^ (w2 >> 10);
    schedule[round & 15u] += s0 + schedule[(round + 9u) & 15u] + s1;
    return schedule[round & 15u];
}

// FIPS 180-4, section 6.2.2: compress one 512-bit block into the running hash words
static void compress_block(uint32_t words[8], const uint8_t block[64])
{
    uint32_t schedule[16];
    for (size_t i = 0u; i < 16u; ++i) {
        const size_t offset = i * 4u;
        schedule[i] = ((uint32_t)block[offset] << 24) | ((uint32_t)block[offset + 1u] << 16)
            | ((uint32_t)block[offset + 2u] << 8) | (uint32_t)block[offset + 3u];
    }
    uint32_t a = words[0];
    uint32_t b = words[1];
    uint32_t c = words[2];
    uint32_t d = words[3];
    uint32_t e = words[4];
    uint32_t f = words[5];
    uint32_t g = words[6];
    uint32_t h = words[7];
    for (size_t round = 0u; round < 64u; ++round) {
        const uint32_t message_word = round < 16u ? schedule[round] : next_schedule_word(schedule, round);
        const uint32_t e_rot6 = rotate_right(e, 6u);
        const uint32_t e_rot11 = rotate_right(e, 11u);
        const uint32_t e_rot25 = rotate_right(e, 25u);
        const uint32_t sum1 = e_rot6 ^ e_rot11 ^ e_rot25;
        const uint32_t choose = (e & f) ^ (~e & g);
        const uint32_t temp1 = h + sum1 + choose + ROUND_CONSTANTS[round] + message_word;
        const uint32_t a_rot2 = rotate_right(a, 2u);
        const uint32_t a_rot13 = rotate_right(a, 13u);
        const uint32_t a_rot22 = rotate_right(a, 22u);
        const uint32_t sum0 = a_rot2 ^ a_rot13 ^ a_rot22;
        const uint32_t majority = (a & b) ^ (a & c) ^ (b & c);
        const uint32_t temp2 = sum0 + majority;
        h = g;
        g = f;
        f = e;
        e = d + temp1;
        d = c;
        c = b;
        b = a;
        a = temp1 + temp2;
    }
    words[0] += a;
    words[1] += b;
    words[2] += c;
    words[3] += d;
    words[4] += e;
    words[5] += f;
    words[6] += g;
    words[7] += h;
}

static char hex_digit(unsigned nibble)
{
    return (char)(nibble < 10u ? (unsigned)'0' + nibble : (unsigned)'a' + (nibble - 10u));
}

void sha256_start(sha256_t *restrict sum)
{
    // FIPS 180-4, section 5.3.3: initial hash values H0 to H7
    *sum = (sha256_t){
        .words = { 0x6a09e667u, 0xbb67ae85u, 0x3c6ef372u, 0xa54ff53au, 0x510e527fu, 0x9b05688cu, 0x1f83d9abu, 0x5be0cd19u },
        .block = { 0u },
        .byte_count = 0u,
    };
}

void sha256_add(sha256_t *restrict sum, const void *restrict bytes, size_t count)
{
    const uint8_t *next = (const uint8_t *)bytes;
    for (size_t i = 0u; i < count; ++i) {
        const size_t place = (size_t)(sum->byte_count & 63u);
        sum->block[place] = next[i];
        ++sum->byte_count;
        if (place == 63u) { compress_block(sum->words, sum->block); }
    }
}

void sha256_finish(sha256_t *restrict sum, char text[SHA256_TEXT])
{
    // FIPS 180-4, section 5.1.1: append 0x80, zero pad to 56 bytes mod 64, then big-endian 64-bit bit length
    const uint64_t bit_count = sum->byte_count * 8u;
    size_t used = (size_t)(sum->byte_count & 63u);
    sum->block[used] = 0x80u;
    ++used;
    if (used > 56u) {
        for (size_t i = used; i < 64u; ++i) { sum->block[i] = 0u; }
        compress_block(sum->words, sum->block);
        used = 0u;
    }
    for (size_t i = used; i < 56u; ++i) { sum->block[i] = 0u; }
    for (size_t i = 0u; i < 8u; ++i) {
        const unsigned shift = (unsigned)(56u - 8u * i);
        sum->block[56u + i] = (uint8_t)(bit_count >> shift);
    }
    compress_block(sum->words, sum->block);
    for (size_t i = 0u; i < 64u; ++i) {
        const unsigned shift = (unsigned)(28u - 4u * (i & 7u));
        text[i] = hex_digit((sum->words[i / 8u] >> shift) & 0xFu);
    }
    text[64] = '\0';
}
