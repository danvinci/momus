// sandbox_claims.c: a step has exited only when it ended by itself, within its limits, and every call of the operating system worked
//
// This file stands in for system.c: any of its calls may fail or tell nonsense, and world holds what has truly become of the step
// claims_start shows that a started step is in a state that is_in_rules accepts; claims_turn takes any such state and any event, so it covers a life of any length
// The cases hold what the kernel 6.12 and bubblewrap 0.10 really say
#include "momus.h"
#include "sandbox.h"
#include <string.h>

#define COUNT 2u                               // sandboxes side by side
#define ROOM 5u                                // bytes for what a step prints, so few that it often says too much
#define SAID_FILE 7                            // the numbers of the two pipes
#define TOLD_FILE 8
#define STIR_US 10000u                         // the least processor time that counts as work, stated again

void claims_begin_run(void);
void claims_open(void);
void claims_start(void);
void claims_turn(void);
void claims_close(void);
void cases_real_words(void);
void cases_numbers(void);

typedef enum {
    FATE_ENDED = 0,                            // the program ended with a code, which may stand for a signal
    FATE_NOT_STARTED,                          // bubblewrap could not start it, and ended with a code of its own
    FATE_BOX_KILLED,                           // a signal ended bubblewrap itself
    FATE_TWO_CODES,                            // bubblewrap told one code and ended with another
} fate_t;

static struct {
    size_t index;                              // the sandbox that all calls should be about
    bool is_mixed;                             // a call was about another one
    bool has_failed;                           // a call has not worked, or told nothing that can be read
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
    bool is_place_free;                        // one more step may run on this machine
    bool is_ended;                             // system_end was called
    bool is_closed;                            // system_close was called
    bool is_left;                              // one of the calls that clean up has failed
    bool is_noted;                             // system_note was called
    uint32_t starts;                           // how many steps were started
    const limit_t *limit;                      // the limit of the last one
    uint32_t files;                            // how many files were written
    bool is_led_out;                           // one of them would have left its folder
    bool has_folder;                           // the folder of the sandbox stands there
    size_t before;                             // whose /out it shows, or SANDBOX_NONE
    char times[80];                            // cpu.stat
    char peak[80];                             // memory.peak
    char memory[80];                           // memory.events
    char processes[80];                        // pids.events
    char told[300];                            // what bubblewrap tells
    char run[4][40];                           // memory.max, memory.swap.max, pids.max and cpu.max of the whole run
} world;
static limit_t limit;                          // the one of every sandbox here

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

static bool cleans(size_t index)
{
    const bool is_good = works_for(index);
    world.is_left = world.is_left || !is_good;
    return is_good;
}

static char letter_at(uint32_t place) { return (char)('a' + (char)(place % 26u)); }        // what the program prints at that place

static bool leads_out(const char *path)        // a part of it is empty, . or ..
{
    for (size_t i = 0u; i == 0u || path[i - 1u] != '\0'; ++i) {
        size_t dots = 0u;
        while (dots < 2u && path[i + dots] == '.') { ++dots; }
        const bool is_first = i == 0u || path[i - 1u] == '/';
        if (is_first && (path[i + dots] == '/' || path[i + dots] == '\0')) { return true; }
    }
    return false;
}

static size_t put(char *text, const char *content)
{
    const size_t length = strlen(content);
    (void)memcpy(text, content, length + 1u);
    return length;
}

static bool copy_text(const char *content, char *text, size_t room)
{
    const size_t length = put(text, content);
    CLAIM("what the kernel and bubblewrap tell finds room", length < room);
    return true;
}

void system_note(const char *words) { world.is_noted = words[0] != '\0'; }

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
    while (file < 3u && strcmp(name, FILES[file]) != 0) { ++file; }
    return works() && copy_text(world.run[file], text, room);
}

bool system_open_folder(size_t index)
{
    world.has_folder = true;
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

bool system_show_before(size_t index, size_t before)
{
    world.before = before;
    return works_for(index);
}

bool system_close_folder(size_t index)
{
    world.has_folder = false;
    return cleans(index);
}

bool system_start(size_t index, const limit_t *step_limit, const char *const *box, const words_t *step, process_t *process)
{
    (void)box;
    (void)step;
    if (!works_for(index)) { return false; }
    ++world.starts;
    world.limit = step_limit;
    *process = (process_t){ .said = SAID_FILE, .told = TOLD_FILE };
    return true;
}

bool system_take_place(const process_t *process, bool *has_place)
{
    (void)process;
    *has_place = world.is_place_free;
    return works();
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
    if (from == SAID_FILE) {
        *count = read_said(text, room);
    } else {
        *count = world.is_told ? 0u : put(text, world.told);
        world.is_told = true;
    }
    return works();
}

bool system_read_group(size_t index, const char *name, char *text, size_t room)
{
    const char *content = world.processes;
    if (strcmp(name, "cpu.stat") == 0) { content = world.times; }
    if (strcmp(name, "memory.peak") == 0) { content = world.peak; }
    if (strcmp(name, "memory.events") == 0) { content = world.memory; }
    return works_for(index) && copy_text(content, text, room);
}

bool system_is_asleep(size_t index)
{
    world.is_mixed = world.is_mixed || index != world.index;
    return world.is_asleep;
}

bool system_end(size_t index, const process_t *process, int32_t *code)
{
    (void)process;
    world.is_ended = true;
    const bool has_come_first = world.event == EVENT_ENDED || any_bool();      // a step may end by itself just before it is killed
    *code = has_come_first ? world.code : -1;
    return cleans(index);
}

bool system_close(size_t index, const process_t *process)
{
    (void)process;
    world.is_closed = true;
    return cleans(index);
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
    static const uint32_t CODES[8] = { 0u, 0u, 0u, 1u, 128u, 129u, 192u, 193u };      // a signal begins and ends at the last four
    const uint32_t kind = any_below(8u);
    const uint32_t any_code = any_below(256u);
    const uint32_t code = any_bool() ? CODES[any_code % 8u] : any_code;
    const uint32_t other = (code + any_below(255u) + 1u) % 256u;       // never the same
    world.fate = FATES[kind];
    world.code = world.fate == FATE_BOX_KILLED ? -1 : (int32_t)code;
    const uint32_t told = world.fate == FATE_TWO_CODES ? other : code;
    (void)put(world.told, world.fate == FATE_NOT_STARTED ? "{ \"child-pid\": 000 }\n" : "{ \"exit-code\": 000 }\n");
    world.told[15] = (char)('0' + (char)(told / 100u));
    world.told[16] = (char)('0' + (char)(told / 10u % 10u));
    world.told[17] = (char)('0' + (char)(told % 10u));
}

static void draw_use(void)
{
    (void)put(world.times, "usage_usec 00000000\nuser_usec 7\n");
    (void)put(world.peak, "000\n");
    (void)put(world.memory, "max 3\noom 0\noom_kill 0\n");
    (void)put(world.processes, "max 0\n");
    world.time_us = draw_digits(&world.times[11], 8u);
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
    world.is_place_free = any_bool();
    world.before = SANDBOX_NONE;
    draw_told();
    draw_use();
    limit = (limit_t){ .memory_bytes = 1u, .processes = 1u, .seconds = any_below(100u) };
}

static bool is_in_rules(const sandbox_t *sandbox)                      // what claims_turn assumes of a step that runs
{
    const ended_t *ended = &sandbox->ended;
    const bool has_room = ended->said == sandbox->said && ended->said_count < sandbox->said_room;
    const bool has_not_ended = sandbox->is_running && !ended->has_exited && ended->code == -1 && sandbox->end != END_EXITED;
    return has_room && has_not_ended && sandbox->looks_asleep < SANDBOX_LOOKS_ASLEEP && sandbox->limit == &limit;
}

static void draw_sandbox(sandbox_t *sandbox, char *said, bool is_running)
{
    const uint32_t room = any_below(ROOM) + 1u;
    const uint32_t count = any_below(room);
    const bool has_place = any_below(4u) > 0u;
    const uint32_t looks = any_below(SANDBOX_LOOKS_ASLEEP);
    const uint64_t since = any_below(2u * STIR_US);                    // the processor time that it has taken since it last did some work
    for (uint32_t i = 0u; i < count; ++i) { said[i] = letter_at(i); }
    said[count] = '\0';
    *sandbox = (sandbox_t){
        .limit = &limit,
        .end = END_NOT_STARTED,
        .ended = { .has_exited = false, .code = -1, .said = said, .said_count = count },
        .is_running = is_running,
        .has_place = has_place,
        .process = { .said = SAID_FILE, .told = TOLD_FILE },
        .time_us_stirred = world.time_us > since ? world.time_us - since : 0u,
        .looks_asleep = looks,
        .said = said,
        .said_room = room,
    };
}

static bool has_got_all(void) { return world.refused == 0u && world.killed == 0u && world.lacking == 0u; }

static bool is_in_time(void) { return world.time_us <= (uint64_t)limit.seconds * 1000000u; }

// a look at a step that runs either finds work done or counts, so that a step that sleeps has an end
static void claim_look(const sandbox_t *before, const sandbox_t *after)
{
    const bool has_worked = world.time_us - before->time_us_stirred >= STIR_US;
    const uint32_t looks = before->looks_asleep + (world.is_asleep ? 1u : 0u);
    CLAIM("a look lets a step go on only within its limits", has_got_all() && is_in_time());
    CLAIM("a look at a step that sleeps counts, unless it has worked since", after->looks_asleep == (has_worked ? 0u : looks));
    CLAIM("the next look counts from the last work", after->time_us_stirred == (has_worked ? world.time_us : before->time_us_stirred));
}

static void claim_goes_on(const sandbox_t *before, const sandbox_t *after)
{
    CLAIM("a step that goes on is left alive", !world.is_ended && !world.is_closed);
    CLAIM("a step that goes on stays in a state that these claims assume", is_in_rules(after));
    CLAIM("no step goes on after its program has ended or a call has failed", world.event != EVENT_ENDED && !world.has_failed);
    if (world.event == EVENT_LOOK && before->has_place) { claim_look(before, after); }
    if (world.event == EVENT_LOOK && !before->has_place) {
        CLAIM("a step that waits begins when a place is free, and is not judged before", after->has_place == world.is_place_free && after->looks_asleep == before->looks_asleep);
    }
}

static void claim_ended(const sandbox_t *before, const sandbox_t *after, uint32_t printed)
{
    const ended_t *how = &after->ended;
    const bool is_signal = world.code >= 129 && world.code <= 192;     // a shell's way to name the signals from 1 to 64
    const bool has_fitted = printed + 1u < before->said_room;
    const bool is_exit = world.fate == FATE_ENDED && !is_signal && world.event == EVENT_ENDED && world.time_us > 0u;
    CLAIM("a step has exited when its program ended by itself, within every limit, and every call worked, and only then",
        how->has_exited == (is_exit && has_got_all() && is_in_time() && has_fitted && !world.has_failed));
    CLAIM("an exit shows the code of the program, and any other end shows none", how->code == (how->has_exited ? world.code : -1));
    CLAIM("the reason says exit when the step has exited, and only then", (after->end == END_EXITED) == how->has_exited);
    CLAIM("a step that has ended is gone with all that it had started", !after->is_running && world.is_ended && world.is_closed);
    CLAIM("all that a step printed before its exit is there", !how->has_exited || how->said_count == printed);
    CLAIM("a step hangs only when it slept at its last look", after->end != END_ASLEEP || (world.is_asleep && before->looks_asleep + 1u == SANDBOX_LOOKS_ASLEEP));
    if (world.has_failed) { return; }
    CLAIM("without a failed call, every end has a reason, unless bubblewrap contradicts itself or no time was counted", after->end != END_UNKNOWN || world.fate == FATE_TWO_CODES || world.time_us == 0u);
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
    draw_world(any);
    draw_sandbox(&sandboxes[any], said[any], is_running);
    draw_sandbox(&sandboxes[other], said[other], is_other_running);
    ASSUME(is_running || !is_other_running);                           // because: system_wait tells only of a step that runs
    ASSUME(world.event != EVENT_FAILED || any == 0u || !is_other_running);     // because: when nothing can be heard, the first step that runs ends
    const sandbox_t before = sandboxes[any];
    const uint32_t count = (uint32_t)before.ended.said_count;
    const uint32_t printed = count + world.said_left;
    world.said_count = count;
    const size_t ended = sandbox_wait(sandboxes, COUNT);

    const sandbox_t *after = &sandboxes[any];
    const size_t said_count = after->ended.said_count;
    CLAIM("a wait names the step that it is about, or none", ended == COUNT || (is_running && ended == any));
    CLAIM("a turn is about one sandbox", !world.is_mixed && sandboxes[other].is_running == is_other_running);
    if (is_running && ended == COUNT) { claim_goes_on(&before, after); }
    if (is_running && ended == any) { claim_ended(&before, after, printed); }
    CLAIM("what a step has printed ends with a zero", said_count < after->said_room && said[any][said_count] == '\0');
    const uint32_t place = any_below(ROOM);
    if (place < said_count) {
        CLAIM("what a step has printed stands there in its order", said[any][place] == letter_at(place));
    }
}

static step_t step;                                                    // too large for a stack

void claims_start(void)
{
    static const uint32_t SIZES[4] = { 0u, 1u, BROUGHT_BYTES, BROUGHT_BYTES + 1u };
    static const char *const PROGRAMS[4] = { NULL, "gcc", "/usr/bin/gcc", "/out/program" };
    static sandbox_t sandboxes[COUNT];
    static char said[ROOM];
    const uint32_t index = any_below(COUNT);
    const uint32_t room = any_below(ROOM + 1u);
    const uint32_t program = any_below(4u);
    const bool is_open = any_below(8u) > 0u;
    const bool is_running = is_open && any_below(4u) == 0u;
    draw_world(index);
    draw_sandbox(&sandboxes[index], said, is_running);
    if (!is_open) { sandboxes[index].limit = NULL; }
    words_clear(&step.words);
    if (PROGRAMS[program] != NULL) { words_add(&step.words, PROGRAMS[program], ""); }
    step.words.is_full = any_below(4u) == 0u;
    step.brought_count = SIZES[any_below(4u)];
    const bool may_start = is_open && !is_running && program >= 2u && !step.words.is_full && room > 0u && step.brought_count <= BROUGHT_BYTES;
    const sandbox_t before = sandboxes[index];
    const bool has_started = sandbox_start(sandboxes, index, &step, said, room);

    const sandbox_t *sandbox = &sandboxes[index];
    CLAIM("a step starts in an open sandbox, where nothing else runs, with a full path, words and a file that fit, when every call works, and only then",
        has_started == (may_start && !world.has_failed));
    CLAIM("a refused step leaves nothing that runs", has_started || is_running || (!sandbox->is_running && world.is_ended == (world.starts > 0u)));
    CLAIM("a start never counts as an exit", !sandbox->ended.has_exited && sandbox->ended.code == -1);
    CLAIM("a start is about its own sandbox", !world.is_mixed);
    if (is_running) {
        CLAIM("a step that runs is left alone", sandbox->is_running && sandbox->looks_asleep == before.looks_asleep && world.files + world.starts == 0u);
    }
    if (has_started) {
        CLAIM("a started step is in a state that the claims about a turn assume", is_in_rules(sandbox));
        CLAIM("a step gets the limit of its sandbox", world.limit == &limit);
        CLAIM("a step begins when a place is free, and waits otherwise", sandbox->has_place == world.is_place_free);
        CLAIM("a step finds the file that it brings, when there is one", world.files == (step.brought_count > 0u ? 1u : 0u));
        CLAIM("at its start, a step has printed nothing", sandbox->ended.said_count == 0u && said[0] == '\0');
    }
}

void claims_open(void)
{
    static const char LETTERS[4] = { 'a', '.', '/', '\0' };
    static sandbox_t sandboxes[COUNT];
    char path[6] = { '\0' };
    for (uint32_t i = 0u; i < 5u; ++i) { path[i] = LETTERS[any_below(4u)]; }
    const file_t files[2] = { { .path = "src/a.c", .content = NULL, .size = 0u }, { .path = path, .content = NULL, .size = 0u } };
    const uint32_t file_count = any_below(3u);
    const uint32_t momus_count = any_below(2u);
    const uint32_t needed = any_below(COUNT + 1u);                     // COUNT stands for no need
    const bool has_limit = any_below(8u) > 0u;
    const bool is_open_already = any_below(8u) == 0u;
    const bool is_needed_open = any_below(4u) > 0u;
    const bool is_needed_running = is_needed_open && any_below(4u) == 0u;
    const module_t module = { .bar = BAR_CRITICAL, .files = files, .file_count = file_count };
    const size_t before = needed == COUNT ? SANDBOX_NONE : needed;
    const contents_t contents = { .limit = has_limit ? &limit : NULL, .module = &module, .momus_files = files, .momus_count = momus_count, .before = before };
    draw_world(0u);
    sandboxes[1] = (sandbox_t){ .limit = is_needed_open ? &limit : NULL, .is_running = is_needed_running };
    sandboxes[0] = (sandbox_t){ .limit = is_open_already ? &limit : NULL };
    const bool is_open = sandbox_open(sandboxes, 0u, &contents);
    const bool has_need = needed == COUNT || (needed == 1u && is_needed_open && !is_needed_running);
    const bool may_open = has_limit && !is_open_already && has_need;
    const bool is_plain = file_count < 2u || (!leads_out(path) && strchr(path, '.') == NULL);
    CLAIM("a sandbox opens once, with a limit, and behind an open sandbox where nothing runs", !is_open || may_open);
    CLAIM("a sandbox opens when it may, every path is plain and every call works", is_open || !may_open || world.has_failed || !is_plain);
    CLAIM("a sandbox does not open after a call has failed, or without all of its files", !is_open || (!world.has_failed && world.files == file_count + momus_count));
    CLAIM("a sandbox shows what the check that it needs has left, and nothing else", !is_open || world.before == before);
    CLAIM("no file is written outside of its folder", !world.is_led_out);
    CLAIM("a sandbox that did not open leaves no folder and has no limit", world.has_folder == is_open && (is_open_already || (sandboxes[0].limit != NULL) == is_open));
    CLAIM("a sandbox opens its own folder", !world.is_mixed);
}

void claims_close(void)
{
    static sandbox_t sandboxes[COUNT];
    static char said[ROOM];
    const uint32_t index = any_below(COUNT);
    const bool is_running = any_bool();
    draw_world(index);
    draw_sandbox(&sandboxes[index], said, is_running);
    const bool is_closed = sandbox_close(sandboxes, index);
    const sandbox_t *sandbox = &sandboxes[index];
    CLAIM("a closed sandbox runs nothing, and has no limit under which a step could start", !sandbox->is_running && sandbox->limit == NULL);
    CLAIM("a step that was stopped is gone, and never counts as exited", world.is_ended == is_running && !sandbox->ended.has_exited && sandbox->ended.code == -1);
    CLAIM("a sandbox closes when nothing of it is left, and only then", is_closed == !world.is_left);
    CLAIM("a sandbox closes itself and no other", !world.is_mixed);
}

void claims_begin_run(void)
{
    static char *const NO_ARGUMENTS[] = { NULL };
    static const char *const WRONG[5] = { "max\n", "max\n", "max\n", "100\n", "max 100\n" };
    uint64_t numbers[4];                                               // of memory, swap, processes and processors
    (void)memset(&world, 0, sizeof world);
    for (uint32_t i = 0u; i < 4u; ++i) {
        (void)put(world.run[i], i == 3u ? "000 000\n" : "000\n");
        numbers[i] = draw_digits(world.run[i], 3u);
    }
    const uint64_t period = draw_digits(&world.run[3][4], 3u);
    const uint32_t wrong = any_below(10u);                             // one of them has no limit, or only half of one, when this is below 5
    if (wrong < 5u) { (void)put(world.run[wrong < 3u ? wrong : 3u], WRONG[wrong]); }
    const uint32_t memory_max = any_below(1000u);
    const uint32_t percent_max = any_below(1000u);
    const uint32_t processes_max = any_below(1000u);
    const share_t share = { .memory_bytes = memory_max, .processor_percent = percent_max, .processes = processes_max, .steps = 1u };
    const bool has_begun = sandbox_begin(NO_ARGUMENTS, "/image", &share);
    const bool is_held = wrong >= 5u &&numbers[0] <= memory_max && numbers[1] == 0u && numbers[2] <= processes_max && numbers[3] * 100u <= percent_max * period;
    CLAIM("a run goes on when the kernel holds it to its whole share, and every call worked, and only then", has_begun == (is_held && !world.has_failed));
    CLAIM("a run that does not go on says why", world.has_failed || world.is_noted == !has_begun);
}

#define TIMES "usage_usec 11370\nuser_usec 3264\nsystem_usec 8106\nnice_usec 0\n"
#define MEMORY "low 0\nhigh 0\nmax 0\noom 0\noom_kill 0\noom_group_kill 0\n"
#define CHILD "{ \"child-pid\": 548369, \"cgroup-namespace\": 4026533028, \"ipc-namespace\": 4026533026, \"mnt-namespace\": 4026533024, \"pid-namespace\": 4026533027 }\n"
#define CODE(number) "{ \"exit-code\": " #number " }\n"

// how a step with a limit of 5 s ends when the kernel and bubblewrap say this, and every call works
static end_t end_with(const char *times, const char *memory, const char *processes, const char *told, int32_t code)
{
    static sandbox_t sandbox;
    static char said[ROOM];
    do {
        draw_world(0u);
        draw_sandbox(&sandbox, said, true);
        world.event = EVENT_ENDED;
        world.code = code;
        world.said_left = 0u;
        limit.seconds = 5u;
        sandbox.said_room = ROOM + 1u;
        (void)put(world.times, times);
        (void)put(world.memory, memory);
        (void)put(world.processes, processes);
        (void)put(world.peak, "1564672\n");
        (void)put(world.told, told);
    } while (sandbox_wait(&sandbox, 1u) != 0u || world.has_failed);
    return sandbox.end;
}

void cases_real_words(void)
{
    CLAIM("a good end is an exit", end_with(TIMES, MEMORY, "max 0\n", CHILD CODE(0), 0) == END_EXITED);
    CLAIM("an end with 7 is an exit", end_with(TIMES, MEMORY, "max 0\n", CHILD CODE(7), 7) == END_EXITED);
    CLAIM("a crash is none", end_with(TIMES, MEMORY, "max 0\n", CHILD CODE(139), 139) == END_SIGNAL);
    CLAIM("a missing program never ran", end_with(TIMES, MEMORY, "max 0\n", CHILD, 1) == END_NOT_STARTED);
    CLAIM("40 children in a cgroup for 16 are too many", end_with(TIMES, MEMORY, "max 27\n", CHILD CODE(0), 0) == END_PROCESSES);
}

void cases_numbers(void)
{
    CLAIM("the last microsecond of its time is within the limit", end_with("usage_usec 5000000\n", MEMORY, "max 0\n", CODE(0), 0) == END_EXITED);
    CLAIM("the largest number is read right", end_with("usage_usec 18446744073709551615\n", MEMORY, "max 0\n", CODE(0), 0) == END_TIME);
    CLAIM("a number that does not fit is no answer", end_with(TIMES, "oom 18446744073709551616\noom_kill 0\n", "max 0\n", CODE(0), 0) == END_UNKNOWN);
    CLAIM("a number ends at the first sign that is no digit", end_with(TIMES, MEMORY, "max 0\n", "{ \"exit-code\": 7}\n", 7) == END_EXITED);
}
