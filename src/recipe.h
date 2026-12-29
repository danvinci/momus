// recipe.h: what each check in checks/ tells the runner: which programs to start, and how to read what came back
// A check is a row of steps, each of them one program in a sandbox; a step starts only after the one before it has passed
// A step starts in /project, where it reads the module's files and writes nothing, and finds momus.h and drive.c in /momus
// The tools stand in /usr and /opt, and a program is named by its full path; /tmp is empty for each step
// The steps of one check share /out, which is empty at first; /before holds what the check that it needs has left there, and nobody writes to it
#pragma once
#include "file.h"
#include "limits.h"
#include "run.h"
#include "words.h"
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef enum {
    BAR_CRITICAL = 1,
    BAR_STANDARD,
} bar_t;

typedef struct {
    const char *name;               // as momus.conf names it, such as cortex-m33
    const char *const *processor;   // the words that name it to gcc and clang; NULL ends the list
    uint32_t float_bits;            // the widest float that its hardware takes: 0, 32 or 64
} chip_t;

typedef struct {
    bar_t bar;                      // critical or standard, from its unit
    const chip_t *chip;             // NULL when the code runs on a PC
    const file_t *files;            // its code, its claims, and all that these two include, sorted by path
    size_t file_count;              // how many files
    const char *code;               // the path of its .c file, such as src/run.c
    const char *claims;             // the path of its claims, such as src/run_claims.c, or NULL
    const char *const *others;      // the .c files that it calls and its claims do not stand in for; NULL ends the list
    const char *const *claims_names;        // every function claims_...; NULL ends the list
    const char *const *cases_names;         // every function cases_...; NULL ends the list
} module_t;

#define BROUGHT_BYTES 262144u

typedef struct {
    words_t words;                  // the program and what it is told
    size_t brought_count;           // how many bytes stand in brought; the step finds them in /out/brought.c, unless there are none
    char brought[BROUGHT_BYTES];    // a file that the check writes itself, such as the module's code with one change
} step_t;

typedef enum {
    WRITE_NO_ANSWER = 0,            // the check cannot go on, for example because the last step told nothing that it can use
    WRITE_STEP,                     // the step is there
    WRITE_NO_MORE,                  // all steps have passed; a check without any step has no answer
} write_t;

typedef struct {
    bool has_exited;                // it ended by itself; false after a signal, a limit, or more output than fits
    int code;                       // its return code
    const char *said;               // all that it printed, both streams in the order in which they came, with a zero behind it
    size_t said_count;              // how many bytes, without that zero
} ended_t;

#define FINDINGS_MAX 64u
#define FINDING_WORDS 240u
#define FINDING_PATH 160u

typedef struct {
    char path[FINDING_PATH];        // the file with the fault, or empty
    uint32_t line;                  // from 1, or 0 when the tool names none
    char words[FINDING_WORDS];      // what is wrong, in the words of the tool
} finding_t;

typedef struct {
    size_t count;                   // how many stand in list
    size_t left_out;                // how many more there were
    finding_t list[FINDINGS_MAX];   // the first ones, in the order of the tool
} findings_t;

typedef struct {
    const char *what;               // what is wrong with it, in words
    const char *code;               // the text of planted.c; every fault is a module of its own
    const char *claims;             // the text of planted_claims.c, or NULL
    const char *chip;               // the chip on which it is a fault, as momus.conf names it, or NULL when it is one everywhere
    const char *finding;            // a part of what the check has to say about it
} fault_t;

typedef struct {
    const char *name;               // one word, as momus.conf spells it behind skip
    const char *needs;              // the check that has to pass first on the same module, and runs once for all of it, or NULL
    kind_t kind;                    // limits.conf says what each step of this kind may take
    bool is_slow;                   // only momus full takes it
    bool is_for_each_claims;        // it runs once for each claims_ function, and otherwise once for the module
    bool is_for_standard;           // it belongs to the standard bar too, and otherwise to the critical bar only
    bool needs_claims;              // a module without claims cannot pass it
    bool needs_chip;                // it is about code on a chip, so a module of a PC goes without it
    bool reads_every_end;           // read_end sees a step that was killed or crashed too, which gives no answer in every other check
    uint32_t processors;            // how many it keeps busy

    // fills the step of that number, from 0; last is how the step before it ended, or NULL for the first; claims_name is NULL unless is_for_each_claims
    write_t (*write_step)(const module_t *module, const char *claims_name, size_t number, const ended_t *last, step_t *step);

    // reads how a step ended: a pass only when the program says that it looked and found nothing, and no answer when in doubt
    check_state_t (*read_end)(const module_t *module, const char *claims_name, size_t number, const ended_t *ended, findings_t *findings);

    const fault_t *faults;          // what it has to refuse before anyone may trust it; at least one
    size_t fault_count;             // how many faults
} recipe_t;
