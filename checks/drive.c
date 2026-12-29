// drive.c: the program around the claims of one module; whoever builds it names them in CLAIMS(X) and CASES(X)
// It calls the claims with drawn values as often as ROUNDS says, or under random input when MOMUS_RANDOM is defined, and speaks on stderr only
// It tells a broken claim as src/x_claims.c:12: error: sentence: condition, and after it the values that were drawn for it
// Its last words are a tally, and a program that ends without one has not looked, whatever its return code is
#include "momus.h"
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    const char *name;                    // as the claims file spells it
    void (*run)(void);                   // the function itself
} function_t;

#define DECLARE(name) void name(void);
#define ENTRY(name) { #name, name },
#define ONE_MORE(name) +1u
CLAIMS(DECLARE)
CASES(DECLARE)
static const function_t FUNCTIONS[] = { CASES(ENTRY) CLAIMS(ENTRY) { NULL, NULL } };
#define FUNCTION_COUNT (sizeof FUNCTIONS / sizeof FUNCTIONS[0] - 1u)
#define CASE_COUNT ((size_t)(0u CASES(ONE_MORE)))

#define VALUES_MAX 500u                  // as many as fit into the longest random input
#define VALUES_LINE 20u                  // so few that one finding holds the line
#define TOLD_MAX 9u

static uint64_t rounds;                  // how often the claims were called
static uint64_t broken;                  // how many claims did not hold
static uint64_t checked[FUNCTION_COUNT + 1u];      // claims of each function, in the order of FUNCTIONS
static size_t now;                       // the place in FUNCTIONS of the one that runs
static uint32_t values[VALUES_MAX];      // what it has drawn since it was called
static size_t value_count;               // how many it has drawn, also those that had no room
static const char *told[TOLD_MAX];       // the broken claims that were told, each of them once
static size_t told_count;                // how many stand in told

static uint32_t next_value(void);        // drawn below in one of two ways

uint32_t momus_any_u32(void)
{
    const uint32_t value = next_value();
    if (value_count < VALUES_MAX) { values[value_count] = value; }
    ++value_count;
    return value;
}

// leaves out the zeros at the end, because random input that has run out gives nothing else
static void tell_values(const char *place, int place_count, const char *mark)
{
    size_t count = value_count < VALUES_MAX ? value_count : VALUES_MAX;
    while (count > 1u && values[count - 1u] == 0u) { --count; }
    for (size_t from = 0u; from < count; from += VALUES_LINE) {
        const size_t end = count - from < VALUES_LINE ? count : from + VALUES_LINE;
        (void)fprintf(stderr, "%.*s%svalues %zu to %zu:", place_count, place, mark, from + 1u, end);
        for (size_t i = from; i < end; ++i) { (void)fprintf(stderr, " %" PRIu32, values[i]); }
        (void)fprintf(stderr, "\n");
    }
}

static bool is_told(const char *words)
{
    for (size_t i = 0u; i < told_count; ++i) {
        if (told[i] == words) { return true; }
    }
    return told_count == TOLD_MAX;
}

void momus_claim(bool holds, const char *words)
{
    ++checked[now];
    if (holds) { return; }
    ++broken;
    if (is_told(words)) { return; }
    told[told_count] = words;
    ++told_count;
    const char *sentence = strstr(words, ": ") + 2;        // momus.h writes file:line: in front of each sentence
    const int place_count = (int)(sentence - words);
    (void)fprintf(stderr, "%.*serror: %s\n", place_count, words, sentence);
    tell_values(words, place_count, "error: ");
#ifdef MOMUS_RANDOM
    _Exit(1);                                              // at once, before the changed state of the module can break more
#endif
}

static void run_function(size_t index)
{
    now = index;
    value_count = 0u;
    FUNCTIONS[index].run();
}

static void tell_tally(void)
{
    (void)fprintf(stderr, "checked claims in %" PRIu64 " rounds\n", rounds);
    for (size_t i = 0u; i < FUNCTION_COUNT; ++i) { (void)fprintf(stderr, "%s %" PRIu64 "\n", FUNCTIONS[i].name, checked[i]); }
    (void)fprintf(stderr, "%" PRIu64 " broken\n", broken);
    value_count = 0u;                                      // a leak that is found after the tally belongs to no round
}

#ifdef __SANITIZE_ADDRESS__
#include <sanitizer/common_interface_defs.h>

const char *__asan_default_options(void);
const char *__asan_default_options(void) { return "handle_abort=1:external_symbolizer_path=/usr/bin/llvm-symbolizer"; }

const char *__ubsan_default_options(void);
const char *__ubsan_default_options(void) { return "print_stacktrace=1"; }

static void tell_values_at_death(void) { tell_values("", 0, ""); }
#endif

#ifdef MOMUS_RANDOM
static const uint8_t *next_bytes;        // what is left of the input
static size_t bytes_left;                // how many bytes that is

static uint32_t next_value(void)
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
    if (rounds == 0u) {
        __sanitizer_set_death_callback(tell_values_at_death);        // now, because libFuzzer has just set its own
        (void)atexit(tell_tally);
    }
    for (size_t i = CASE_COUNT; i < FUNCTION_COUNT; ++i) {           // each function reads the input from its first byte
        next_bytes = data;
        bytes_left = size;
        run_function(i);
    }
    ++rounds;
    return 0;
}
#else
#define SMALL_VALUES 11u
static uint32_t dice = 1u;

static uint32_t next_value(void)
{
    dice ^= dice << 13;
    dice ^= dice >> 17;
    dice ^= dice << 5;
    const uint32_t kind = dice & 0xFFu;                              // small values and the largest one meet the limits more often
    if (kind == 1u) { return UINT32_MAX; }
    return kind % 8u == 0u ? (dice >> 8) % SMALL_VALUES : dice;
}

int main(void)
{
#ifdef __SANITIZE_ADDRESS__
    __sanitizer_set_death_callback(tell_values_at_death);
#endif
    for (size_t i = 0u; i < CASE_COUNT; ++i) { run_function(i); }
    while (rounds < ROUNDS) {
        for (size_t i = CASE_COUNT; i < FUNCTION_COUNT; ++i) { run_function(i); }
        ++rounds;
    }
    tell_tally();
    bool is_each_checked = FUNCTION_COUNT > 0u;
    for (size_t i = 0u; i < FUNCTION_COUNT; ++i) { is_each_checked = is_each_checked && checked[i] > 0u; }
    return is_each_checked && broken == 0u ? 0 : 1;
}
#endif
