#include "run.h"

bool run_takes(const plan_t *plan, const check_t *checks, size_t count, size_t index)
{
    return index < count && (plan->is_full || !checks[index].is_slow);
}

// a check that has failed ends the run, unless the run is a report; a damaged state counts as a failure
static bool has_to_stop(const plan_t *plan, const check_t *checks, size_t count)
{
    if (plan->is_report) { return false; }
    for (size_t i = 0u; i < count; ++i) {
        const check_state_t state = checks[i].state;
        if (state != CHECK_WAITS && state != CHECK_RUNS && state != CHECK_PASSED) { return true; }
    }
    return false;
}

static bool have_fast_ones_passed(const check_t *checks, size_t count)
{
    for (size_t i = 0u; i < count; ++i) {
        if (!checks[i].is_slow && checks[i].state != CHECK_PASSED) { return false; }
    }
    return true;
}

static bool has_need_passed(const check_t *checks, size_t index)
{
    const size_t needs = checks[index].needs;
    if (needs == NEEDS_NOTHING) { return true; }
    return needs < index && checks[needs].state == CHECK_PASSED;       // so a list that run_begin refused is safe to read
}

// a check may always run alone, so one that wants more processors than there are gets its turn too
static bool has_room(const plan_t *plan, const check_t *checks, size_t count, size_t index)
{
    size_t running = 0u;                                               // if this check started now
    uint64_t wanted = 0u;
    for (size_t i = 0u; i < count; ++i) {
        if (i != index && checks[i].state != CHECK_RUNS) { continue; }
        ++running;
        wanted += checks[i].processors;
        if (running > 1u && wanted > plan->processors) { return false; }
    }
    return true;
}

static bool may_start(const plan_t *plan, const check_t *checks, size_t count, size_t index)
{
    if (checks[index].state != CHECK_WAITS || !run_takes(plan, checks, count, index)) { return false; }
    if (!has_need_passed(checks, index)) { return false; }
    if (checks[index].is_slow && !plan->is_report && !have_fast_ones_passed(checks, count)) { return false; }
    return has_room(plan, checks, count, index);
}

bool run_begin(check_t *checks, size_t count)
{
    bool is_right = true;
    for (size_t i = 0u; i < count; ++i) {
        checks[i].state = CHECK_WAITS;
        if (checks[i].processors == 0u) { is_right = false; }
        const size_t needs = checks[i].needs;
        if (needs == NEEDS_NOTHING) { continue; }
        if (needs >= i || (checks[needs].is_slow && !checks[i].is_slow)) { is_right = false; }
    }
    return is_right;
}

next_t run_next(const plan_t *plan, check_t *checks, size_t count, size_t *index)
{
    const bool is_stopping = has_to_stop(plan, checks, count);
    bool is_any_running = false;
    for (size_t i = 0u; i < count; ++i) {
        if (checks[i].state == CHECK_RUNS) {
            is_any_running = true;
            if (!is_stopping) { continue; }
            checks[i].state = CHECK_WAITS;
            *index = i;
            return NEXT_STOP;
        }
        if (!is_stopping && may_start(plan, checks, count, i)) {
            checks[i].state = CHECK_RUNS;
            *index = i;
            return NEXT_START;
        }
    }
    *index = count;
    return is_any_running ? NEXT_WAIT : NEXT_OVER;
}

bool run_end_check(check_t *checks, size_t count, size_t index, check_state_t answer)
{
    if (index >= count || checks[index].state != CHECK_RUNS) { return false; }
    const bool has_answer = answer == CHECK_PASSED || answer == CHECK_FOUND;
    checks[index].state = has_answer ? answer : CHECK_NO_ANSWER;
    return true;
}

bool run_has_passed(const plan_t *plan, const check_t *checks, size_t count)
{
    bool is_any_taken = false;
    for (size_t i = 0u; i < count; ++i) {
        if (!run_takes(plan, checks, count, i)) { continue; }
        if (checks[i].state != CHECK_PASSED) { return false; }
        is_any_taken = true;
    }
    return is_any_taken;
}
