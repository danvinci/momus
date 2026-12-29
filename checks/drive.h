// drive.h: how a check builds drive.c around a module, and how it reads what the finished program says
#pragma once
#include "read.h"
#include <inttypes.h>
#include <stdio.h>
#include <string.h>

#define DRIVE_RUNS 100000              // of random input, which calls every function once in each

typedef enum {
    DRIVE_DRAWN = 1,                    // the cases once, then the claims with drawn values
    DRIVE_RANDOM,                       // the claims alone under libFuzzer, which says words of its own before the tally
} drive_t;

typedef struct {
    uint64_t rounds;                    // how often the claims were called
    uint64_t broken;                    // how many claims did not hold
    const char *idle;                   // the first function that has checked no claim, or NULL
} tally_t;

static inline void drive_bring(step_t *step, const char *text)
{
    const size_t count = strlen(text);
    if (count > BROUGHT_BYTES - step->brought_count) {
        step->words.is_full = true;     // so the runner starts nothing
        return;
    }
    (void)memcpy(&step->brought[step->brought_count], text, count);
    step->brought_count += count;
}

static inline void drive_bring_names(step_t *step, const char *head, const char *const *names)
{
    drive_bring(step, head);
    for (size_t i = 0u; names[i] != NULL; ++i) {
        drive_bring(step, " X(");
        drive_bring(step, names[i]);
        drive_bring(step, ")");
    }
    drive_bring(step, "\n");
}

// adds the files of the program behind the compiler and its options; it becomes /out/program
static inline void drive_add(step_t *step, const module_t *module, drive_t drive)
{
    static const char *const NO_NAMES[] = { NULL };
    drive_bring_names(step, "#define CASES(X)", drive == DRIVE_DRAWN ? module->cases_names : NO_NAMES);
    drive_bring_names(step, "#define CLAIMS(X)", module->claims_names);
    if (drive == DRIVE_RANDOM) { drive_bring(step, "#define MOMUS_RANDOM\n"); }
    drive_bring(step, "#include \"/momus/drive.c\"\n");
    words_add(&step->words, module->code, "");
    words_add_all(&step->words, module->others);
    words_add(&step->words, module->claims, "");
    words_add(&step->words, "/out/brought.c", "");
    words_add(&step->words, "-lm", "");
    words_add(&step->words, "-o", "");
    words_add(&step->words, "/out/program", "");
}

// a module without a function to call has no program, and so no answer
static inline bool drive_has_work(const module_t *module, drive_t drive)
{
    if (module->claims == NULL) { return false; }
    return module->claims_names[0] != NULL || (drive == DRIVE_DRAWN && module->cases_names[0] != NULL);
}

// the first place of a text at or behind from, or said_count when it is not there
static inline size_t drive_find(const ended_t *ended, size_t from, const char *text)
{
    const size_t count = strlen(text);
    for (size_t i = from; i < ended->said_count && ended->said_count - i >= count; ++i) {
        if (memcmp(ended->said + i, text, count) == 0) { return i; }
    }
    return ended->said_count;
}

static inline bool drive_skip(const ended_t *ended, size_t *next, const char *text)
{
    const size_t count = strlen(text);
    if (ended->said_count - *next < count || memcmp(ended->said + *next, text, count) != 0) { return false; }
    *next += count;
    return true;
}

static inline bool drive_skip_number(const ended_t *ended, size_t *next, uint64_t *number)
{
    const size_t from = *next;
    *number = 0u;
    while (*next < ended->said_count && *next - from < 19u && ended->said[*next] >= '0' && ended->said[*next] <= '9') {
        *number = *number * 10u + (uint64_t)(ended->said[*next] - '0');
        ++*next;
    }
    return *next > from;
}

static inline bool drive_skip_names(const ended_t *ended, size_t *next, const char *const *names, tally_t *tally)
{
    for (size_t i = 0u; names[i] != NULL; ++i) {
        uint64_t checked = 0u;
        if (!drive_skip(ended, next, names[i]) || !drive_skip(ended, next, " ")) { return false; }
        if (!drive_skip_number(ended, next, &checked) || !drive_skip(ended, next, "\n")) { return false; }
        if (checked == 0u && tally->idle == NULL) { tally->idle = names[i]; }
    }
    return true;
}

// true when a whole tally stands there, with every function of the module by its name and in order; next is then its end
static inline bool drive_skip_tally(const module_t *module, drive_t drive, const ended_t *ended, size_t *next, tally_t *tally)
{
    *tally = (tally_t){ .rounds = 0u, .broken = 0u, .idle = NULL };
    if (!drive_skip(ended, next, "checked claims in ") || !drive_skip_number(ended, next, &tally->rounds)) { return false; }
    if (!drive_skip(ended, next, " rounds\n")) { return false; }
    if (drive == DRIVE_DRAWN && !drive_skip_names(ended, next, module->cases_names, tally)) { return false; }
    if (!drive_skip_names(ended, next, module->claims_names, tally)) { return false; }
    return drive_skip_number(ended, next, &tally->broken) && drive_skip(ended, next, " broken\n");
}

static inline size_t drive_line_end(const ended_t *ended, size_t from)
{
    const char *end = memchr(ended->said + from, '\n', ended->said_count - from);
    return end == NULL ? ended->said_count : (size_t)(end - ended->said);
}

typedef struct {
    size_t from;                        // where a part of the text begins
    size_t end;                         // the first byte behind it
} span_t;

// what a report of clang's sanitizers calls the fault; false when there is no report
static inline bool drive_find_fault(const ended_t *ended, span_t *fault)
{
    static const char UNDEFINED[] = "runtime error: ";
    static const char SUMMARY[] = "SUMMARY: AddressSanitizer: ";
    const size_t undefined = drive_find(ended, 0u, UNDEFINED);
    if (undefined < ended->said_count) {
        fault->from = undefined + sizeof UNDEFINED - 1u;
        fault->end = drive_line_end(ended, fault->from);
        return true;
    }
    const size_t summary = drive_find(ended, 0u, SUMMARY);
    if (summary == ended->said_count) { return false; }
    fault->from = summary + sizeof SUMMARY - 1u;
    fault->end = drive_line_end(ended, fault->from);
    const size_t file = drive_find(ended, fault->from, " /");        // its own idea of the place, which may lie in the C library
    const size_t address = drive_find(ended, fault->from, " (");
    const size_t place = file < address ? file : address;
    if (place < fault->end) { fault->end = place; }
    return true;
}

// the innermost place inside the project that a report names, or an empty path and line 0
static inline void drive_find_place(const ended_t *ended, span_t *path, uint32_t *line)
{
    static const char FRAME[] = " /project/";
    *path = (span_t){ .from = 0u, .end = 0u };
    *line = 0u;
    const size_t frame = drive_find(ended, 0u, FRAME);
    if (frame == ended->said_count) { return; }
    const size_t from = frame + sizeof FRAME - 1u;
    const size_t end = drive_find(ended, from, ":");
    size_t next = end;
    uint64_t number = 0u;
    if (!drive_skip(ended, &next, ":") || !drive_skip_number(ended, &next, &number)) { return; }
    *path = (span_t){ .from = from, .end = end };
    *line = (uint32_t)number;
}

// notes the fault, and behind it the values that were drawn for it
static inline bool drive_read_report(const ended_t *ended, findings_t *findings)
{
    span_t fault;
    span_t path;
    uint32_t line = 0u;
    if (!drive_find_fault(ended, &fault)) { return false; }
    drive_find_place(ended, &path, &line);
    const char *place = ended->said + path.from;
    const size_t place_count = path.end - path.from;
    read_note(findings, place, place_count, line, ended->said + fault.from, fault.end - fault.from);
    for (size_t from = 0u; from < ended->said_count;) {
        const size_t end = drive_line_end(ended, from);
        size_t next = from;
        if (drive_skip(ended, &next, "values ")) { read_note(findings, place, place_count, line, ended->said + from, end - from); }
        from = end + 1u;
    }
    return true;
}

// a pass needs code 0 and, as the last words, a tally in which every function has checked a claim and none is broken
static inline check_state_t drive_read_end(const module_t *module, drive_t drive, const ended_t *ended, findings_t *findings)
{
    tally_t tally;
    size_t next = drive == DRIVE_RANDOM ? drive_find(ended, 0u, "checked claims in ") : 0u;
    const bool is_whole = drive_skip_tally(module, drive, ended, &next, &tally) && next == ended->said_count;
    if (is_whole && tally.idle != NULL) {
        char words[FINDING_WORDS];
        (void)snprintf(words, sizeof words, "%s has checked no claim in %" PRIu64 " rounds", tally.idle, tally.rounds);
        read_note(findings, module->claims, strlen(module->claims), 0u, words, strlen(words));
    }
    if (ended->code == 0) {
        const uint64_t rounds_least = drive == DRIVE_RANDOM ? DRIVE_RUNS : 1u;
        const bool is_clean = is_whole && tally.idle == NULL && tally.broken == 0u;
        return is_clean && tally.rounds >= rounds_least ? CHECK_PASSED : CHECK_NO_ANSWER;
    }
    if (ended->code != 1) { return CHECK_NO_ANSWER; }
    const bool has_broken = read_compiler(ended, findings) == CHECK_FOUND;
    const bool has_report = drive_read_report(ended, findings);
    return has_broken || has_report ? CHECK_FOUND : CHECK_NO_ANSWER;
}
