#include "words.h"
#include <string.h>

void words_clear(words_t *words)
{
    words->count = 0u;
    words->used = 0u;
    words->is_full = false;
}

void words_add(words_t *words, const char *first, const char *second)
{
    const size_t first_count = strlen(first);
    const size_t second_count = strlen(second);
    const size_t room = WORDS_BYTES - words->used;
    if (words->is_full || words->count == WORDS_MAX || first_count >= room || second_count >= room - first_count) {
        words->is_full = true;
        return;
    }
    char *place = &words->text[words->used];
    (void)memcpy(place, first, first_count + 1u);          // its zero goes again with the next line
    (void)memcpy(place + first_count, second, second_count + 1u);
    words->starts[words->count] = words->used;
    ++words->count;
    words->used += first_count + second_count + 1u;
}

void words_add_all(words_t *words, const char *const *list)
{
    for (size_t i = 0u; list[i] != NULL; ++i) { words_add(words, list[i], ""); }
}

const char *words_at(const words_t *words, size_t index)
{
    return index < words->count ? &words->text[words->starts[index]] : NULL;
}
