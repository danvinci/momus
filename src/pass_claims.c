// src/pass_claims.c: the calls that pass_key makes to the hash, and one key from the real hash
#include "momus.h"
#include "pass.h"
#include <string.h>

// pass.c calls the three names of sha256.h, which stand in below, so the real hash is built here under other names
void real_start(sha256_t *sum);
void real_add(sha256_t *sum, const void *bytes, size_t count);
void real_finish(sha256_t *sum, char text[SHA256_TEXT]);
#define sha256_start real_start
#define sha256_add real_add
#define sha256_finish real_finish
#include "sha256.c"                      // NOLINT(bugprone-suspicious-include): the real hash has to stand in this program under other names
#undef sha256_start
#undef sha256_add
#undef sha256_finish

void cases_pass_real_hash(void);
void claims_pass_calls(void);

#define WORDS_MAX 3u
#define FILES_MAX 3u
// start, version, image, number of words, words, number of files, files, finish
#define CALLS_MAX (1u + 2u + 2u + 1u + 2u * WORDS_MAX + 1u + 4u * FILES_MAX + 1u)

typedef enum { CALL_START, CALL_NUMBER, CALL_BYTES, CALL_FINISH } call_kind_t;

typedef struct {
    call_kind_t kind;    // what the call does
    const void *place;   // where its bytes or its key stand, NULL for a start and a number
    uint64_t number;     // the number itself, or how many bytes stand at place
} call_t;

static call_t wanted[CALLS_MAX];        // the calls that pass_key has to make, in order
static size_t wanted_count;             // how many stand in wanted
static size_t made_count;               // how many of them it has made
static const sha256_t *started;         // the hash that the start was given
static bool is_real;                    // whether the calls go to the real hash

static void want(call_kind_t kind, const void *place, uint64_t number)
{
    wanted[wanted_count] = (call_t){ .kind = kind, .place = place, .number = number };
    ++wanted_count;
}

// a text and a content stand behind their length
static void want_bytes(const void *bytes, size_t size)
{
    want(CALL_NUMBER, NULL, size);
    want(CALL_BYTES, bytes, size);
}

static void take(const sha256_t *sum, call_kind_t kind, const void *place, uint64_t number)
{
    CLAIM("pass_key makes no call more than it has to", made_count < wanted_count);
    if (made_count >= wanted_count) { return; }
    const call_t *next = &wanted[made_count];
    ++made_count;
    CLAIM("every call goes to the one hash that was started", sum == started);
    CLAIM("each call comes in its turn", kind == next->kind);
    CLAIM("each text and content is hashed from its own place, and the key is written to its own", place == next->place);
    CLAIM("each number and size reaches the hash whole", number == next->number);
}

void sha256_start(sha256_t *sum)
{
    started = sum;
    if (is_real) { real_start(sum); }
    else { take(sum, CALL_START, NULL, 0u); }
}

void sha256_add(sha256_t *sum, const void *bytes, size_t count)
{
    if (is_real) {
        real_add(sum, bytes, count);
    } else if (made_count < wanted_count && wanted[made_count].kind == CALL_NUMBER && count == 8u) {
        const uint8_t *next = (const uint8_t *)bytes;
        uint64_t number = 0u;
        for (size_t i = 0u; i < 8u; ++i) { number = (number << 8) | next[i]; }
        take(sum, CALL_NUMBER, NULL, number);
    } else {
        take(sum, CALL_BYTES, bytes, count);
    }
}

void sha256_finish(sha256_t *sum, char text[SHA256_TEXT])
{
    if (is_real) { real_finish(sum, text); }
    else { take(sum, CALL_FINISH, text, 0u); }
}

void claims_pass_calls(void)
{
    static const uint8_t CONTENTS[FILES_MAX][8] = { { 0u } };    // a place for each content, as long as a number in case one is taken for it
    const char *const words[WORDS_MAX] = { "cc", "", "-std=c17" };
    const file_t files[FILES_MAX] = {
        { .path = "momus.h", .content = CONTENTS[0], .size = (size_t)any_u64() },
        { .path = "src/a.c", .content = CONTENTS[1], .size = (size_t)any_u64() },
        { .path = "src/a.h", .content = CONTENTS[2], .size = (size_t)any_u64() },
    };
    // every pair of counts in turn, so that a proof meets each count as a constant and every loop ends
    for (size_t word_count = 0u; word_count <= WORDS_MAX; ++word_count) {
        for (size_t file_count = 0u; file_count <= FILES_MAX; ++file_count) {
            const pass_inputs_t inputs = {
                .version = "1.0", .image = "image", .words = words, .word_count = word_count, .files = files, .file_count = file_count,
            };
            char key[SHA256_TEXT];
            wanted_count = 0u;
            made_count = 0u;
            want(CALL_START, NULL, 0u);
            want_bytes(inputs.version, strlen(inputs.version));
            want_bytes(inputs.image, strlen(inputs.image));
            want(CALL_NUMBER, NULL, word_count);
            for (size_t i = 0u; i < word_count; ++i) { want_bytes(words[i], strlen(words[i])); }
            want(CALL_NUMBER, NULL, file_count);
            for (size_t i = 0u; i < file_count; ++i) {
                want_bytes(files[i].path, strlen(files[i].path));
                want_bytes(files[i].content, files[i].size);
            }
            want(CALL_FINISH, key, 0u);
            pass_key(&inputs, key);
            CLAIM("pass_key leaves out no call", made_count == wanted_count);
        }
    }
}

void cases_pass_real_hash(void)
{
    static char long_text[301];    // 300 bytes, more than 8 bits can count, and the end of the string
    (void)memset(long_text, 'x', sizeof long_text - 1u);
    const char *const words[3] = { "gcc", long_text, "-O2" };
    const file_t files[3] = {
        { .path = "momus.h", .content = NULL, .size = 0u },
        { .path = "src/a.c", .content = (const uint8_t *)long_text, .size = sizeof long_text - 1u },
        { .path = "src/a.h", .content = (const uint8_t *)"#pragma once\n", .size = 13u },
    };
    const pass_inputs_t inputs = { .version = "1.0", .image = "image", .words = words, .word_count = 3u, .files = files, .file_count = 3u };
    char key[SHA256_TEXT];
    is_real = true;
    pass_key(&inputs, key);
    is_real = false;
    // from coreutils sha256sum, over each text and content behind its length and each list behind its number, in 8 bytes, the highest first
    CLAIM("the key is the SHA-256 of all inputs in this order and form",
          strcmp(key, "466d1868372729cf7a562a2e82db7475c7d07a0b3491eb51c5f4ab4fc83bd86b") == 0);
}
