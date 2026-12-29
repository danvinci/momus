// run_claims.c: what must hold for any list of checks, whatever the command asks for and however many processors there are
//
// Each claim about a single step holds for any content of the memory, except those behind is_right_before
// is_in_rules and is_crowded say which states those cover: claims_begin shows that a run begins in one of them,
// and claims_next and claims_end_check show that each change leads from one of them to another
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
void claims_empty_list(void);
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

static size_t any_place(void)                 // inside the list or just behind it often, every number sometimes
{
    if (any_bool()) { return any_below(COUNT + 1u); }
    const uint64_t high = any_u32();
    const uint32_t low = any_u32();
    return (size_t)((high << 32) | low);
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

static void fill_check(check_t *check)
{
    const bool is_slow = any_bool();
    const size_t needs = any_bool() ? NEEDS_NOTHING : any_place();
    const uint32_t processors = any_processors();
    *check = (check_t){ .is_slow = is_slow, .needs = needs, .processors = processors, .state = any_bits() };
}

static void fill_list(check_t checks[COUNT])
{
    const bool is_tidy = any_bool();          // so that a test and random input meet enough states within the rules
    for (uint32_t i = 0u; i < COUNT; ++i) {
        fill_check(&checks[i]);
        if (!is_tidy) { continue; }
        const uint32_t needs = any_below(COUNT);
        checks[i].needs = needs < i ? needs : NEEDS_NOTHING;
        checks[i].state = any_state();
    }
}

static void copy_list(check_t copy[COUNT], const check_t checks[COUNT])
{
    for (uint32_t i = 0u; i < COUNT; ++i) { copy[i] = checks[i]; }
}

static bool is_same_check(const check_t *left, const check_t *right)  // all but its state
{
    return left->is_slow == right->is_slow && left->needs == right->needs && left->processors == right->processors;
}

static bool is_taken(const plan_t *plan, const check_t *check) { return plan->is_full || !check->is_slow; }

static bool has_failed(const check_t *check)  // or its state is damaged
{
    return check->state != CHECK_WAITS && check->state != CHECK_RUNS && check->state != CHECK_PASSED;
}

static bool has_failure(const check_t checks[COUNT])
{
    uint32_t failed = 0u;
    for (uint32_t i = 0u; i < COUNT; ++i) { failed += has_failed(&checks[i]) ? 1u : 0u; }
    return failed > 0u;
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
    return needs == NEEDS_NOTHING || (needs < index && checks[needs].state == CHECK_PASSED);
}

static bool is_too_early(const plan_t *plan, const check_t checks[COUNT], uint32_t index)    // a slow check before the end of the fast ones
{
    uint32_t open = 0u;
    for (uint32_t i = 0u; i < COUNT; ++i) { open += !checks[i].is_slow && checks[i].state != CHECK_PASSED ? 1u : 0u; }
    return checks[index].is_slow && !plan->is_report && open > 0u;
}

static bool is_right_list(const check_t checks[COUNT])
{
    for (uint32_t i = 0u; i < COUNT; ++i) {
        if (checks[i].processors < 1u) { return false; }
        const size_t needs = checks[i].needs;
        if (needs == NEEDS_NOTHING) { continue; }
        if (needs >= i) { return false; }
        if (!checks[i].is_slow && checks[needs].is_slow) { return false; }
    }
    return true;
}

static bool is_in_rules(const plan_t *plan, const check_t checks[COUNT])       // the list is right, and what has started was allowed to
{
    for (uint32_t i = 0u; i < COUNT; ++i) {
        const check_t *check = &checks[i];
        if (check->state == CHECK_WAITS) { continue; }
        if (has_failed(check) && check->state != CHECK_FOUND && check->state != CHECK_NO_ANSWER) { return false; }
        if (!is_taken(plan, check)) { return false; }
        if (!is_need_met(checks, i)) { return false; }
        if (is_too_early(plan, checks, i)) { return false; }
    }
    return is_right_list(checks);
}

// a check that waits has a start and an end before it, and one that runs has its end; a run that has stopped starts nothing more
static uint32_t moves_left(const plan_t *plan, const check_t checks[COUNT])
{
    const bool has_stopped = !plan->is_report && has_failure(checks);
    uint32_t moves = count_running(checks);
    for (uint32_t i = 0u; i < COUNT; ++i) { moves += checks[i].state == CHECK_WAITS && !has_stopped ? 2u : 0u; }
    return moves;
}

void claims_begin(void)
{
    plan_t plan;
    check_t before[COUNT];
    check_t after[COUNT];
    fill_plan(&plan);
    fill_list(before);
    copy_list(after, before);
    const uint32_t any = any_below(COUNT);
    const bool has_begun = run_begin(after, COUNT);
    CLAIM("a list is accepted when each check wants a processor and stands behind the one it needs, and no fast one needs a slow one, and only then", has_begun == is_right_list(before));
    CLAIM("at the beginning every check waits, whatever the memory held", after[any].state == CHECK_WAITS);
    CLAIM("the beginning changes nothing but states", is_same_check(&before[any], &after[any]));
    if (has_begun) {
        const bool has_room = !is_crowded(&plan, after);
        CLAIM("a run begins within the rules, and with enough processors", has_room && is_in_rules(&plan, after));
    }
}

void claims_next(void)
{
    plan_t plan;
    check_t before[COUNT];
    check_t after[COUNT];
    check_t one_more[COUNT];                                          // the list as if any one check ran as well
    fill_plan(&plan);
    fill_list(before);
    copy_list(after, before);
    copy_list(one_more, before);
    size_t index = SIZE_MAX;                                          // no answer may leave this here
    const next_t next = run_next(&plan, after, COUNT, &index);

    const uint32_t any = any_below(COUNT);
    const uint32_t other = any_below(COUNT);
    one_more[any].state = CHECK_RUNS;
    const bool is_change = next == NEXT_START || next == NEXT_STOP;
    const bool is_in_run = is_taken(&plan, &before[any]);
    const bool is_any_running = count_running(before) > 0u;
    const bool is_any_failed = has_failure(before);
    const bool has_stopped = !plan.is_report && is_any_failed;
    const bool lacks_need = !is_need_met(before, any);
    const bool lacks_fast_ones = is_too_early(&plan, before, any);
    const bool lacks_processors = is_crowded(&plan, one_more);
    const bool was_crowded = is_crowded(&plan, before);
    const bool is_nearer_end = moves_left(&plan, after) < moves_left(&plan, before);

    CLAIM("run_next names a check of the list to start or to stop, and none otherwise", is_change ? index < COUNT : index == COUNT);
    CLAIM("run_next changes nothing but states", is_same_check(&before[any], &after[any]));
    CLAIM("run_next changes no check but the one that it names", any == index || before[any].state == after[any].state);
    CLAIM("checks that run together want no more processors than there are, and one that wants more runs alone", was_crowded || !is_crowded(&plan, after));
    CLAIM("a run that is not over can always go on", is_change || next == NEXT_OVER || (next == NEXT_WAIT && is_any_running));
    if (is_change) {
        CLAIM("each start and each stop brings the end of the run nearer", is_nearer_end);
    }
    if (next == NEXT_START && any == index) {
        CLAIM("a check that starts was waiting, and runs from now on", before[any].state == CHECK_WAITS && after[any].state == CHECK_RUNS);
        CLAIM("a slow check starts only in a full run", is_in_run);
        CLAIM("a check starts only when it needs nothing or an earlier check that has passed", !lacks_need);
        CLAIM("nothing starts after a check has failed or its state is damaged, unless the run is a report", plan.is_report || !has_failed(&before[other]));
        CLAIM("a slow check waits until every fast one has passed, unless the run is a report", plan.is_report || !before[any].is_slow || before[other].is_slow || before[other].state == CHECK_PASSED);
    }
    if (next == NEXT_STOP && any == index) {
        CLAIM("a check that is stopped was running, and does not count as ended", before[any].state == CHECK_RUNS && after[any].state == CHECK_WAITS);
        CLAIM("a check is stopped only when another one has failed and the run is no report", has_stopped);
    }
    if (has_stopped) {
        CLAIM("once a check has failed, a run that is no report waits for no other", next == NEXT_STOP || next == NEXT_OVER);
    }
    if (!is_change && is_in_run && before[any].state == CHECK_WAITS) {
        CLAIM("a check is kept waiting only by the one it needs, by the fast ones, by a lack of processors, or by a failure that stopped the run", lacks_need || lacks_fast_ones || lacks_processors || has_stopped);
    }
    if (next == NEXT_OVER) {
        CLAIM("nothing runs any more when a run is over", !is_any_running);
    }
    const bool is_right_before = !was_crowded && is_in_rules(&plan, before);
    if (is_right_before) {
        CLAIM("run_next keeps a run within the rules", is_in_rules(&plan, after));
    }
    if (is_right_before && next == NEXT_OVER) {
        const bool has_passed = run_has_passed(&plan, before, COUNT);
        CLAIM("a run that is over has passed, or one of its checks has failed, or it takes none", has_passed || is_any_failed || !is_in_run);
    }
}

void claims_end_check(void)
{
    plan_t plan;
    check_t before[COUNT];
    check_t after[COUNT];
    fill_plan(&plan);
    fill_list(before);
    copy_list(after, before);
    const uint32_t any = any_below(COUNT);
    const uint32_t count = any_below(COUNT + 1u);
    const size_t index = any_place();
    const check_state_t answer = any_bits();
    const bool is_noted = run_end_check(after, count, index, answer);

    const bool was_running = index < count && before[index].state == CHECK_RUNS;
    const bool was_crowded = is_crowded(&plan, before);
    const bool is_answer = answer == CHECK_PASSED || answer == CHECK_FOUND;
    const bool is_nearer_end = moves_left(&plan, after) < moves_left(&plan, before);
    CLAIM("an answer is taken for a check of the list that runs, and only then", is_noted == was_running);
    CLAIM("an answer changes nothing but states", is_same_check(&before[any], &after[any]));
    CLAIM("an answer changes no check but its own, and a refused one changes none", (is_noted && any == index) || before[any].state == after[any].state);
    CLAIM("after an answer, checks that run together still want no more processors than there are", was_crowded || !is_crowded(&plan, after));
    if (is_noted && any == index) {
        CLAIM("a pass and a fault are noted as they are, and whatever else a check answers is no answer", after[any].state == (is_answer ? answer : CHECK_NO_ANSWER));
        CLAIM("each answer brings the end of the run nearer", is_nearer_end);
    }
    const bool is_right_before = !was_crowded && is_in_rules(&plan, before);
    if (is_right_before) {
        CLAIM("an answer keeps a run within the rules", is_in_rules(&plan, after));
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
        fill_check(&checks[i]);
        if (any_bool()) { checks[i].state = CHECK_PASSED; }
        if (!is_taken(&plan, &checks[i])) { continue; }
        ++taken;
        passed += checks[i].state == CHECK_PASSED ? 1u : 0u;
    }
    const uint32_t count = any_below(COUNT + 1u);
    const size_t index = any_place();
    const bool is_in_run = index < count && is_taken(&plan, &checks[index]);
    CLAIM("a run passes when it takes a check and all that it takes have passed, and only then", run_has_passed(&plan, checks, COUNT) == (taken > 0u && passed == taken));
    CLAIM("a run takes every fast check of the list, the slow ones when it is full, and nothing else", run_takes(&plan, checks, count, index) == is_in_run);

    (void)memset(checks, 0, sizeof checks);
    CLAIM("zeroed memory is never a pass", !run_has_passed(&plan, checks, COUNT));

    const check_state_t state = any_state();
    const check_state_t another = any_state();
    const uint32_t flipped = 1u << any_below(32u);
    CLAIM("one flipped bit never turns a state into another one", ((uint32_t)state ^ flipped) != (uint32_t)another);
}

void claims_empty_list(void)
{
    plan_t plan;
    check_t behind;                                                   // the memory behind the list, which nothing may read or change
    fill_plan(&plan);
    fill_check(&behind);
    const check_state_t state = behind.state;
    size_t index = SIZE_MAX;
    const bool has_begun = run_begin(&behind, 0u);
    const next_t next = run_next(&plan, &behind, 0u, &index);
    CLAIM("a list without checks begins, and is over at once", has_begun && next == NEXT_OVER && index == 0u);
    CLAIM("a list without checks never passes", !run_has_passed(&plan, &behind, 0u));
    CLAIM("nothing behind a list without checks changes", behind.state == state);
}

static uint32_t any_running(const bool *is_running, uint32_t count)   // one of those that run, or count
{
    uint32_t chosen = count;
    for (uint32_t i = 0u; i < count; ++i) {
        if (!is_running[i]) { continue; }
        if (chosen == count || any_bool()) { chosen = i; }
    }
    return chosen;
}

void claims_whole_run(void)
{
    plan_t plan;
    check_t checks[COUNT_MAX];
    bool is_running[COUNT_MAX];                                       // what the caller itself has started and not seen end
    uint32_t starts[COUNT_MAX];
    uint32_t taken = 0u;
    uint32_t passes = 0u;                                             // counted from the answers, not from the list
    const uint32_t count = ANY_COUNT;
    fill_plan(&plan);
    for (uint32_t i = 0u; i < count; ++i) {
        const uint32_t needs = any_below(COUNT_MAX);
        const bool has_need = needs < i;
        fill_check(&checks[i]);
        checks[i].needs = has_need ? needs : NEEDS_NOTHING;
        if (has_need && checks[needs].is_slow) { checks[i].is_slow = true; }         // so that run_begin accepts the list
        if (checks[i].processors == 0u) { checks[i].processors = 1u; }               // for the same reason
        is_running[i] = false;
        starts[i] = 0u;
        taken += is_taken(&plan, &checks[i]) ? 1u : 0u;
    }
    ASSUME(run_begin(checks, count));                                 // a caller goes no further with a list that is refused

    bool is_agreed = true;
    next_t next = NEXT_WAIT;
    for (uint32_t moves = 0u; moves <= 2u * count; ++moves) {
        size_t index = SIZE_MAX;
        next = run_next(&plan, checks, count, &index);
        if (next == NEXT_OVER) { break; }
        if (next == NEXT_WAIT) { index = any_running(is_running, count); }
        if (index >= count) {
            is_agreed = false;
            break;
        }
        const bool is_start = next == NEXT_START;
        is_agreed = is_agreed && is_running[index] != is_start;
        is_running[index] = is_start;
        starts[index] += is_start ? 1u : 0u;
        const bool is_known_pass = is_start && any_bool();            // from an earlier run
        if (next != NEXT_WAIT && !is_known_pass) { continue; }
        const check_state_t bits = any_bits();
        const check_state_t answer = is_known_pass || any_below(8u) > 0u ? CHECK_PASSED : bits;
        const bool is_noted = run_end_check(checks, count, index, answer);
        is_agreed = is_agreed && is_noted;
        is_running[index] = false;
        passes += answer == CHECK_PASSED ? 1u : 0u;
    }
    const uint32_t any = any_below(count);
    const bool has_passed = run_has_passed(&plan, checks, count);
    CLAIM("a whole run is over after at most two moves for each check", next == NEXT_OVER);
    CLAIM("a caller that does what run_next says runs the same checks as the list, and none at the end", is_agreed && !is_running[any]);
    CLAIM("no check starts twice in a run", starts[any] <= 1u);
    CLAIM("a whole run passes when it takes a check and all that it takes answered with a pass, and only then", has_passed == (taken > 0u && passes == taken));
}
