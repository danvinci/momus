#include "sandbox.h"
#include <string.h>

#define SECOND_US 1000000u
#define STIR_US 10000u                         // less processor time than this is no work, so a program that only wakes and sleeps hangs too
#define TEXT_ROOM 1024u
#define SIGNAL_BASE 128u                       // bubblewrap adds this to the number of the signal that ended the program
#define SIGNAL_LAST 64u

// bubblewrap starts in the folder of the sandbox, and the image stands beside that one
static const char *const BOX[] = {
    "/usr/bin/bwrap", "--unshare-all", "--die-with-parent", "--setenv", "HOME", "/tmp", "--setenv", "LC_ALL", "C",
    "--ro-bind", "../image/usr", "/usr", "--ro-bind", "../image/etc", "/etc", "--ro-bind", "../image/opt", "/opt",
    "--symlink", "usr/bin", "/bin", "--symlink", "usr/lib64", "/lib64", "--symlink", "usr/lib", "/lib",
    "--proc", "/proc", "--dev", "/dev", "--tmpfs", "/tmp",
    "--ro-bind", "project", "/project", "--ro-bind", "momus", "/momus", "--ro-bind", "before", "/before", "--bind", "out", "/out",
    "--chdir", "/project", "--json-status-fd", "3", "--block-fd", "4", "--", NULL,
};

typedef enum {
    HEARD_FAILED = 0,                          // the pipe could not be read
    HEARD_SOME,                                // more may come
    HEARD_ALL,                                 // the pipe is closed, and all that came through it stands in the text
    HEARD_TOO_MUCH,                            // the text is full
} heard_t;

typedef struct {
    cost_t cost;                               // the time and the memory
    uint64_t memory_refused;                   // how often the step got no more memory
    uint64_t memory_killed;                    // how many of its processes that ended
    uint64_t processes_refused;                // how often it got no more processes
} use_t;

// the number behind the first place where key stands; false when there is none
static bool find_number(const char *text, const char *key, uint64_t *number)
{
    const char *place = strstr(text, key);
    if (place == NULL) { return false; }
    const char *digits = place + strlen(key);
    uint64_t value = 0u;
    size_t count = 0u;
    while (digits[count] >= '0' && digits[count] <= '9') {
        const uint64_t digit = (uint64_t)(digits[count] - '0');
        if (value > (UINT64_MAX - digit) / 10u) { return false; }
        value = value * 10u + digit;
        ++count;
    }
    *number = value;
    return count > 0u;
}

// whether the cgroup of the whole run holds it to at most that much; the kernel writes the word max where there is no limit
static bool is_run_held(const char *name, uint64_t most, const char *otherwise)
{
    char text[TEXT_ROOM];
    uint64_t number = 0u;
    if (!system_read_run(name, text, sizeof text)) { return false; }
    const bool is_held = find_number(text, "", &number) && number <= most;
    if (!is_held) { system_note(otherwise); }
    return is_held;
}

static bool is_run_held_to_processors(uint64_t percent)
{
    char text[TEXT_ROOM];
    uint64_t quota_us = 0u;                    // what the run may take in each period
    uint64_t period_us = 0u;
    if (!system_read_run("cpu.max", text, sizeof text)) { return false; }
    const bool is_known = find_number(text, "", &quota_us) && find_number(text, " ", &period_us);
    const bool is_held = is_known && quota_us * 100u <= percent * period_us;
    if (!is_held) { system_note("the run is not held to its processors"); }
    return is_held;
}

bool sandbox_begin(char *const arguments[], const char *image, const share_t *share)
{
    if (!system_begin(arguments, image, share)) { return false; }
    if (!is_run_held("memory.max", share->memory_bytes, "the run is not held to its memory")) { return false; }
    if (!is_run_held("memory.swap.max", 0u, "the run may swap")) { return false; }
    if (!is_run_held("pids.max", share->processes, "the run is not held to its processes")) { return false; }
    return is_run_held_to_processors(share->processor_percent);
}

// true when every part of the path holds more than dots, so that the path stays in the folder where it starts
static bool is_inside(const char *path)
{
    bool has_name = false;                     // of the part that ends before place
    for (const char *place = path; *place != '\0'; ++place) {
        if (*place == '/' && !has_name) { return false; }
        has_name = *place != '/' && (has_name || *place != '.');
    }
    return has_name;
}

static bool write_files(size_t index, const char *folder, const file_t *files, size_t count)
{
    if (!system_make_folder(index, folder)) { return false; }
    for (size_t i = 0u; i < count; ++i) {
        if (!is_inside(files[i].path)) { return false; }
        if (!system_write_file(index, folder, files[i].path, files[i].content, files[i].size)) { return false; }
    }
    return true;
}

static bool fill_folder(size_t index, const contents_t *contents)
{
    if (!system_open_folder(index)) { return false; }
    if (!write_files(index, "project", contents->module->files, contents->module->file_count)) { return false; }
    if (!write_files(index, "momus", contents->momus_files, contents->momus_count)) { return false; }
    if (!system_make_folder(index, "out") || !system_make_folder(index, "before")) { return false; }
    return contents->before == SANDBOX_NONE || system_show_before(index, contents->before);
}

bool sandbox_open(sandbox_t *sandboxes, size_t index, const contents_t *contents)
{
    const size_t before = contents->before;
    if (contents->limit == NULL || sandboxes[index].limit != NULL) { return false; }
    if (before != SANDBOX_NONE && (sandboxes[before].limit == NULL || sandboxes[before].is_running)) { return false; }
    if (fill_folder(index, contents)) {
        (void)memset(&sandboxes[index], 0, sizeof sandboxes[index]);
        sandboxes[index].limit = contents->limit;
        return true;
    }
    const bool is_removed = system_close_folder(index);
    (void)is_removed;                          // if not, the next try to open this sandbox fails too
    return false;
}

// takes once what a pipe holds, and keeps a zero behind it; a text without any room left counts as too much, whether or not more would come
static heard_t take(int from, char *text, size_t room, size_t *used)
{
    size_t count = 0u;
    if (*used + 1u >= room) { return HEARD_TOO_MUCH; }
    const bool is_read = system_read(from, &text[*used], room - 1u - *used, &count);
    *used += is_read ? count : 0u;
    text[*used] = '\0';                        // also when a read has failed on its way
    if (!is_read) { return HEARD_FAILED; }
    return count == 0u ? HEARD_ALL : HEARD_SOME;
}

static heard_t take_all(int from, char *text, size_t room, size_t *used)
{
    heard_t heard = HEARD_SOME;
    while (heard == HEARD_SOME) { heard = take(from, text, room, used); }
    return heard;
}

// a reason to stop the step, or END_EXITED when there is none
static end_t judge_words(heard_t heard)
{
    if (heard == HEARD_TOO_MUCH) { return END_SAID_TOO_MUCH; }
    return heard == HEARD_FAILED ? END_UNKNOWN : END_EXITED;
}

static bool read_group_number(size_t index, const char *name, const char *key, uint64_t *number)
{
    char text[TEXT_ROOM];
    return system_read_group(index, name, text, sizeof text) && find_number(text, key, number);
}

// asks the kernel what the step has used so far; false when one of the answers is missing
static bool read_use(size_t index, use_t *use)
{
    (void)memset(use, 0, sizeof *use);
    const bool has_time = read_group_number(index, "cpu.stat", "usage_usec ", &use->cost.time_us);
    const bool has_memory = read_group_number(index, "memory.peak", "", &use->cost.memory_bytes);
    const bool has_refused = read_group_number(index, "memory.events", "oom ", &use->memory_refused);
    const bool has_killed = read_group_number(index, "memory.events", "oom_kill ", &use->memory_killed);
    const bool has_processes = read_group_number(index, "pids.events", "max ", &use->processes_refused);
    return has_time && has_memory && has_refused && has_killed && has_processes;
}

// the limit that the step has reached, or END_EXITED when there is none
static end_t judge_use(const sandbox_t *sandbox, const use_t *use)
{
    if (use->processes_refused > 0u) { return END_PROCESSES; }          // asked first, because a refused process takes memory in the kernel too
    if (use->memory_refused > 0u || use->memory_killed > 0u) { return END_MEMORY; }
    return use->cost.time_us > (uint64_t)sandbox->limit->seconds * SECOND_US ? END_TIME : END_EXITED;
}

// looks at a step that runs: a reason to stop it, or END_EXITED when there is none; one that waits for its place has done nothing yet
static end_t look(sandbox_t *sandbox, size_t index)
{
    use_t use;
    if (!sandbox->has_place) { return system_take_place(&sandbox->process, &sandbox->has_place) ? END_EXITED : END_UNKNOWN; }
    if (!read_use(index, &use)) { return END_UNKNOWN; }
    const end_t reached = judge_use(sandbox, &use);
    if (reached != END_EXITED) { return reached; }
    if (use.cost.time_us - sandbox->time_us_stirred >= STIR_US) {
        sandbox->time_us_stirred = use.cost.time_us;
        sandbox->looks_asleep = 0u;
        return END_EXITED;
    }
    if (system_is_asleep(index)) { ++sandbox->looks_asleep; }
    return sandbox->looks_asleep < SANDBOX_LOOKS_ASLEEP ? END_EXITED : END_ASLEEP;
}

// how a step has ended that nobody stopped; code is that of bubblewrap, and told is what bubblewrap says about the program
static end_t judge_end(const sandbox_t *sandbox, const use_t *use, const char *told, int32_t code)
{
    uint64_t told_code = 0u;
    const end_t reached = judge_use(sandbox, use);
    if (reached != END_EXITED) { return reached; }
    if (use->cost.time_us == 0u) { return END_UNKNOWN; }               // every program takes some time, so this one ran outside of its cgroup
    if (code < 0) { return END_SIGNAL; }
    if (!find_number(told, "\"exit-code\": ", &told_code)) { return END_NOT_STARTED; }
    if (told_code != (uint64_t)code) { return END_UNKNOWN; }
    return told_code > SIGNAL_BASE && told_code <= SIGNAL_BASE + SIGNAL_LAST ? END_SIGNAL : END_EXITED;
}

// ends all that is left of the step and notes how it ended: an exit only when every call has worked; false when something may still run
static bool finish(sandbox_t *sandbox, size_t index, end_t reason)
{
    char told[TEXT_ROOM];
    size_t told_count = 0u;
    int32_t code = -1;
    use_t use;
    end_t end = reason;
    const bool is_gone = system_end(index, &sandbox->process, &code);
    if (end == END_EXITED) { end = judge_words(take_all(sandbox->process.said, sandbox->said, sandbox->said_room, &sandbox->ended.said_count)); }
    const bool has_told = take_all(sandbox->process.told, told, sizeof told, &told_count) == HEARD_ALL;
    const bool has_use = read_use(index, &use);
    const bool is_closed = system_close(index, &sandbox->process);
    const bool is_known = is_gone && has_told && has_use && is_closed;
    if (end == END_EXITED) { end = is_known ? judge_end(sandbox, &use, told, code) : END_UNKNOWN; }
    sandbox->is_running = false;
    sandbox->end = end;
    sandbox->ended.has_exited = end == END_EXITED;
    sandbox->ended.code = end == END_EXITED ? code : -1;
    sandbox->cost = use.cost;
    return is_gone && is_closed;
}

bool sandbox_start(sandbox_t *sandboxes, size_t index, const step_t *step, char *said, size_t said_room)
{
    sandbox_t *sandbox = &sandboxes[index];
    const limit_t *limit = sandbox->limit;
    const char *program = words_at(&step->words, 0u);
    if (limit == NULL || sandbox->is_running || said_room == 0u || step->brought_count > BROUGHT_BYTES) { return false; }
    said[0] = '\0';
    (void)memset(sandbox, 0, sizeof *sandbox);
    sandbox->limit = limit;
    sandbox->end = END_NOT_STARTED;
    sandbox->ended = (ended_t){ .has_exited = false, .code = -1, .said = said, .said_count = 0u };
    sandbox->said = said;
    sandbox->said_room = said_room;
    if (step->words.is_full || program == NULL || program[0] != '/') { return false; }
    if (step->brought_count > 0u && !system_write_file(index, "out", "brought.c", step->brought, step->brought_count)) { return false; }
    sandbox->is_running = system_start(index, limit, BOX, &step->words, &sandbox->process);
    if (!sandbox->is_running || system_take_place(&sandbox->process, &sandbox->has_place)) { return sandbox->is_running; }
    (void)finish(sandbox, index, END_UNKNOWN);           // when something may still run, the next start here fails
    return false;
}

static size_t find_running(const sandbox_t *sandboxes, size_t count)
{
    size_t index = 0u;
    while (index < count && !sandboxes[index].is_running) { ++index; }
    return index;
}

size_t sandbox_wait(sandbox_t *sandboxes, size_t count)
{
    size_t index = find_running(sandboxes, count);
    if (index == count) { return count; }
    const event_t event = system_wait(&index);           // when it fails, index stays, so the steps that run end one after another
    sandbox_t *sandbox = &sandboxes[index];
    end_t reason = END_UNKNOWN;
    if (event == EVENT_ENDED) { reason = END_EXITED; }
    if (event == EVENT_LOOK) { reason = look(sandbox, index); }
    if (event == EVENT_SAID) { reason = judge_words(take(sandbox->process.said, sandbox->said, sandbox->said_room, &sandbox->ended.said_count)); }
    if (event != EVENT_ENDED && reason == END_EXITED) { return count; }
    (void)finish(sandbox, index, reason);                 // when something may still run, the end is no exit, and the next start here fails
    return index;
}

bool sandbox_close(sandbox_t *sandboxes, size_t index)
{
    const bool is_gone = !sandboxes[index].is_running || finish(&sandboxes[index], index, END_UNKNOWN);
    const bool is_removed = system_close_folder(index);
    sandboxes[index].limit = NULL;
    return is_gone && is_removed;
}
