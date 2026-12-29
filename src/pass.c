// src/pass.c: hashes version, image, command words and files with length prefixes
#include "pass.h"
#include <string.h>

static void add_count(sha256_t *restrict sum, uint64_t count)
{
    uint8_t bytes[8];
    for (size_t i = 0u; i < 8u; ++i) {
        const unsigned shift = (unsigned)(56u - 8u * i);
        bytes[i] = (uint8_t)(count >> shift);
    }
    sha256_add(sum, bytes, sizeof bytes);
}

static void add_bytes(sha256_t *restrict sum, const void *restrict bytes, size_t size)
{
    add_count(sum, (uint64_t)size);
    sha256_add(sum, bytes, size);
}

static void add_text(sha256_t *restrict sum, const char *restrict text)
{
    add_bytes(sum, text, strlen(text));
}

void pass_key(const pass_inputs_t *restrict inputs, char key[SHA256_TEXT])
{
    sha256_t sum;
    sha256_start(&sum);
    add_text(&sum, inputs->version);
    add_text(&sum, inputs->image);
    add_count(&sum, (uint64_t)inputs->word_count);
    for (size_t i = 0u; i < inputs->word_count; ++i) { add_text(&sum, inputs->words[i]); }
    add_count(&sum, (uint64_t)inputs->file_count);
    for (size_t i = 0u; i < inputs->file_count; ++i) {
        add_text(&sum, inputs->files[i].path);
        add_bytes(&sum, inputs->files[i].content, inputs->files[i].size);
    }
    sha256_finish(&sum, key);
}
