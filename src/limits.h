// limits.h: what a step and a whole run may take, as limits.conf says
//
// Each line of the file names a kind of step, and then its memory, its processes and its processor time
// The line machine holds the share of the machine for a whole run; every line has to be there once, # starts a comment, and M and G are powers of 1024
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef enum {
    KIND_NONE = 0,                  // a recipe that names no kind may start nothing
    KIND_COMPILERS,
    KIND_ANALYZERS,
    KIND_TESTS,
    KIND_PROVERS,
} kind_t;

#define KINDS_END 5u                // one more than the last kind

typedef struct {
    uint64_t memory_bytes;          // of all its processes together, with what they write to /tmp and /out
    uint32_t processes;             // at once, each thread counted, and the two of bubblewrap too
    uint32_t seconds;               // of processor time, for all its processes together
} limit_t;

typedef struct {
    uint32_t machine_percent;       // the share of the machine for a whole run
    limit_t kinds[KINDS_END];       // by kind_t; the one of KIND_NONE is all zeros
} limits_t;

typedef struct {
    size_t line;                    // from 1; the last line when something is missing, and 0 when all is well
    const char *message;            // what is wrong there, or NULL
} limits_error_t;

typedef struct {
    uint64_t memory_bytes;          // for all steps and Momus together
    uint64_t processor_percent;     // in hundredths of one processor
    uint64_t processes;             // for all steps and Momus together, each thread counted
    uint32_t steps;                 // how many may run at once
} share_t;

// reads limits.conf; after a failure, limits is all zeros
__attribute__((warn_unused_result)) bool limits_read(const char *text, size_t size, limits_t *limits, limits_error_t *error);

// the limit of one kind, or NULL when there is no such kind
__attribute__((warn_unused_result)) const limit_t *limits_of(const limits_t *limits, kind_t kind);

// what a run may take of a machine; false when its share has no room for Momus and one step of the largest kind
__attribute__((warn_unused_result)) bool limits_share(const limits_t *limits, uint64_t memory_bytes, uint32_t processors, share_t *share);
