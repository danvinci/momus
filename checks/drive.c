// drive.c: the program around the claims of one module; the check that builds it names them in CLAIMS(X) and CASES(X)
#include "momus.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef void (*function_t)(void);
#define DECLARE(name) void name(void);
#define ENTRY(name) name,
CLAIMS(DECLARE)
CASES(DECLARE)
static const function_t ALL_CLAIMS[] = { CLAIMS(ENTRY) NULL };
static unsigned long claims_checked;
static unsigned long claims_broken;

#ifdef MOMUS_RANDOM
static const uint8_t *next_bytes;
static size_t bytes_left;

void momus_claim(bool holds, const char *words)
{
    ++claims_checked;
    if (holds) { return; }
    ++claims_broken;
    (void)fprintf(stderr, "%s\n", words);
    abort();
}

uint32_t momus_any_u32(void)
{
    uint32_t value = 0u;
    const size_t count = bytes_left < sizeof value ? bytes_left : sizeof value;
    if (count > 0u) { (void)memcpy(&value, next_bytes, count); }
    next_bytes += count;
    bytes_left -= count;
    return value;
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size);
int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    for (const function_t *claims = ALL_CLAIMS; *claims != NULL; ++claims) {
        next_bytes = data;
        bytes_left = size;
        (*claims)();
    }
    return 0;
}
#else
#define ROUNDS 100000
#define LINES_MAX 9ul
#define SMALL_VALUES 11u
static const function_t ALL_CASES[] = { CASES(ENTRY) NULL };
static uint32_t dice = 1u;

void momus_claim(bool holds, const char *words)
{
    ++claims_checked;
    if (holds) { return; }
    if (claims_broken < LINES_MAX) { (void)printf("%s\n", words); }
    ++claims_broken;
}

uint32_t momus_any_u32(void)
{
    dice ^= dice << 13;
    dice ^= dice >> 17;
    dice ^= dice << 5;
    const uint32_t kind = dice & 0xFFu;                      // small values and the largest one meet the limits more often
    if (kind == 1u) { return UINT32_MAX; }
    return kind % 8u == 0u ? (dice >> 8) % SMALL_VALUES : dice;
}

int main(void)
{
    for (const function_t *one = ALL_CASES; *one != NULL; ++one) { (*one)(); }
    for (int round = 0; round < ROUNDS; ++round) {
        for (const function_t *claims = ALL_CLAIMS; *claims != NULL; ++claims) { (*claims)(); }
    }
    (void)printf("%lu claims checked, %lu broken\n", claims_checked, claims_broken);
    return claims_checked > 0u && claims_broken == 0u ? 0 : 1;
}
#endif
