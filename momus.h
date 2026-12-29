// momus.h: what critical C says about itself
// CLAIM states in words and as a condition what must hold; the tests, random input and the provers all read the same claims
// ASSUME narrows what a proof starts from, and MARK asks for an input that gets there; both stand in proofs only
#pragma once
#include <stdbool.h>

#define MOMUS_TEXT_OF(number) #number
#define MOMUS_TEXT(macro) MOMUS_TEXT_OF(macro)
#define MOMUS_PLACE __FILE__ ":" MOMUS_TEXT(__LINE__) ": "

#ifdef MOMUS_PROOF
#ifdef MOMUS_CBMC
#define ASSUME(condition) __CPROVER_assume(condition)
#define MOMUS_ASSERT(condition, words) __CPROVER_assert(condition, words)
#else
#define ASSUME(condition) __ESBMC_assume(condition)
#define MOMUS_ASSERT(condition, words) __ESBMC_assert(condition, words)
#endif
#ifdef MOMUS_MARKS                       // nothing is proved: each assertion must fail, which shows that some input gets there
#define CLAIM(sentence, condition) MOMUS_ASSERT(false, "mark: " MOMUS_PLACE sentence)
#define MARK(condition) MOMUS_ASSERT(!(condition), "mark: " MOMUS_PLACE #condition)
#else
#define CLAIM(sentence, condition) MOMUS_ASSERT(condition, MOMUS_PLACE sentence ": " #condition)
#define MARK(condition) (void)0
#endif
bool nondet_bool(void);                  // a bool left unset could hold any byte

#else
#include <stdio.h>
#ifdef MOMUS_RANDOM                      // random input stops at the first broken claim, and its last input shows how to get there
#include <stdlib.h>
#define CLAIM(sentence, condition) ((condition) ? (void)0 : ((void)fprintf(stderr, "%s%s: %s\n", MOMUS_PLACE, sentence, #condition), abort()))
#else
#define MOMUS_LINES_MAX 9ul              // broken claims that a test prints; it counts them all
extern unsigned long momus_claims_checked;
extern unsigned long momus_claims_failed;
#define CLAIM(sentence, condition) \
    (++momus_claims_checked,       \
     (condition) ? (void)0 : (void)(momus_claims_failed++ < MOMUS_LINES_MAX && printf("%s%s: %s\n", MOMUS_PLACE, sentence, #condition) < 0))
#endif
#endif
