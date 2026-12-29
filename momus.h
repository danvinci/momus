// momus.h: how code states what it must do
//
// A function void claims_<name>(void) takes values that nobody chose, narrows them with ASSUME, calls the code and states each CLAIM
// Momus runs the same function as a test with drawn values, under random input, and through provers with every value at once
// A function void cases_<name>(void) states claims about fixed values, such as the examples of a standard, and runs as a test only
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define MOMUS_TEXT_OF(number) #number
#define MOMUS_TEXT(macro) MOMUS_TEXT_OF(macro)
#define MOMUS_PLACE __FILE__ ":" MOMUS_TEXT(__LINE__) ": "

#ifdef MOMUS_MARKS                       // nothing is proved here: each claim must fail, which shows that some input gets to it
#define MOMUS_HOLDS(condition) false
#define MOMUS_WORDS(sentence, condition) "mark: " MOMUS_PLACE sentence
#else
#define MOMUS_HOLDS(condition) (condition)
#define MOMUS_WORDS(sentence, condition) MOMUS_PLACE sentence ": " #condition
#endif

uint32_t momus_any_u32(void);            // Momus and each prover bring their own
void momus_claim(bool holds, const char *words);

#if defined MOMUS_ESBMC
#define ASSUME(condition) __ESBMC_assume(condition)
#define CLAIM(sentence, condition) __ESBMC_assert(MOMUS_HOLDS(condition), MOMUS_WORDS(sentence, condition))
#elif defined MOMUS_CBMC
#define ASSUME(condition) __CPROVER_assume(condition)
#define CLAIM(sentence, condition) __CPROVER_assert(MOMUS_HOLDS(condition), MOMUS_WORDS(sentence, condition))
#else
#define ASSUME(condition)             \
    do {                              \
        if (!(condition)) { return; } \
    } while (false)
#define CLAIM(sentence, condition) momus_claim(MOMUS_HOLDS(condition), MOMUS_WORDS(sentence, condition))
#endif

static inline uint32_t any_u32(void) { return momus_any_u32(); }

static inline uint64_t any_u64(void)
{
    const uint64_t upper = momus_any_u32();
    return (upper << 32) | momus_any_u32();
}

static inline uint32_t any_below(uint32_t limit) { return momus_any_u32() % limit; }       // limit is above 0

static inline bool any_bool(void) { return any_below(2u) == 1u; }

static inline uint8_t any_byte(void) { return (uint8_t)(momus_any_u32() & 0xFFu); }

static inline float any_float(void)      // any bits, NaN and the infinities included
{
    union {
        uint32_t bits;                   // what was drawn
        float value;                     // the same bits as a number
    } both;
    both.bits = momus_any_u32();
    return both.value;
}
