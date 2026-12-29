// run_claims.c: what must hold for any list of checks, whatever the command asks for and however many processors there are
//
// is_in_rules and is_crowded say which states of a run the claims cover
// claims_begin shows that a run begins in such a state; claims_next and claims_end_check show that each change leads to another one
// Most claims look at one step of a run, and claims_whole_run follows a run from its beginning to its end
#include "momus.h"
#include "run.h"
#include <string.h>

#define COUNT 4u                              // checks in the list of a single step
#if defined MOMUS_ESBMC || defined MOMUS_CBMC
#define COUNT_MAX 2u                          // checks in a whole run, so few that its proof ends soon
#define ANY_COUNT COUNT_MAX
#else
#define COUNT_MAX 12u                         // a test and random input draw longer lists
#define ANY_COUNT (any_below(COUNT_MAX) + 1u)
#endif

void claims_begin(void);
void claims_next(void);
void claims_end_check(void);
void claims_pass(void);
void claims_any_memory(void);
void claims_whole_run(void);

static check_state_t any_state(void)
{
    static const check_state_t STATES[5] = { CHECK_WAITS, CHECK_RUNS, CHECK_PASSED, CHECK_FOUND, CHECK_NO_ANSWER };
    return STATES[any_below(5u)];
}

static check_state_t any_bits(void)           // damaged memory too
{
    if (any_bool()) { return any_state(); }
    const uint32_t bits = any_u32();
    return (check_state_t)bits;
}

static size_t any_need(void)                  // inside the list, outside of it, or nothing
{
    if (any_bool()) { return any_below(COUNT); }
    if (any_bool()) { return NEEDS_NOTHING; }
    return any_u32();
}

static size_t any_need_before(uint32_t index)
{
    const uint32_t needs = any_below(COUNT);
    return needs < index ? needs : NEEDS_NOTHING;
}

static uint32_t any_processors(void)          // small numbers often, every number sometimes
{
    if (any_bool()) { return any_below(4u); }
    return any_u32();
}

static void fill_plan(plan_t *plan)
{
    const bool is_full = any_bool();
    const bool is_report = any_bool();
    *plan = (plan_t){ .is_full = is_full, .is_report = is_report, .processors = any_processors() };
}

static void fill_check(check_t *check, size_t needs, check_state_t state)
{
    const bool is_slow = any_bool();
    *check = (check_t){ .is_slow = is_slow, .needs = needs, .processors = any_processors(), .state = state };
}

static bool is_taken(const plan_t *plan, const check_t *check) { return plan->is_full || !check->is_slow; }

static bool has_failed(const check_t *check) { return check->state == CHECK_FOUND || check->state == CHECK_NO_ANSWER; }

static bool has_ended(const check_t *check) { return check->state == CHECK_PASSED || has_failed(check); }

static bool is_same_check(const check_t *left, const check_t *right)  // all but its state
{
    return left->is_slow == right->is_slow && left->needs == right->needs && left->processors == right->processors;
}

static uint32_t count_failed(const check_t checks[COUNT])
{
    uint32_t failed = 0u;
    for (uint32_t i = 0u; i < COUNT; ++i) { failed += has_failed(&checks[i]) ? 1u : 0u; }
    return failed;
}

static uint32_t count_running(const check_t checks[COUNT])
{
    uint32_t running = 0u;
    for (uint32_t i = 0u; i < COUNT; ++i) { running += checks[i].state == CHECK_RUNS ? 1u : 0u; }
    return running;
}

static bool is_crowded(const plan_t *plan, const check_t checks[COUNT])
{
    uint64_t wanted = 0u;
    for (uint32_t i = 0u; i < COUNT; ++i) { wanted += checks[i].state == CHECK_RUNS ? checks[i].processors : 0u; }
    return count_running(checks) > 1u && wanted > plan->processors;
}

static bool is_need_met(const check_t checks[COUNT], uint32_t index)
{
    const size_t needs = checks[index].needs;
    return needs == NEEDS_NOTHING || (needs < COUNT && checks[needs].state == CHECK_PASSED);
}

static bool is_too_early(const plan_t *plan, const check_t checks[COUNT], uint32_t index)    // a slow check before the end of the fast ones
{
    uint32_t open = 0u;
    for (uint32_t i = 0u; i < COUNT; ++i) { open += !checks[i].is_slow && checks[i].state != CHECK_PASSED ? 1u : 0u; }
    return checks[index].is_slow && !plan->is_report && open > 0u;
}

static bool is_in_order(const check_t checks[COUNT])
{
    for (uint32_t i = 0u; i < COUNT; ++i) {
        const size_t needs = checks[i].needs;
        if (needs == NEEDS_NOTHING) { continue; }
        if (needs >= i) { return false; }
        if (!checks[i].is_slow && checks[needs].is_slow) { return false; }
    }
    return true;
}

static bool is_in_rules(const plan_t *plan, const check_t checks[COUNT])       // the list is in order, and what has started was allowed to
{
    for (uint32_t i = 0u; i < COUNT; ++i) {
        const check_t *check = &checks[i];
        if (check->state == CHECK_WAITS) { continue; }
        if (check->state != CHECK_RUNS && !has_ended(check)) { return false; }
        if (!is_taken(plan, check)) { return false; }
        if (!is_need_met(checks, i)) { return false; }
        if (is_too_early(plan, checks, i)) { return false; }
    }
    return is_in_order(checks);
}

// a check that waits has a start and an end before it, and one that runs has its end; a run that has stopped starts nothing more
static uint32_t moves_left(const plan_t *plan, const check_t checks[COUNT])
{
    const bool has_stopped = !plan->is_report && count_failed(checks) > 0u;
    uint32_t moves = count_running(checks);
    for (uint32_t i = 0u; i < COUNT; ++i) { moves += checks[i].state == CHECK_WAITS && !has_stopped ? 2u : 0u; }
    return moves;
}

void claims_begin(void)
{
    plan_t plan;
    check_t before[COUNT];
    check_t checks[COUNT];
    fill_plan(&plan);
    for (uint32_t i = 0u; i < COUNT; ++i) {
        const size_t needs = any_need();
        fill_check(&before[i], needs, any_bits());
        checks[i] = before[i];
    }
    const uint32_t any = any_below(COUNT);
    const bool has_begun = run_begin(checks, COUNT);
    CLAIM("a list is accepted when each check stands behind the one it needs and no fast one needs a slow one, and only then", has_begun == is_in_order(before));
    CLAIM("at the beginning every check waits, whatever the memory held", checks[any].state == CHECK_WAITS);
    CLAIM("the beginning changes nothing but states", is_same_check(&before[any], &checks[any]));
    if (has_begun) {
        CLAIM("a run begins within the rules that these claims assume", is_in_rules(&plan, checks));
        CLAIM("a run begins with enough processors for all that runs", !is_crowded(&plan, checks));
    }
}

void claims_next(void)
{
    plan_t plan;
    check_t before[COUNT];
    check_t after[COUNT];
    check_t one_more[COUNT];                                          // the list as if any one check ran as well
    fill_plan(&plan);
    for (uint32_t i = 0u; i < COUNT; ++i) {
        const size_t needs = any_need_before(i);
        fill_check(&before[i], needs, any_state());
        after[i] = before[i];
        one_more[i] = before[i];
    }
    ASSUME(is_in_rules(&plan, before));                               // claimed below, in claims_begin and in claims_end_check
    ASSUME(!is_crowded(&plan, before));                               // claimed in the same three places
    size_t index = 0u;
    const next_t next = run_next(&plan, after, COUNT, &index);

    const uint32_t any = any_below(COUNT);
    const uint32_t other = any_below(COUNT);
    one_more[any].state = CHECK_RUNS;
    const bool is_in_run = is_taken(&plan, &before[any]);
    const bool lacks_need = !is_need_met(before, any);
    const bool lacks_fast_ones = is_too_early(&plan, before, any);
    const bool lacks_processors = is_crowded(&plan, one_more);
    const bool is_nearer_end = moves_left(&plan, after) < moves_left(&plan, before);
    const bool is_any_running = count_running(before) > 0u;
    const bool is_any_failed = count_failed(before) > 0u;
    const bool has_stopped = !plan.is_report && is_any_failed;
    const bool has_passed = run_has_passed(&plan, before, COUNT);

    CLAIM("run_next keeps the rules that these claims assume", is_in_rules(&plan, after));
    CLAIM("checks that run together want no more processors than there are, and one that wants more runs alone", !is_crowded(&plan, after));
    CLAIM("run_next changes nothing but states", is_same_check(&before[any], &after[any]));
    CLAIM("run_next changes no check but the one that it names", any == index || before[any].state == after[any].state);
    CLAIM("run_next names a check of the list to start or to stop, and none otherwise", next == NEXT_START || next == NEXT_STOP ? index < COUNT : index == COUNT);
    CLAIM("a run that is not over can always go on", next == NEXT_OVER || next == NEXT_START || next == NEXT_STOP || (next == NEXT_WAIT && is_any_running));
    if (next == NEXT_START && any == index) {
        CLAIM("a check that starts was waiting, and runs from now on", before[any].state == CHECK_WAITS && after[any].state == CHECK_RUNS);
        CLAIM("a slow check starts only in a full run", plan.is_full || !before[any].is_slow);
        CLAIM("a check starts only after the one it needs has passed", before[any].needs != other || before[other].state == CHECK_PASSED);
        CLAIM("nothing starts after a check has failed, unless the run is a report", plan.is_report || !has_failed(&before[other]));
        CLAIM("a slow check waits for every fast one, unless the run is a report", plan.is_report || !before[any].is_slow || before[other].is_slow || before[other].state == CHECK_PASSED);
        CLAIM("each start brings the end of the run nearer", is_nearer_end);
    }
    if (next == NEXT_STOP && any == index) {
        CLAIM("a check that is stopped was running, and does not count as ended", before[any].state == CHECK_RUNS && after[any].state == CHECK_WAITS);
        CLAIM("a check is stopped only when another one has failed and the run is no report", has_stopped);
        CLAIM("each stop brings the end of the run nearer", is_nearer_end);
    }
    if (has_stopped) {
        CLAIM("once a check has failed, a run that is no report waits for no other", next == NEXT_STOP || next == NEXT_OVER);
    }
    if ((next == NEXT_WAIT || next == NEXT_OVER) && is_in_run && before[any].state == CHECK_WAITS) {
        CLAIM("a check is kept waiting only by the one it needs, by the fast ones, by a lack of processors, or by a failure that stopped the run", lacks_need || lacks_fast_ones || lacks_processors || has_stopped);
    }
    if (next == NEXT_OVER) {
        CLAIM("nothing runs any more when a run is over", !is_any_running);
        CLAIM("a run that is over leaves a check out only when the one it needs has not passed, or when a failure stopped the run", !is_in_run || has_ended(&before[any]) || lacks_need || has_stopped);
        CLAIM("a run that is over has passed, or one of its checks has failed, or it takes none", has_passed || is_any_failed || !is_in_run);
    }
    if (has_passed) {
        CLAIM("a run that has passed is over", next == NEXT_OVER);
    }
}

void claims_end_check(void)
{
    plan_t plan;
    check_t before[COUNT];
    check_t after[COUNT];
    fill_plan(&plan);
    for (uint32_t i = 0u; i < COUNT; ++i) {
        const size_t needs = any_need_before(i);
        fill_check(&before[i], needs, any_state());
        after[i] = before[i];
    }
    ASSUME(is_in_rules(&plan, before));                               // claimed below, in claims_begin and in claims_next
    ASSUME(!is_crowded(&plan, before));                               // claimed in the same three places
    const uint32_t any = any_below(COUNT);
    const uint32_t index = any_bool() ? any : any_u32();
    const check_state_t answer = any_bits();
    const bool is_noted = run_end_check(after, COUNT, index, answer);

    const check_state_t noted = after[any].state;
    const bool is_nearer_end = moves_left(&plan, after) < moves_left(&plan, before);
    CLAIM("an answer keeps the rules that these claims assume", is_in_rules(&plan, after));
    CLAIM("after an answer, checks that run together still want no more processors than there are", !is_crowded(&plan, after));
    CLAIM("an answer changes nothing but states", is_same_check(&before[any], &after[any]));
    CLAIM("an answer changes no check but its own", any == index || before[any].state == noted);
    if (any == index) {
        CLAIM("a check takes an answer while it runs, and only then", is_noted == (before[any].state == CHECK_RUNS));
        CLAIM("a refused answer changes nothing", is_noted || before[any].state == noted);
    }
    if (index >= COUNT) {
        CLAIM("an answer for a check outside of the list is refused", !is_noted);
    }
    if (is_noted && any == index) {
        CLAIM("a check passes when its answer is a pass, and only then", (noted == CHECK_PASSED) == (answer == CHECK_PASSED));
        CLAIM("a check has found a fault when its answer says so, and only then", (noted == CHECK_FOUND) == (answer == CHECK_FOUND));
        CLAIM("whatever else a check answers is no answer", answer == CHECK_PASSED || answer == CHECK_FOUND || noted == CHECK_NO_ANSWER);
        CLAIM("each answer brings the end of the run nearer", is_nearer_end);
    }
}

void claims_pass(void)
{
    plan_t plan;
    check_t checks[COUNT];
    uint32_t taken = 0u;
    uint32_t passed = 0u;
    fill_plan(&plan);
    for (uint32_t i = 0u; i < COUNT; ++i) {
        const size_t needs = any_need();
        const check_state_t state = any_bits();
        fill_check(&checks[i], needs, any_bool() ? CHECK_PASSED : state);
        if (!is_taken(&plan, &checks[i])) { continue; }
        ++taken;
        passed += checks[i].state == CHECK_PASSED ? 1u : 0u;
    }
    const uint32_t any = any_below(COUNT);
    const uint32_t beyond = any + any_below(3u);                      // the place just behind a list of any checks, or a later one
    const bool has_passed = run_has_passed(&plan, checks, COUNT);
    CLAIM("a run passes when it takes a check and all that it takes have passed, and only then", has_passed == (taken > 0u && passed == taken));
    CLAIM("a run without checks never passes", !run_has_passed(&plan, checks, 0u));
    CLAIM("a run takes every fast check, and the slow ones when it is full", run_takes(&plan, checks, COUNT, any) == (plan.is_full || !checks[any].is_slow));
    CLAIM("a run takes no check from outside of the list", !run_takes(&plan, checks, any, beyond));

    const check_state_t state = any_state();
    const uint32_t flipped = 1u << any_below(32u);
    CLAIM("one flipped bit never turns another state into a pass", ((uint32_t)state ^ flipped) != (uint32_t)CHECK_PASSED);
}

void claims_any_memory(void)
{
    plan_t plan;
    check_t checks[COUNT];
    check_t zeroed[COUNT];
    fill_plan(&plan);
    for (uint32_t i = 0u; i < COUNT; ++i) {
        const size_t needs = any_need();
        fill_check(&checks[i], needs, any_bits());
    }
    (void)memset(zeroed, 0, sizeof zeroed);
    const uint32_t any = any_below(COUNT);
    const size_t needs = checks[any].needs;
    const bool is_need_passed = needs == NEEDS_NOTHING || (needs < any && checks[needs].state == CHECK_PASSED);
    size_t index = 0u;
    const next_t next = run_next(&plan, checks, COUNT, &index);
    if (next == NEXT_START && any == index) {
        CLAIM("even in a list that run_begin refused, a check starts only when it needs nothing or an earlier one that has passed", is_need_passed);
    }
    CLAIM("zeroed memory is never a pass", !run_has_passed(&plan, zeroed, COUNT));
    CLAIM("zeroed memory starts nothing", run_next(&plan, zeroed, COUNT, &index) == NEXT_OVER);
}

static uint32_t any_running(const check_t *checks, uint32_t count)    // one of those that run, or count
{
    uint32_t chosen = count;
    for (uint32_t i = 0u; i < count; ++i) {
        if (checks[i].state != CHECK_RUNS) { continue; }
        if (chosen == count || any_bool()) { chosen = i; }
    }
    return chosen;
}

void claims_whole_run(void)
{
    plan_t plan;
    check_t checks[COUNT_MAX];
    uint32_t starts[COUNT_MAX];
    uint32_t taken = 0u;
    uint32_t passes = 0u;                                             // counted from the answers, not from the list
    const uint32_t count = ANY_COUNT;
    fill_plan(&plan);
    for (uint32_t i = 0u; i < count; ++i) {
        const uint32_t needs = any_below(COUNT_MAX);
        fill_check(&checks[i], needs < i ? needs : NEEDS_NOTHING, any_state());
        if (needs < i && checks[needs].is_slow) { checks[i].is_slow = true; }        // so that run_begin accepts the list
        starts[i] = 0u;
        taken += is_taken(&plan, &checks[i]) ? 1u : 0u;
    }
    ASSUME(run_begin(checks, count));                                 // a caller goes no further with a list that is refused

    size_t index = 0u;
    bool is_each_noted = true;
    next_t next = run_next(&plan, checks, count, &index);
    for (uint32_t moves = 0u; moves < 2u * count && next != NEXT_OVER; ++moves) {
        if (next == NEXT_START) { ++starts[index]; }
        if (next == NEXT_WAIT) {
            const uint32_t ended = any_running(checks, count);
            const check_state_t bits = any_bits();
            const check_state_t answer = any_below(8u) > 0u ? CHECK_PASSED : bits;
            const bool is_noted = run_end_check(checks, count, ended, answer);
            is_each_noted = is_each_noted && is_noted;
            passes += answer == CHECK_PASSED ? 1u : 0u;
        }
        next = run_next(&plan, checks, count, &index);
    }
    const uint32_t any = any_below(count);
    const bool has_passed = run_has_passed(&plan, checks, count);
    CLAIM("a whole run is over after at most two moves for each check", next == NEXT_OVER);
    CLAIM("a whole run waits only while a check runs", is_each_noted);
    CLAIM("no check starts twice in a run", starts[any] <= 1u);
    CLAIM("a whole run passes when it takes a check and all that it takes answered with a pass, and only then", has_passed == (taken > 0u && passes == taken));
}
