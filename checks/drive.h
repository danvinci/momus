// drive.h: how a check links drive.c to the objects that another check has built, and how it reads what the finished program says
#pragma once
#include "read.h"
#include <inttypes.h>
#include <stdio.h>
#include <string.h>

#define DRIVE_TEST_ROUNDS 100000        // of drawn values, each of which calls every function once
#define DRIVE_MEMORY_ROUNDS 5000        // the same for the memory checker, and for the count of what the claims reach
#define DRIVE_RUNS 20000                // of random input, each of which calls every function once

#define DRIVE_PROFILE "-fprofile-instr-generate=/out/raw"        // where a program that clang has built leaves what it has reached

typedef enum {
    DRIVE_TEST = 1,                     // the cases once, then the claims with drawn values
    DRIVE_MEMORY,                       // the same with fewer rounds
    DRIVE_RANDOM,                       // the claims alone under libFuzzer, which says words of its own before the tally
} drive_t;

typedef struct {
    uint64_t rounds;                    // how often the claims were called
    uint64_t broken;                    // how many claims did not hold
    const char *idle;                   // the first function that has checked no claim, or NULL
} tally_t;

// the files that a program needs: the module's code, then the others that it calls, then its claims, then NULL
static inline const char *drive_file(const module_t *module, size_t index)
{
    size_t others = 0u;
    while (module->others[others] != NULL) { ++others; }
    if (index == 0u) { return module->code; }
    if (index <= others) { return module->others[index - 1u]; }
    return index == others + 1u ? module->claims : NULL;
}

static inline size_t drive_count_files(const module_t *module)
{
    size_t count = 0u;
    while (drive_file(module, count) != NULL) { ++count; }
    return count;
}

// the header that belongs to the code, such as src/run.h to src/run.c, because functions in it are code of the module too; NULL without one
static inline const file_t *drive_find_header(const module_t *module)
{
    const size_t count = strlen(module->code);
    for (size_t i = 0u; i < module->file_count; ++i) {
        const char *path = module->files[i].path;
        if (strlen(path) == count && memcmp(path, module->code, count - 1u) == 0 && path[count - 1u] == 'h') { return &module->files[i]; }
    }
    return NULL;
}

typedef struct {
    char path[48];                      // such as /out/0.o, by the place of the file in drive_file
} object_t;

static inline void drive_name_object(object_t *object, const char *folder, size_t index)
{
    (void)snprintf(object->path, sizeof object->path, "%s%zu.o", folder, index);
}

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

#define DRIVE_TEXT_OF(number) #number
#define DRIVE_TEXT(macro) DRIVE_TEXT_OF(macro)

// adds drive.c and the objects in /before behind the compiler and its options; they become /out/program
static inline void drive_link(step_t *step, const module_t *module, drive_t drive)
{
    static const char *const NO_NAMES[] = { NULL };
    static const char *const MODES[] = {
        [DRIVE_TEST] = "#define ROUNDS " DRIVE_TEXT(DRIVE_TEST_ROUNDS) "u\n",
        [DRIVE_MEMORY] = "#define ROUNDS " DRIVE_TEXT(DRIVE_MEMORY_ROUNDS) "u\n",
        [DRIVE_RANDOM] = "#define MOMUS_RANDOM\n",
    };
    const size_t file_count = drive_count_files(module);
    drive_bring_names(step, "#define CASES(X)", drive == DRIVE_RANDOM ? NO_NAMES : module->cases_names);
    drive_bring_names(step, "#define CLAIMS(X)", module->claims_names);
    drive_bring(step, MODES[drive]);
    drive_bring(step, "#include \"/momus/drive.c\"\n");
    words_add(&step->words, "/out/brought.c", "");
    for (size_t i = 0u; i < file_count; ++i) {
        object_t object;
        drive_name_object(&object, "/before/", i);
        words_add(&step->words, object.path, "");
    }
    words_add(&step->words, "-lm", "");
    words_add(&step->words, "-o", "");
    words_add(&step->words, "/out/program", "");
}

// a module without a function to call has no program, and so no answer
static inline bool drive_has_work(const module_t *module, drive_t drive)
{
    if (module->claims == NULL) { return false; }
    return module->claims_names[0] != NULL || (drive != DRIVE_RANDOM && module->cases_names[0] != NULL);
}

static inline bool drive_skip_names(piece_t *rest, const char *const *names, tally_t *tally)
{
    for (size_t i = 0u; names[i] != NULL; ++i) {
        uint64_t checked = 0u;
        if (!read_skip(rest, names[i]) || !read_skip(rest, " ")) { return false; }
        if (!read_number(rest, &checked) || !read_skip(rest, "\n")) { return false; }
        if (checked == 0u && tally->idle == NULL) { tally->idle = names[i]; }
    }
    return true;
}

// true when the program ends with one whole tally, with every function of the module by its name and in order; only libFuzzer may speak before it
static inline bool drive_read_tally(const module_t *module, drive_t drive, const ended_t *ended, tally_t *tally)
{
    static const char BEGIN[] = "checked claims in ";
    piece_t rest = { .text = ended->said, .count = ended->said_count };
    piece_t before;
    *tally = (tally_t){ .rounds = 0u, .broken = 0u, .idle = NULL };
    const bool has_begun = drive == DRIVE_RANDOM ? read_until(&rest, BEGIN, &before) : read_skip(&rest, BEGIN);
    if (!has_begun || !read_number(&rest, &tally->rounds) || !read_skip(&rest, " rounds\n")) { return false; }
    if (drive != DRIVE_RANDOM && !drive_skip_names(&rest, module->cases_names, tally)) { return false; }
    if (!drive_skip_names(&rest, module->claims_names, tally)) { return false; }
    return read_number(&rest, &tally->broken) && read_skip(&rest, " broken\n") && rest.count == 0u;
}

// what a report of clang's sanitizers calls the fault; false when there is no report
static inline bool drive_find_fault(const piece_t *said, piece_t *fault)
{
    piece_t rest = *said;
    piece_t before;
    if (read_until(&rest, "runtime error: ", &before)) { return read_line(&rest, fault); }
    if (!read_until(&rest, "SUMMARY: AddressSanitizer: ", &before) || !read_line(&rest, fault)) { return false; }
    piece_t words = *fault;
    if (read_until(&words, " /", &before) || read_until(&words, " (", &before)) { *fault = before; }        // its own idea of the place
    return true;
}

// the innermost place inside the project that a report names, or an empty path and line 0
static inline void drive_find_place(const piece_t *said, piece_t *path, uint32_t *line)
{
    piece_t rest = *said;
    piece_t row;
    piece_t before;
    *path = (piece_t){ .text = "", .count = 0u };
    *line = 0u;
    while (read_line(&rest, &row)) {
        if (read_until(&row, " /project/", &before) && read_place(&row, path, line)) { return; }
    }
}

// notes each claim that drive.c has told as broken, with the values that were drawn for it
static inline bool drive_note_claims(const ended_t *ended, findings_t *findings)
{
    piece_t rest = { .text = ended->said, .count = ended->said_count };
    piece_t row;
    piece_t path;
    uint32_t line = 0u;
    bool has_broken = false;
    while (read_line(&rest, &row)) {
        if (!read_place(&row, &path, &line) || !read_skip(&row, ": error: ")) { continue; }
        read_note(findings, path.text, path.count, line, row.text, row.count);
        has_broken = true;
    }
    return has_broken;
}

// notes the fault that a sanitizer has reported, and behind it the values that were drawn for it
static inline bool drive_note_report(const ended_t *ended, findings_t *findings)
{
    piece_t rest = { .text = ended->said, .count = ended->said_count };
    piece_t fault;
    piece_t path;
    piece_t row;
    uint32_t line = 0u;
    if (!drive_find_fault(&rest, &fault)) { return false; }
    drive_find_place(&rest, &path, &line);
    read_note(findings, path.text, path.count, line, fault.text, fault.count);
    while (read_line(&rest, &row)) {
        if (read_begins(&row, "values ")) { read_note(findings, path.text, path.count, line, row.text, row.count); }
    }
    return true;
}

static inline uint64_t drive_least(drive_t drive)
{
    if (drive == DRIVE_RANDOM) { return DRIVE_RUNS; }
    return drive == DRIVE_TEST ? DRIVE_TEST_ROUNDS : DRIVE_MEMORY_ROUNDS;
}

// a pass needs code 0 and, as the last words, a tally in which every function has checked a claim and none is broken
static inline check_state_t drive_read_end(const module_t *module, drive_t drive, const ended_t *ended, findings_t *findings)
{
    tally_t tally;
    const bool is_whole = drive_read_tally(module, drive, ended, &tally);
    if (is_whole && tally.idle != NULL) {
        char words[FINDING_WORDS];
        (void)snprintf(words, sizeof words, "%s has checked no claim in %" PRIu64 " rounds", tally.idle, tally.rounds);
        read_note(findings, module->claims, strlen(module->claims), 0u, words, strlen(words));
    }
    if (ended->code == 0) {
        const bool is_clean = is_whole && tally.idle == NULL && tally.broken == 0u;
        return is_clean && tally.rounds >= drive_least(drive) ? CHECK_PASSED : CHECK_NO_ANSWER;
    }
    if (ended->code != 1) { return CHECK_NO_ANSWER; }
    const bool has_broken = drive_note_claims(ended, findings);
    const bool has_report = drive_note_report(ended, findings);
    return has_broken || has_report ? CHECK_FOUND : CHECK_NO_ANSWER;
}
