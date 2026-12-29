#include "limits.h"
#include <string.h>

#define PARTS_MAX 4u                           // a kind and its three limits
#define NUMBER_MAX 1000000u                    // larger than any limit that makes sense, and so small that no product overflows
#define MEBIBYTE (1u << 20)
#define MOMUS_PROCESSES 2u                     // Momus, and the process that waits for it

typedef struct {
    size_t start;                              // where it begins in the text
    size_t length;                             // how many bytes, and 0 when the line has no such part
} part_t;

typedef struct {
    part_t parts[PARTS_MAX];                   // the words of the line, without its comment
    size_t count;                              // how many words there are, also when they are more than fit
} line_t;

static const char *const NAMES[KINDS_END] = { "machine", "compilers", "analyzers", "tests", "provers" };
static const char *const MISSING[KINDS_END] = {
    "the line for machine is missing", "the line for compilers is missing", "the line for analyzers is missing",
    "the line for tests is missing", "the line for provers is missing",
};

static bool is_blank(char letter) { return letter == ' ' || letter == '\t'; }

// splits the line that begins at start, and returns the place of its end
static size_t split_line(const char *text, size_t size, size_t start, line_t *line)
{
    bool is_comment = false;
    bool is_inside = false;                    // of a word
    size_t place = start;
    (void)memset(line, 0, sizeof *line);
    while (place < size && text[place] != '\n') {
        is_comment = is_comment || text[place] == '#';
        const bool is_word = !is_comment && !is_blank(text[place]);
        if (is_word && !is_inside) {
            if (line->count < PARTS_MAX) { line->parts[line->count].start = place; }
            ++line->count;
        }
        if (is_word && line->count <= PARTS_MAX) { ++line->parts[line->count - 1u].length; }
        is_inside = is_word;
        ++place;
    }
    return place;
}

static bool is_named(const char *text, const part_t *part, const char *name)
{
    return strlen(name) == part->length && strncmp(&text[part->start], name, part->length) == 0;
}

// false when anything else than digits stands there, or the number is too large
static bool read_number(const char *text, size_t start, size_t length, uint32_t *number)
{
    uint32_t value = 0u;
    for (size_t i = 0u; i < length; ++i) {
        const char letter = text[start + i];
        if (letter < '0' || letter > '9') { return false; }
        value = value * 10u + (uint32_t)(letter - '0');
        if (value > NUMBER_MAX) { return false; }
    }
    *number = value;
    return length > 0u;
}

// a number with a sign behind it, such as 10s; the callers have counted the words of the line, so the part has at least one letter
static bool read_measure(const char *text, const part_t *part, char sign, uint32_t *number)
{
    if (text[part->start + part->length - 1u] != sign) { return false; }
    return read_number(text, part->start, part->length - 1u, number);
}

static bool read_memory(const char *text, const part_t *part, uint64_t *bytes)
{
    uint32_t number = 0u;
    if (read_measure(text, part, 'M', &number)) {
        *bytes = (uint64_t)number * MEBIBYTE;
        return true;
    }
    if (!read_measure(text, part, 'G', &number)) { return false; }
    *bytes = (uint64_t)number * MEBIBYTE * 1024u;
    return true;
}

static const char *read_machine(const char *text, const line_t *line, limits_t *limits)
{
    uint32_t percent = 0u;
    if (line->count != 2u) { return "machine needs its share, such as 50%"; }
    if (!read_measure(text, &line->parts[1], '%', &percent)) { return "machine needs its share, such as 50%"; }
    if (percent == 0u || percent > 100u) { return "a share lies between 1% and 100%"; }
    limits->machine_percent = percent;
    return NULL;
}

static const char *read_kind(const char *text, const line_t *line, limit_t *limit)
{
    limit_t read = { .memory_bytes = 0u, .processes = 0u, .seconds = 0u };
    if (line->count != PARTS_MAX) { return "a kind needs its memory, processes and processor time, such as 512M 16 10s"; }
    if (!read_memory(text, &line->parts[1], &read.memory_bytes)) { return "the memory has to be a number with M or G, such as 512M"; }
    if (!read_number(text, line->parts[2].start, line->parts[2].length, &read.processes)) { return "the processes have to be a number, such as 16"; }
    if (!read_measure(text, &line->parts[3], 's', &read.seconds)) { return "the processor time has to be a number with s, such as 10s"; }
    if (read.memory_bytes == 0u || read.processes == 0u || read.seconds == 0u) { return "a limit of zero lets nothing run"; }
    *limit = read;
    return NULL;
}

// takes one line, and returns what is wrong with it, or NULL
static const char *read_line(const char *text, const line_t *line, limits_t *limits, bool is_there[KINDS_END])
{
    size_t name = 0u;                          // the place in NAMES, which for a kind is its number
    if (line->count == 0u) { return NULL; }
    while (name < KINDS_END && !is_named(text, &line->parts[0], NAMES[name])) { ++name; }
    if (name == KINDS_END) { return "unknown word"; }
    if (is_there[name]) { return "this line stands there twice"; }
    is_there[name] = true;
    return name == 0u ? read_machine(text, line, limits) : read_kind(text, line, &limits->kinds[name]);
}

static const char *find_missing(const bool is_there[KINDS_END])
{
    for (size_t name = 0u; name < KINDS_END; ++name) {
        if (!is_there[name]) { return MISSING[name]; }
    }
    return NULL;
}

bool limits_read(const char *text, size_t size, limits_t *limits, limits_error_t *error)
{
    bool is_there[KINDS_END] = { false };
    const char *message = NULL;
    size_t number = 0u;                        // of the line
    size_t place = 0u;
    (void)memset(limits, 0, sizeof *limits);
    while (place < size && message == NULL) {
        line_t line;
        place = split_line(text, size, place, &line) + 1u;
        ++number;
        message = read_line(text, &line, limits, is_there);
    }
    if (message == NULL) { message = find_missing(is_there); }
    if (message != NULL) { (void)memset(limits, 0, sizeof *limits); }
    *error = (limits_error_t){ .line = message == NULL ? 0u : number, .message = message };
    return message == NULL;
}

const limit_t *limits_of(const limits_t *limits, kind_t kind)
{
    switch (kind) {
    case KIND_COMPILERS:
    case KIND_ANALYZERS:
    case KIND_TESTS:
    case KIND_PROVERS: return &limits->kinds[kind];
    case KIND_NONE:
    default: return NULL;
    }
}

// the memory of one more step stays free, for Momus itself and for what the steps leave in /out
bool limits_share(const limits_t *limits, uint64_t memory_bytes, uint32_t processors, share_t *share)
{
    uint64_t largest_bytes = 1u;
    uint64_t most_processes = 0u;
    for (size_t kind = 0u; kind < KINDS_END; ++kind) {
        const limit_t *limit = &limits->kinds[kind];
        if (limit->memory_bytes > largest_bytes) { largest_bytes = limit->memory_bytes; }
        if (limit->processes > most_processes) { most_processes = limit->processes; }
    }
    const uint64_t share_bytes = memory_bytes / 100u * limits->machine_percent;        // every division here rounds down
    const uint64_t processor_percent = (uint64_t)processors * limits->machine_percent;
    const uint64_t rooms = share_bytes / largest_bytes;
    if (rooms < 2u || processor_percent == 0u) { return false; }
    const uint64_t whole_processors = processor_percent / 100u;
    const uint64_t busy_steps = whole_processors > 0u ? whole_processors : 1u;
    const uint64_t steps = rooms - 1u < busy_steps ? rooms - 1u : busy_steps;
    *share = (share_t){
        .memory_bytes = share_bytes,
        .processor_percent = processor_percent,
        .processes = steps * most_processes + MOMUS_PROCESSES,
        .steps = (uint32_t)steps,
    };
    return true;
}
