// sandbox_claims.c: a step has exited only when it ended by itself, within its limits, and every call of the operating system worked
//
// This file stands in for system.c: any of its calls may fail, and world holds what has truly become of the step
// claims_start shows that a started step is in a state that is_in_rules accepts; claims_turn takes any such state and any event, so it covers a life of any length
// The cases hold what the kernel 6.12 and bubblewrap 0.10 really say, and lives with a fixed end
#include "momus.h"
#include "sandbox.h"
#include <string.h>

#define COUNT 2u                               // sandboxes side by side
#define ROOM 5u                                // bytes for what a step prints, so few that it often says too much
#define SAID_FILE 7                            // the numbers of the two pipes
#define TOLD_FILE 8
#define TIME_DIGITS 8u

void claims_begin_run(void);
void claims_open(void);
void claims_start(void);
void claims_turn(void);
void claims_close(void);
void claims_zeroed(void);
void cases_real_words(void);
void cases_numbers(void);
void cases_run(void);
void cases_asleep(void);
void cases_unknown_sandbox(void);
void cases_failing_wait(void);

typedef enum {
    FATE_ENDED = 0,                            // the program ended with a code, which may stand for a signal
    FATE_NOT_STARTED,                          // bubblewrap could not start it, and ended with a code of its own
    FATE_BOX_KILLED,                           // a signal ended bubblewrap itself
    FATE_TWO_CODES,                            // bubblewrap told one code and ended with another
} fate_t;

static struct {
    size_t index;                              // the sandbox that all calls should be about
    bool is_mixed;                             // a call was about another one
    bool has_failed;                           // a call has not worked
    event_t event;                             // what system_wait will say
    fate_t fate;                               // what became of the program
    int32_t code;                              // the code with which bubblewrap ended
    uint32_t said_count;                       // how many of the program's bytes were read
    uint32_t said_left;                        // how many more it has printed
    bool is_told;                              // told has been read
    uint64_t time_us;                          // the processor time of the step
    uint64_t memory_bytes;                     // the most memory that it had
    uint32_t refused;                          // how often it got no more memory
    uint32_t killed;                           // how many of its processes that ended
    uint32_t lacking;                          // how often it got no more processes
    bool is_asleep;                            // each of its threads sleeps
    bool is_gone;                              // it was ended with all that it had started
    bool is_closed;                            // its cgroup and its pipes are closed
    uint32_t starts;                           // how many steps were started
    const limit_t *limit;                      // the limit of the last one
    uint32_t files;                            // how many files were written
    bool is_led_out;                           // one of them would have left its folder
    bool is_folder_left;                       // the folder of the sandbox stands there
    char times[80];                            // cpu.stat
    char peak[80];                             // memory.peak
    char memory[80];                           // memory.events
    char processes[80];                        // pids.events
    char told[300];                            // what bubblewrap tells
    char run[4][40];                           // memory.max, memory.swap.max, pids.max and cpu.max of the whole run
} world;

static bool works(void)
{
    const bool is_good = any_below(16u) > 0u;
    world.has_failed = world.has_failed || !is_good;
    return is_good;
}

static bool works_for(size_t index)
{
    world.is_mixed = world.is_mixed || index != world.index;
    return works();
}

static char letter_at(uint32_t place) { return (char)('a' + (char)(place % 26u)); }        // what the program prints at that place

static bool is_part_end(char letter) { return letter == '/' || letter == '\0'; }

static bool leads_out(const char *path)        // a part of it is empty, . or ..
{
    for (size_t i = 0u; i == 0u || path[i - 1u] != '\0'; ++i) {
        size_t dots = 0u;
        while (dots < 2u && path[i + dots] == '.') { ++dots; }
        const bool is_first = i == 0u || path[i - 1u] == '/';
        if (is_first && is_part_end(path[i + dots])) { return true; }
    }
    return false;
}

static bool copy_text(const char *content, char *text, size_t room)
{
    const size_t length = strlen(content);
    CLAIM("what the kernel tells finds room", length < room);
    (void)memcpy(text, content, length + 1u);
    return true;
}

void system_note(const char *words)
{
    CLAIM("what went wrong is told in words", words[0] != '\0');
}

bool system_begin(char *const arguments[], const char *image, const share_t *share)
{
    (void)arguments;
    (void)image;
    (void)share;
    return works();
}

bool system_read_run(const char *name, char *text, size_t room)
{
    static const char *const FILES[4] = { "memory.max", "memory.swap.max", "pids.max", "cpu.max" };
    size_t file = 0u;
    if (!works()) { return false; }
    while (file < 3u && strcmp(name, FILES[file]) != 0) { ++file; }
    return copy_text(world.run[file], text, room);
}

bool system_open_folder(size_t index)
{
    world.is_folder_left = true;
    return works_for(index);
}

bool system_make_folder(size_t index, const char *name)
{
    (void)name;
    return works_for(index);
}

bool system_write_file(size_t index, const char *folder, const char *path, const void *content, size_t size)
{
    (void)folder;
    (void)content;
    (void)size;
    ++world.files;
    world.is_led_out = world.is_led_out || leads_out(path);
    return works_for(index);
}

bool system_close_folder(size_t index)
{
    world.is_folder_left = false;
    return works_for(index);
}

bool system_start(size_t index, const limit_t *limit, const char *const *box, const words_t *step, process_t *process)
{
    (void)box;
    (void)step;
    if (!works_for(index)) { return false; }
    ++world.starts;
    world.limit = limit;
    *process = (process_t){ .id = 5, .watch = 6, .clock = 9, .said = SAID_FILE, .told = TOLD_FILE };
    return true;
}

event_t system_wait(size_t *index)
{
    if (world.event == EVENT_FAILED) {
        world.has_failed = true;
    } else {
        *index = world.index;
    }
    return world.event;
}

static size_t read_told(char *text, size_t room)
{
    if (world.is_told) { return 0u; }
    const size_t length = strlen(world.told);
    CLAIM("what bubblewrap tells finds room", length < room);
    (void)memcpy(text, world.told, length);
    world.is_told = true;
    return length;
}

static size_t read_said(char *text, size_t room)
{
    const uint32_t most = world.said_left < room ? world.said_left : (uint32_t)room;
    if (most == 0u) { return 0u; }
    const uint32_t part = any_below(most) + 1u;
    for (uint32_t i = 0u; i < part; ++i) { text[i] = letter_at(world.said_count + i); }
    world.said_count += part;
    world.said_left -= part;
    return part;
}

bool system_read(int from, char *text, size_t room, size_t *count)
{
    if (!works()) { return false; }
    *count = from == TOLD_FILE ? read_told(text, room) : read_said(text, room);
    return true;
}

bool system_read_group(size_t index, const char *name, char *text, size_t room)
{
    if (!works_for(index)) { return false; }
    if (strcmp(name, "cpu.stat") == 0) { return copy_text(world.times, text, room); }
    if (strcmp(name, "memory.peak") == 0) { return copy_text(world.peak, text, room); }
    if (strcmp(name, "memory.events") == 0) { return copy_text(world.memory, text, room); }
    CLAIM("no other file of the kernel is read", strcmp(name, "pids.events") == 0);
    return copy_text(world.processes, text, room);
}

bool system_is_asleep(size_t index)
{
    world.is_mixed = world.is_mixed || index != world.index;
    return world.is_asleep;
}

bool system_end(size_t index, const process_t *process, int32_t *code)
{
    (void)process;
    world.is_gone = works_for(index);
    const bool has_come_first = world.event == EVENT_ENDED || any_bool();      // a step may end by itself just before it is killed
    *code = has_come_first ? world.code : -1;
    return world.is_gone;
}

bool system_close(size_t index, const process_t *process)
{
    (void)process;
    world.is_closed = works_for(index);
    return world.is_closed;
}

static bool is_signal(int32_t code) { return code >= 129 && code <= 192; }     // a shell's way to name the signals from 1 to 64

static void put(char *text, const char *content)
{
    const size_t length = strlen(content);
    (void)memcpy(text, content, length + 1u);
}

// writes that many digits, mostly zeros, and returns their number
static uint64_t draw_digits(char *text, uint32_t count)
{
    uint64_t number = 0u;
    for (uint32_t i = 0u; i < count; ++i) {
        const uint32_t digit = any_bool() ? 0u : any_below(10u);
        text[i] = (char)('0' + (char)digit);
        number = number * 10u + digit;
    }
    return number;
}

static uint32_t draw_few(char *text)           // one digit, mostly 0
{
    const uint32_t few = any_below(10u);
    const uint32_t number = any_below(4u) > 0u ? 0u : few;
    text[0] = (char)('0' + (char)number);
    return number;
}

static void draw_told(void)
{
    static const fate_t FATES[8] = { FATE_ENDED, FATE_ENDED, FATE_ENDED, FATE_ENDED, FATE_ENDED, FATE_NOT_STARTED, FATE_BOX_KILLED, FATE_TWO_CODES };
    const uint32_t kind = any_below(8u);
    const uint32_t any_code = any_below(256u);
    const uint32_t code = any_bool() ? 0u : any_code;
    const uint32_t other = (code + any_below(255u) + 1u) % 256u;       // never the same
    world.fate = FATES[kind];
    world.code = world.fate == FATE_BOX_KILLED ? -1 : (int32_t)code;
    const uint32_t told = world.fate == FATE_TWO_CODES ? other : code;
    put(world.told, world.fate == FATE_NOT_STARTED ? "{ \"child-pid\": 000 }\n" : "{ \"exit-code\": 000 }\n");
    world.told[15] = (char)('0' + (char)(told / 100u));
    world.told[16] = (char)('0' + (char)(told / 10u % 10u));
    world.told[17] = (char)('0' + (char)(told % 10u));
}

static void draw_use(void)
{
    put(world.times, "usage_usec 00000000\nuser_usec 7\n");
    put(world.peak, "000\n");
    put(world.memory, "max 3\noom 0\noom_kill 0\n");
    put(world.processes, "max 0\n");
    world.time_us = draw_digits(&world.times[11], TIME_DIGITS);
    world.memory_bytes = draw_digits(world.peak, 3u);
    world.refused = draw_few(&world.memory[10]);
    world.killed = draw_few(&world.memory[21]);
    world.lacking = draw_few(&world.processes[4]);
}

static void draw_world(size_t index)
{
    static const event_t EVENTS[4] = { EVENT_FAILED, EVENT_SAID, EVENT_ENDED, EVENT_LOOK };
    (void)memset(&world, 0, sizeof world);
    world.index = index;
    world.event = EVENTS[any_below(4u)];
    world.said_left = any_below(ROOM + 1u);
    world.is_asleep = any_bool();
    draw_told();
    draw_use();
}

static limit_t limit;                                                  // the one of every sandbox here

static uint64_t time_us_max(void) { return (uint64_t)limit.seconds * 1000000u; }

static bool is_in_rules(const sandbox_t *sandbox)                      // what claims_turn assumes of a step that runs
{
    const ended_t *ended = &sandbox->ended;
    const bool has_room = ended->said == sandbox->said && ended->said_count < sandbox->said_room;
    const bool has_not_ended = !ended->has_exited && ended->code == -1 && sandbox->end != END_EXITED;
    return has_room && has_not_ended && sandbox->looks_asleep < SANDBOX_LOOKS_ASLEEP && sandbox->limit == &limit;
}

static void draw_limit(void)
{
    const uint32_t memory = any_u32();
    const uint32_t processes = any_u32();
    limit = (limit_t){ .memory_bytes = memory, .processes = processes, .seconds = any_below(100u) };
}

static void draw_sandbox(sandbox_t *sandbox, char *said, bool is_running)
{
    const uint32_t room = any_below(ROOM) + 1u;
    const uint32_t count = any_below(room);
    for (uint32_t i = 0u; i < count; ++i) { said[i] = letter_at(i); }
    said[count] = '\0';
    const uint32_t stirred = any_u32();
    const uint32_t looks = any_below(SANDBOX_LOOKS_ASLEEP);
    *sandbox = (sandbox_t){
        .limit = &limit,
        .end = END_NOT_STARTED,
        .ended = { .has_exited = false, .code = -1, .said = said, .said_count = count },
        .cost = { .time_us = 0u, .memory_bytes = 0u },
        .is_running = is_running,
        .process = { .id = 5, .watch = 6, .clock = 9, .said = SAID_FILE, .told = TOLD_FILE },
        .time_us_stirred = stirred,
        .looks_asleep = looks,
        .said = said,
        .said_room = room,
    };
}

static void claim_goes_on(const sandbox_t *before, const sandbox_t *after)
{
    const bool is_look = world.event == EVENT_LOOK;
    CLAIM("a step that goes on is left alive", after->is_running && !world.is_gone && !world.is_closed);
    CLAIM("a step that goes on stays in a state that these claims assume", is_in_rules(after));
    CLAIM("a step whose program has ended does not go on", world.event != EVENT_ENDED);
    CLAIM("no step goes on after a call has failed", !world.has_failed);
    if (is_look) {
        CLAIM("a look lets a step go on only within its processor time", world.time_us <= time_us_max());
        CLAIM("a look lets a step go on only while it had all the memory and processes that it wanted", world.refused == 0u && world.killed == 0u && world.lacking == 0u);
    }
    if (is_look && world.is_asleep) {
        CLAIM("a look at a step that sleeps counts, unless it has worked since", after->looks_asleep == before->looks_asleep + 1u || after->time_us_stirred == world.time_us);
    }
    if (is_look && !world.is_asleep) {
        CLAIM("a step that waits for a processor or a disk is not taken for one that hangs", after->looks_asleep <= before->looks_asleep);
    }
}

static void claim_ended(const sandbox_t *before, const sandbox_t *after, uint32_t printed)
{
    const ended_t *how = &after->ended;
    const bool has_fitted = printed + 1u < before->said_room;
    const bool has_got_all = world.refused == 0u && world.killed == 0u && world.lacking == 0u;
    const bool is_within = has_got_all && world.time_us <= time_us_max() && has_fitted;
    const bool is_exit = world.fate == FATE_ENDED && !is_signal(world.code) && world.event == EVENT_ENDED && world.time_us > 0u;
    CLAIM("a step has exited when its program ended by itself, within every limit, and every call worked, and only then", how->has_exited == (is_exit && is_within && !world.has_failed));
    CLAIM("an exit has the code of the program", !how->has_exited || how->code == world.code);
    CLAIM("a step that has not exited never shows the code 0", how->has_exited || how->code == -1);
    CLAIM("the reason says exit when the step has exited, and only then", (after->end == END_EXITED) == how->has_exited);
    CLAIM("a step that has exited is gone with all that it had started", !how->has_exited || (world.is_gone && world.is_closed));
    CLAIM("a step whose cgroup counted no time has not exited", !how->has_exited || world.time_us > 0u);
    CLAIM("a step that has ended runs no more", !after->is_running);
    CLAIM("all that a step printed before its exit is there", !how->has_exited || how->said_count == printed);
    if (world.has_failed) { return; }
    CLAIM("each end shows the processor time and the memory that the step took", after->cost.time_us == world.time_us && after->cost.memory_bytes == world.memory_bytes);
    if (world.event == EVENT_ENDED && has_fitted) {
        const bool has_lacked_memory = world.refused > 0u || world.killed > 0u;
        CLAIM("the reason says processes when the step wanted too many, and only then", (after->end == END_PROCESSES) == (world.lacking > 0u));
        CLAIM("the reason says memory when the step wanted too much of it alone, and only then", (after->end == END_MEMORY) == (has_lacked_memory && world.lacking == 0u));
        CLAIM("the reason says that a program never ran only when it did not", after->end != END_NOT_STARTED || world.fate == FATE_NOT_STARTED);
    }
}

void claims_turn(void)
{
    static sandbox_t sandboxes[COUNT];
    static char said[COUNT][ROOM];
    const uint32_t any = any_below(COUNT);                             // the world tells of this sandbox
    const uint32_t other = COUNT - 1u - any;
    const bool is_running = any_bool();
    const bool is_other_running = any_bool();
    draw_limit();
    draw_sandbox(&sandboxes[any], said[any], is_running);
    draw_sandbox(&sandboxes[other], said[other], is_other_running);
    draw_world(any);
    ASSUME(world.event != EVENT_FAILED || !is_other_running);          // cases_failing_wait has several steps when nothing can be heard
    const sandbox_t before = sandboxes[any];
    const sandbox_t other_before = sandboxes[other];
    const uint32_t count = (uint32_t)before.ended.said_count;
    const uint32_t printed = count + world.said_left;
    world.said_count = count;
    const size_t ended = sandbox_wait(sandboxes, COUNT);

    const sandbox_t *after = &sandboxes[any];
    CLAIM("a wait names a step that ran, or none", ended == COUNT || (is_running && ended == any));
    CLAIM("a turn is about one sandbox", !world.is_mixed);
    CLAIM("a turn leaves every other sandbox as it is", sandboxes[other].is_running == is_other_running && sandboxes[other].ended.said_count == other_before.ended.said_count);
    if (!is_running) {
        CLAIM("a sandbox without a step stays as it is", !after->is_running && after->end == before.end && after->ended.said_count == count);
    }
    if (is_running && ended == COUNT) { claim_goes_on(&before, after); }
    if (is_running && ended == any) { claim_ended(&before, after, printed); }
    const uint32_t place = any_below(ROOM);
    const size_t said_count = after->ended.said_count;
    CLAIM("what a step has printed ends with a zero", said_count < after->said_room && said[any][said_count] == '\0');
    if (place < said_count) {
        CLAIM("what a step has printed stands there in its order", said[any][place] == letter_at(place));
    }
}

static step_t step;                                                    // too large for a stack

static void draw_step(void)
{
    static const uint32_t SIZES[4] = { 0u, 1u, BROUGHT_BYTES, BROUGHT_BYTES + 1u };
    const uint32_t kind = any_below(4u);
    words_clear(&step.words);
    if (kind == 1u) { words_add(&step.words, "gcc", ""); }
    if (kind > 1u) { words_add(&step.words, "/usr/bin/", "gcc"); }
    step.words.is_full = any_below(4u) == 0u;
    step.brought_count = SIZES[any_below(4u)];
}

void claims_start(void)
{
    static sandbox_t sandboxes[COUNT];
    static char said[ROOM];
    const uint32_t index = any_below(COUNT);
    const uint32_t room = any_below(ROOM + 1u);
    const bool is_open = any_below(8u) > 0u;
    const bool is_running = is_open && any_below(4u) == 0u;
    draw_world(index);
    draw_limit();
    draw_step();
    draw_sandbox(&sandboxes[index], said, is_running);
    if (!is_open) { sandboxes[index].limit = NULL; }
    const uint32_t looks = sandboxes[index].looks_asleep;
    const char *program = words_at(&step.words, 0u);
    const bool is_named = program != NULL && program[0] == '/' && !step.words.is_full;
    const bool may_start = is_open && is_named && !is_running && room > 0u && step.brought_count <= BROUGHT_BYTES;
    const bool has_started = sandbox_start(sandboxes, index, &step, said, room);

    const sandbox_t *sandbox = &sandboxes[index];
    CLAIM("a step starts in an open sandbox, where nothing else runs, with a full path, words and a file that fit, when every call works, and only then", has_started == (may_start && !world.has_failed));
    CLAIM("a refused step starts nothing", world.starts == (has_started ? 1u : 0u));
    CLAIM("a start never counts as an exit", !sandbox->ended.has_exited && sandbox->ended.code == -1);
    CLAIM("a start is about its own sandbox", !world.is_mixed);
    if (is_running) {
        CLAIM("a step that runs is left alone", sandbox->is_running && sandbox->looks_asleep == looks && world.files == 0u);
    }
    if (has_started) {
        CLAIM("a started step is in a state that the claims about a turn assume", sandbox->is_running && is_in_rules(sandbox));
        CLAIM("a step gets the limit of its sandbox", world.limit == &limit);
        CLAIM("a step finds the file that it brings, when there is one", world.files == (step.brought_count > 0u ? 1u : 0u));
        CLAIM("at its start, a step has printed nothing", sandbox->ended.said_count == 0u && said[0] == '\0');
    }
}

void claims_open(void)
{
    static const char LETTERS[4] = { 'a', '.', '/', '\0' };
    static sandbox_t sandboxes[COUNT + 1u];
    char path[6];
    for (uint32_t i = 0u; i < 5u; ++i) { path[i] = LETTERS[any_below(4u)]; }
    path[5] = '\0';
    const file_t files[2] = { { .path = "src/a.c", .content = NULL, .size = 0u }, { .path = path, .content = NULL, .size = 0u } };
    const uint32_t file_count = any_below(3u);
    const uint32_t momus_count = any_below(2u);
    const uint32_t index = any_below(COUNT + 1u);
    const bool has_limit = any_below(8u) > 0u;
    const bool is_open_already = any_below(8u) == 0u;
    const module_t module = { .bar = BAR_CRITICAL, .files = files, .file_count = file_count };
    const common_t common = { .count = COUNT, .files = files, .file_count = momus_count };
    draw_world(index);
    draw_limit();
    sandboxes[index] = (sandbox_t){ .limit = is_open_already ? &limit : NULL };
    const bool is_open = sandbox_open(&common, sandboxes, index, has_limit ? &limit : NULL, &module);
    const bool may_open = index < COUNT && has_limit && !is_open_already;
    const bool is_plain = file_count < 2u || (!leads_out(path) && strchr(path, '.') == NULL);
    CLAIM("a sandbox opens only at a place in the share, with a limit, and once", !is_open || may_open);
    CLAIM("no file is written outside of its folder", !world.is_led_out);
    CLAIM("a sandbox does not open without all of its files", !is_open || world.files == file_count + momus_count);
    CLAIM("a sandbox does not open after a call has failed", !is_open || !world.has_failed);
    CLAIM("a sandbox opens when it may, every path is plain and every call works", is_open || !may_open || world.has_failed || !is_plain);
    CLAIM("a sandbox that did not open leaves no folder", world.is_folder_left == is_open);
    CLAIM("an open sandbox has its limit, and one that did not open has none", is_open_already || sandboxes[index].limit == (is_open ? &limit : NULL));
    CLAIM("a sandbox opens its own folder", !world.is_mixed);
}

void claims_close(void)
{
    static sandbox_t sandboxes[COUNT];
    static char said[ROOM];
    const uint32_t index = any_below(COUNT);
    const bool is_running = any_bool();
    draw_world(index);
    draw_limit();
    draw_sandbox(&sandboxes[index], said, is_running);
    const bool is_closed = sandbox_close(sandboxes, index);
    CLAIM("a closed sandbox runs nothing, and has no limit under which a step could start", !sandboxes[index].is_running && sandboxes[index].limit == NULL);
    CLAIM("a step that was stopped never counts as exited", !sandboxes[index].ended.has_exited && sandboxes[index].ended.code == -1);
    CLAIM("a sandbox closes only when its step is gone with all that it had started", !is_closed || !is_running || (world.is_gone && world.is_closed));
    CLAIM("a sandbox closes when every call works", is_closed || world.has_failed);
    CLAIM("a sandbox closes itself and no other", !world.is_mixed);
}

void claims_zeroed(void)
{
    static sandbox_t zeroed[COUNT];
    const uint32_t any = any_below(COUNT);
    draw_world(any);
    CLAIM("zeroed memory is no exit", zeroed[any].end != END_EXITED && !zeroed[any].ended.has_exited);
    CLAIM("zeroed memory runs nothing, so a wait returns at once", sandbox_wait(zeroed, COUNT) == COUNT);
}

// writes a limit as the kernel does, and returns it; none becomes true when the kernel sets no limit
static uint64_t draw_run_limit(char *text, bool *none)
{
    *none = any_below(8u) == 0u;
    put(text, "000\n");
    const uint64_t number = draw_digits(text, 3u);
    if (*none) { put(text, "max\n"); }
    return number;
}

void claims_begin_run(void)
{
    static char *const NO_ARGUMENTS[] = { NULL };
    bool has_no[4];
    (void)memset(&world, 0, sizeof world);
    const uint64_t memory = draw_run_limit(world.run[0], &has_no[0]);
    const uint64_t swap = draw_run_limit(world.run[1], &has_no[1]);
    const uint64_t processes = draw_run_limit(world.run[2], &has_no[2]);
    put(world.run[3], "000 000\n");
    has_no[3] = any_below(8u) == 0u;
    const uint64_t quota = draw_digits(world.run[3], 3u);
    const uint64_t period = draw_digits(&world.run[3][4], 3u);
    if (has_no[3]) { put(world.run[3], "max 100\n"); }
    const uint32_t memory_max = any_below(1000u);
    const uint32_t percent_max = any_below(1000u);
    const uint32_t processes_max = any_below(1000u);
    const share_t share = { .memory_bytes = memory_max, .processor_percent = percent_max, .processes = processes_max, .steps = 1u };
    const bool has_begun = sandbox_begin(NO_ARGUMENTS, "/image", &share);
    const bool has_all = !has_no[0] && !has_no[1] && !has_no[2] && !has_no[3];
    const bool is_held = has_all && memory <= share.memory_bytes && swap == 0u && processes <= share.processes && quota * 100u <= share.processor_percent * period;
    CLAIM("a run goes on when the kernel holds it to its whole share, and every call worked, and only then", has_begun == (is_held && !world.has_failed));
}

typedef struct {
    const char *times;                         // cpu.stat
    const char *memory;                        // memory.events
    const char *processes;                     // pids.events
    const char *peak;                          // memory.peak
    const char *told;                          // what bubblewrap tells
    int32_t code;                              // of bubblewrap
} answers_t;

#define CHILD "{ \"child-pid\": 548369, \"cgroup-namespace\": 4026533028, \"ipc-namespace\": 4026533026, \"mnt-namespace\": 4026533024, \"pid-namespace\": 4026533027 }\n"

static const answers_t GOOD = {
    .times = "usage_usec 11370\nuser_usec 3264\nsystem_usec 8106\nnice_usec 0\n",
    .memory = "low 0\nhigh 0\nmax 0\noom 0\noom_kill 0\noom_group_kill 0\n",
    .processes = "max 0\n",
    .peak = "1564672\n",
    .told = CHILD "{ \"exit-code\": 0 }\n",
    .code = 0,
};

// how a step with a limit of 5 s ends after one turn with these answers, in which every call works
static end_t end_with(event_t event, const answers_t *answers)
{
    static sandbox_t sandbox;
    static char said[ROOM];
    size_t ended = 1u;
    do {
        (void)memset(&world, 0, sizeof world);
        world.event = event;
        world.code = answers->code;
        put(world.times, answers->times);
        put(world.memory, answers->memory);
        put(world.processes, answers->processes);
        put(world.peak, answers->peak);
        put(world.told, answers->told);
        draw_sandbox(&sandbox, said, true);
        limit = (limit_t){ .memory_bytes = 1u, .processes = 1u, .seconds = 5u };
        sandbox.said_room = ROOM;
        sandbox.ended.said_count = 0u;
        ended = sandbox_wait(&sandbox, 1u);
    } while (world.has_failed);
    CLAIM("the code shows the end", sandbox.ended.code == (sandbox.end == END_EXITED ? answers->code : -1) && ended == 0u);
    return sandbox.end;
}

static end_t end_with_code(const char *told, int32_t code)
{
    answers_t answers = GOOD;
    answers.told = told;
    answers.code = code;
    return end_with(EVENT_ENDED, &answers);
}

static end_t end_with_times(event_t event, const char *times)
{
    answers_t answers = GOOD;
    answers.times = times;
    return end_with(event, &answers);
}

static end_t end_with_memory(const char *memory)
{
    answers_t answers = GOOD;
    answers.memory = memory;
    return end_with(EVENT_ENDED, &answers);
}

static end_t end_with_processes(event_t event, const char *processes)
{
    answers_t answers = GOOD;
    answers.processes = processes;
    return end_with(event, &answers);
}

static end_t end_with_peak(const char *peak)
{
    answers_t answers = GOOD;
    answers.peak = peak;
    return end_with(EVENT_ENDED, &answers);
}

void cases_real_words(void)
{
    CLAIM("the real words of a good end are an exit", end_with(EVENT_ENDED, &GOOD) == END_EXITED);
    CLAIM("the real words of an end with 7 are an exit", end_with_code(CHILD "{ \"exit-code\": 7 }\n", 7) == END_EXITED);
    CLAIM("the real words of a crash are none", end_with_code(CHILD "{ \"exit-code\": 139 }\n", 139) == END_SIGNAL);
    CLAIM("the real words about a missing program are none", end_with_code(CHILD, 1) == END_NOT_STARTED);
    CLAIM("even a code of 0 is no exit when no program ran", end_with_code(CHILD, 0) == END_NOT_STARTED);
    CLAIM("a code of 128 stands for no signal", end_with_code("{ \"exit-code\": 128 }\n", 128) == END_EXITED);
    CLAIM("a code of 129 does", end_with_code("{ \"exit-code\": 129 }\n", 129) == END_SIGNAL);
    CLAIM("a code of 192 does", end_with_code("{ \"exit-code\": 192 }\n", 192) == END_SIGNAL);
    CLAIM("a code of 193 does not", end_with_code("{ \"exit-code\": 193 }\n", 193) == END_EXITED);
    CLAIM("the real words about 40 children in a cgroup for 16 are no exit", end_with_processes(EVENT_ENDED, "max 27\n") == END_PROCESSES);
}

void cases_numbers(void)
{
    CLAIM("the last microsecond of its time is within the limit", end_with_times(EVENT_ENDED, "usage_usec 5000000\n") == END_EXITED);
    CLAIM("the next one is not", end_with_times(EVENT_ENDED, "usage_usec 5000001\n") == END_TIME);
    CLAIM("no time at all is no answer", end_with_times(EVENT_ENDED, "usage_usec 0\n") == END_UNKNOWN);
    CLAIM("the largest number is read right", end_with_times(EVENT_ENDED, "usage_usec 18446744073709551615\n") == END_TIME);
    CLAIM("a number that does not fit is no answer", end_with_times(EVENT_ENDED, "usage_usec 18446744073709551616\n") == END_UNKNOWN);
    CLAIM("a number ends at the first sign that is no digit", end_with_code("{ \"exit-code\": 7}\n", 7) == END_EXITED);
    CLAIM("a line without a number is no answer", end_with_times(EVENT_ENDED, "usage_usec \n") == END_UNKNOWN);
    CLAIM("a missing line about time is no answer", end_with_times(EVENT_ENDED, "") == END_UNKNOWN);
    CLAIM("a missing line about memory is no answer", end_with_memory("oom_kill 0\n") == END_UNKNOWN);
    CLAIM("a missing line about killed processes is no answer", end_with_memory("oom 0\n") == END_UNKNOWN);
    CLAIM("a missing line about refused processes is no answer", end_with_processes(EVENT_ENDED, "\n") == END_UNKNOWN);
    CLAIM("a missing number for the most memory is no answer", end_with_peak("max\n") == END_UNKNOWN);
    CLAIM("a look that cannot read the time ends the step", end_with_times(EVENT_LOOK, "") == END_UNKNOWN);
    CLAIM("a look that finds too much time ends the step", end_with_times(EVENT_LOOK, "usage_usec 5000001\n") == END_TIME);
    CLAIM("a look that finds a refused process ends the step", end_with_processes(EVENT_LOOK, "max 1\n") == END_PROCESSES);
}

static bool begins_with(const char *memory, const char *swap, const char *processes, const char *processors)
{
    static char *const NO_ARGUMENTS[] = { NULL };
    static const share_t SHARE = { .memory_bytes = 33439813600u, .processor_percent = 1000u, .processes = 162u, .steps = 10u };
    bool has_begun = false;
    do {
        (void)memset(&world, 0, sizeof world);
        put(world.run[0], memory);
        put(world.run[1], swap);
        put(world.run[2], processes);
        put(world.run[3], processors);
        has_begun = sandbox_begin(NO_ARGUMENTS, "/image", &SHARE);
    } while (world.has_failed);
    return has_begun;
}

void cases_run(void)
{
    CLAIM("the real words of a run inside its share let it go on", begins_with("33439809536\n", "0\n", "162\n", "1000000 100000\n"));
    CLAIM("a run without a limit on memory does not go on", !begins_with("max\n", "0\n", "162\n", "1000000 100000\n"));
    CLAIM("a run that may swap does not go on", !begins_with("33439809536\n", "max\n", "162\n", "1000000 100000\n"));
    CLAIM("a run without a limit on processes does not go on", !begins_with("33439809536\n", "0\n", "max\n", "1000000 100000\n"));
    CLAIM("a run without a limit on processors does not go on", !begins_with("33439809536\n", "0\n", "162\n", "max 100000\n"));
    CLAIM("a run with one process too many does not go on", !begins_with("33439809536\n", "0\n", "163\n", "1000000 100000\n"));
    CLAIM("a run with a little more of the processors does not go on", !begins_with("33439809536\n", "0\n", "162\n", "1000001 100000\n"));
    CLAIM("a share of the processors without its period does not count", !begins_with("33439809536\n", "0\n", "162\n", "1000000\n"));
    CLAIM("a period that the kernel would never take does not count", !begins_with("33439809536\n", "0\n", "162\n", "1000000 1000001\n"));
}

static void write_time(uint32_t time_us)
{
    uint32_t rest = time_us;
    put(world.times, "usage_usec 0000000\n");
    for (uint32_t i = 0u; i < 7u; ++i) {
        world.times[17u - i] = (char)('0' + (char)(rest % 10u));
        rest /= 10u;
    }
}

// looks at a step that sleeps at each look, until it ends or was seen looks_max times; it works for work_us between two looks
static uint32_t count_looks(sandbox_t *sandbox, uint32_t looks_max, uint32_t work_us)
{
    static char said[ROOM];
    draw_sandbox(sandbox, said, true);
    limit = (limit_t){ .memory_bytes = 1u, .processes = 1u, .seconds = 9u };
    sandbox->time_us_stirred = 0u;
    sandbox->looks_asleep = 0u;
    uint32_t looks = 0u;
    while (sandbox->is_running && looks < looks_max) {
        const sandbox_t before = *sandbox;
        (void)memset(&world, 0, sizeof world);
        world.event = EVENT_LOOK;
        world.is_asleep = true;
        put(world.memory, GOOD.memory);
        put(world.processes, GOOD.processes);
        put(world.peak, GOOD.peak);
        write_time((looks + 1u) * work_us);
        const size_t ended = sandbox_wait(sandbox, 1u);
        CLAIM("a look ends the step or leaves it running", (ended == 0u) == !sandbox->is_running);
        if (world.has_failed) {
            *sandbox = before;                                         // the same look once more, until every call works
        } else {
            ++looks;
        }
    }
    return looks;
}

void cases_asleep(void)
{
    static sandbox_t sandbox;
    CLAIM("a step that only sleeps ends at its last look", count_looks(&sandbox, 200u, 0u) == SANDBOX_LOOKS_ASLEEP && sandbox.end == END_ASLEEP);
    CLAIM("so does one that wakes and does next to nothing", count_looks(&sandbox, 200u, 99u) == SANDBOX_LOOKS_ASLEEP && sandbox.end == END_ASLEEP);
    CLAIM("a step that works a little between its sleeps goes on", count_looks(&sandbox, 200u, 1000u) == 200u && sandbox.is_running);
    CLAIM("it still ends when its time is up", count_looks(&sandbox, 20000u, 1000u) == 9001u && sandbox.end == END_TIME);
}

void cases_unknown_sandbox(void)
{
    static sandbox_t sandboxes[COUNT];
    static char said[ROOM];
    draw_sandbox(&sandboxes[0], said, true);
    draw_world(COUNT);
    world.event = EVENT_ENDED;
    CLAIM("news of a sandbox outside of the list ends nothing", sandbox_wait(sandboxes, COUNT) == COUNT && sandboxes[0].is_running && !world.is_gone);
}

void cases_failing_wait(void)
{
    static sandbox_t sandboxes[COUNT];
    static char said[COUNT][ROOM];
    for (uint32_t i = 0u; i < COUNT; ++i) { draw_sandbox(&sandboxes[i], said[i], true); }
    for (uint32_t i = 0u; i < COUNT; ++i) {
        draw_world(i);
        world.event = EVENT_FAILED;
        CLAIM("when nothing can be heard any more, the steps end one after another", sandbox_wait(sandboxes, COUNT) == i && !sandboxes[i].is_running);
        CLAIM("such an end is no exit", sandboxes[i].end == END_UNKNOWN && !sandboxes[i].ended.has_exited);
    }
}
