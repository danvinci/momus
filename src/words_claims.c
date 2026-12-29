// words_claims.c: a word is kept whole behind the others, or the list is full from then on and starts nothing
#include "momus.h"
#include "words.h"
#include <string.h>

#define PART 3u                                // letters of the longest text that is drawn
#define LIST 3u                                // words of the longest list that is drawn

void claims_add(void);
void claims_list(void);
void cases_limits(void);

static words_t words;

static size_t fill(char text[PART + 1u])       // its length
{
    const uint32_t length = any_below(PART + 1u);
    for (uint32_t i = 0u; i < PART; ++i) { text[i] = (char)('a' + (char)any_below(26u)); }
    text[length] = '\0';
    return length;
}

// a list that is nearly empty or nearly full, with one word in it when it has any
void claims_add(void)
{
    char first[PART + 1u];
    char second[PART + 1u];
    const size_t first_count = fill(first);
    const size_t length = first_count + fill(second);
    const size_t count = any_bool() ? any_below(3u) : WORDS_MAX - any_below(3u);
    const size_t used = any_bool() ? 2u + any_below(3u) : WORDS_BYTES - any_below(2u * PART + 3u);
    const bool was_full = any_bool();
    const bool has_room = !was_full && count < WORDS_MAX && length < WORDS_BYTES - used;
    words.count = count;
    words.used = used;
    words.is_full = was_full;
    words.starts[0] = 0u;
    words.text[0] = 'A';
    words.text[1] = '\0';
    words_add(&words, first, second);

    const char *added = words_at(&words, count);
    const char *earlier = words_at(&words, 0u);
    CLAIM("a list is full once a word has no room, stays so, and is not full otherwise", words.is_full == !has_room);
    if (has_room) {
        CLAIM("a new word stands behind the others, and a zero behind it", added == &words.text[used] && words.count == count + 1u && words.used == used + length + 1u);
        CLAIM("it is the two texts, one behind the other", strncmp(&words.text[used], first, first_count) == 0 && strcmp(&words.text[used + first_count], second) == 0);
    } else {
        CLAIM("a word without room changes nothing else", added == NULL && words.count == count && words.used == used);
    }
    if (count > 0u) {
        CLAIM("the earlier words stay as they are", earlier == words.text && words.text[0] == 'A' && words.text[1] == '\0');
    }
    CLAIM("no word stands behind the last one", words_at(&words, words.count + any_below(3u)) == NULL);
}

void claims_list(void)
{
    char texts[LIST][PART + 1u];
    const char *list[LIST + 1u] = { texts[0], texts[1], texts[2], NULL };
    for (uint32_t i = 0u; i < LIST; ++i) { (void)fill(texts[i]); }
    const uint32_t count = any_below(LIST + 1u);
    const uint32_t any = any_below(LIST);
    list[count] = NULL;
    words.count = any_u32();
    words.used = any_u32();
    words.is_full = any_bool();
    words_clear(&words);
    CLAIM("a list that is cleared is empty, whatever it held", words.count == 0u && words.used == 0u && !words.is_full);
    words_add_all(&words, list);
    const char *word = words_at(&words, any);
    CLAIM("each word of a list is added, and nothing behind its end", words.count == count && !words.is_full);
    CLAIM("the words keep their order", any < count ? word != NULL && strcmp(word, texts[any]) == 0 : word == NULL);
}

void cases_limits(void)
{
    static char block[WORDS_BYTES / 2u];       // with its zero, half of the bytes
    (void)memset(block, 'x', sizeof block - 1u);
    words_clear(&words);
    for (size_t i = 0u; i < WORDS_MAX; ++i) { words_add(&words, "", ""); }
    CLAIM("as many words as fit", !words.is_full && words.count == WORDS_MAX);
    words_add(&words, "", "");
    CLAIM("one word more", words.is_full);
    words_clear(&words);
    words_add(&words, block, "");
    words_add(&words, "", block);
    CLAIM("as many bytes as fit", !words.is_full && words.used == WORDS_BYTES);
    words_add(&words, "", "");
    CLAIM("one byte more", words.is_full && words.count == 2u);
}
