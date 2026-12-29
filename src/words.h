// words.h: the words that start one program, kept in memory of a fixed size
#pragma once
#include <stdbool.h>
#include <stddef.h>

#define WORDS_MAX 512u
#define WORDS_BYTES 32768u

typedef struct {
    size_t count;                   // how many words there are
    size_t used;                    // how many bytes of text they take
    bool is_full;                   // a word had no room, so this list starts nothing
    size_t starts[WORDS_MAX];       // where each word begins in text
    char text[WORDS_BYTES];         // the words, each with a zero behind it
} words_t;

void words_clear(words_t *words);

// adds one word made of two texts, such as "-I" and a folder
void words_add(words_t *words, const char *first, const char *second);

// adds each word of a list that ends with NULL
void words_add_all(words_t *words, const char *const *list);

// the word at that place, or NULL behind the last one
__attribute__((warn_unused_result)) const char *words_at(const words_t *words, size_t index);
