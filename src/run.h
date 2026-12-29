// run.h: which check of a run starts next, when the run is over, and what counts as a pass
//
// The caller fills the plan and the list of checks once, and after that only run_begin, run_next and run_end_check change a state
// It calls run_begin, then does what run_next says until that is NEXT_OVER, and then asks run_has_passed
// A pass that is known from an earlier run needs no start: on NEXT_START, the caller ends that check with CHECK_PASSED at once
#pragma once
#include <assert.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define NEEDS_NOTHING SIZE_MAX

typedef enum {                        // no value is one flipped bit away from another
    CHECK_WAITS = 0,                  // it has not ended; if the run is over, it was left out
    CHECK_RUNS = 0x0F0F0F0F,
    CHECK_PASSED = 0x33333333,
    CHECK_FOUND = 0x55555555,         // it found a fault
    CHECK_NO_ANSWER = 0x3C3C3C3C,     // it crashed, hung, was killed, or tested nothing
} check_state_t;
static_assert(CHECK_WAITS == 0, "zeroed memory is never a pass");

typedef struct {
    bool is_slow;                     // only a full run takes it
    size_t needs;                     // the place in the list, from 0, of an earlier check that has to pass first, or NEEDS_NOTHING
    uint32_t processors;              // how many it wants, at least 1; if there are fewer, it runs alone
    check_state_t state;              // how far it has come
} check_t;

typedef struct {
    bool is_full;                     // the slow checks too
    bool is_report;                   // to the end, whatever fails
    uint32_t processors;              // how many the checks may use together
} plan_t;

typedef enum {
    NEXT_OVER = 0,                    // nothing runs, and nothing more will start
    NEXT_START,                       // start this check
    NEXT_STOP,                        // kill this check, because another one has failed
    NEXT_WAIT,                        // wait until a running check ends, and give its answer to run_end_check
} next_t;

// sets every check waiting; false when one wants no processor or does not stand behind the one it needs, or a fast one needs a slow one
__attribute__((warn_unused_result)) bool run_begin(check_t *checks, size_t count);

// says what to do now and notes it in the list; index becomes the check to start or to stop, or else count
__attribute__((warn_unused_result)) next_t run_next(const plan_t *plan, check_t *checks, size_t count, size_t *index);

// notes how a running check ended: anything but CHECK_PASSED and CHECK_FOUND is no answer; false when it was not running
__attribute__((warn_unused_result)) bool run_end_check(check_t *checks, size_t count, size_t index, check_state_t answer);

// true when the run takes at least one check, and every check that it takes has passed
__attribute__((warn_unused_result)) bool run_has_passed(const plan_t *plan, const check_t *checks, size_t count);

// whether the check belongs to the run: a run that is not full leaves the slow ones out
__attribute__((warn_unused_result)) bool run_takes(const plan_t *plan, const check_t *checks, size_t count, size_t index);
