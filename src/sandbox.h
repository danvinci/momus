// sandbox.h: starts the steps of checks, each where it sees only what it names and takes no more than its limit, and says how each one ended
//
// main calls sandbox_begin before anything else, with the share that limits.h works out, and goes no further when that fails
// A sandbox belongs to one check of one module: its steps share /out and one limit, and one of them runs at a time
// The caller opens a sandbox, starts a step in it, calls sandbox_wait until that names it, reads end, ended and cost, and starts the next step or closes it
#pragma once
#include "limits.h"
#include "recipe.h"
#include "system.h"
#include <assert.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define SANDBOX_LOOKS_ASLEEP 100u   // so many looks at a step that sleeps, one each SYSTEM_LOOK_MS, show that it hangs

typedef enum {
    END_UNKNOWN = 0,                // it has not ended, or a call of the operating system did not work
    END_EXITED,                     // its program ended by itself
    END_NOT_STARTED,                // its program never ran, for example because the image does not hold it
    END_SIGNAL,                     // a signal ended its program
    END_TIME,                       // it took more processor time than it may
    END_MEMORY,                     // it wanted more memory than it may have
    END_PROCESSES,                  // it wanted more processes than it may have
    END_ASLEEP,                     // it slept on and took next to no processor time
    END_SAID_TOO_MUCH,              // it printed more than fits
} end_t;
static_assert(END_UNKNOWN == 0, "zeroed memory is no exit");

typedef struct {
    uint64_t time_us;               // of processor time, for all its processes together
    uint64_t memory_bytes;          // the most that all its processes had together, with the files that it was the first to read
} cost_t;

#define SANDBOX_NONE SIZE_MAX

typedef struct {
    const limit_t *limit;           // what each step may take
    const module_t *module;         // its files stand in /project
    const file_t *momus_files;      // these stand in /momus: momus.h and drive.c
    size_t momus_count;             // how many files
    size_t before;                  // the index of the open sandbox whose /out is /before here, or SANDBOX_NONE
} contents_t;

typedef struct {
    const limit_t *limit;           // what each of its steps may take; NULL while the sandbox is closed
    end_t end;                      // how the last step ended
    ended_t ended;                  // the same for the check that has to read it
    cost_t cost;                    // what the last step took, as far as the kernel told
    bool is_running;                // a step runs, or waits for its place; the rest is about that step
    bool has_place;                 // it is one of the steps that may run at once on this machine, so its program has begun
    process_t process;              // what the operating system calls it
    uint64_t time_us_stirred;       // the processor time that it had taken when it last did some work
    uint32_t looks_asleep;          // how often it has been seen asleep since then
    char *said;                     // the caller's room for all that it prints
    size_t said_room;               // how many bytes that room has
} sandbox_t;

// starts Momus once more inside its share of the machine, and returns true in a new process that the kernel holds to that share
__attribute__((warn_unused_result)) bool sandbox_begin(char *const arguments[], const char *image, const share_t *share);

// makes the folders that the steps will see; /before stays as it is even when its own sandbox closes; after a failure, nothing is open
__attribute__((warn_unused_result)) bool sandbox_open(sandbox_t *sandboxes, size_t index, const contents_t *contents);

// starts a step, whose program waits while all places are taken; said has to stay until ended is read; false when nothing started, so no end comes
__attribute__((warn_unused_result)) bool sandbox_start(sandbox_t *sandboxes, size_t index, const step_t *step, char *said, size_t said_room);

// waits until something happens; returns the index of a step that is gone with all that it had started, or count when none has ended yet
__attribute__((warn_unused_result)) size_t sandbox_wait(sandbox_t *sandboxes, size_t count);

// stops a step that still runs, with all that it has started, and removes the folders; false when something may have stayed behind
__attribute__((warn_unused_result)) bool sandbox_close(sandbox_t *sandboxes, size_t index);
