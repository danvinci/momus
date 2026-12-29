// system.c: the calls of the Linux kernel and of systemd-run
//
// Momus is the first process of a namespace of its own: when it ends, the kernel kills every other process in there
// Its folders lie in memory that only those processes see, so they go with them, and systemd removes a cgroup that has become empty
#ifdef __clang__
#pragma clang diagnostic ignored "-Wreserved-macro-identifier"       // the C library asks for the next name
#endif
#define _GNU_SOURCE                                                  // NOLINT(bugprone-reserved-identifier): the C library asks for this name
#include "system.h"
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <sched.h>
#include <signal.h>
#include <spawn.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <sys/epoll.h>
#include <sys/mount.h>
#include <sys/pidfd.h>
#include <sys/prctl.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <sys/timerfd.h>
#include <sys/wait.h>
#include <unistd.h>

#define PATH_ROOM 512u
#define TEXT_ROOM 1024u
#define ARGUMENTS_MAX 32u
#define STACK_BYTES (8u << 20)
#define BASE "/dev/shm"                                              // Momus shares no memory by name, so its folders may cover this one
#define GROUPS BASE "/group"
#define KINDS 4u                                                     // more than the largest event_t
#define FILES (1u << 30)                                             // more than the largest number of an open file

static int ears = -1;                                                // the epoll that hears of every step
static uint32_t place_count;                                         // how many steps of all runs may run at once
static uint32_t step_count;                                          // how many this run has started that are not closed
static char failure[TEXT_ROOM] = "nothing";                          // what last went wrong

const char *system_failure(void) { return failure; }

void system_note(const char *words) { (void)snprintf(failure, sizeof failure, "%s", words); }

// notes a call that has not worked
static bool has_worked(bool is_good, const char *call, const char *about)
{
    if (!is_good) { (void)snprintf(failure, sizeof failure, "%s %s: %s", call, about, strerror(errno)); }
    return is_good;
}

__attribute__((format(printf, 2, 3)))
static bool write_path(char path[PATH_ROOM], const char *format, ...)
{
    va_list arguments;
    va_start(arguments, format);
    const int count = vsnprintf(path, PATH_ROOM, format, arguments);
    va_end(arguments);
    errno = ENAMETOOLONG;
    return has_worked(count >= 0 && (size_t)count < PATH_ROOM, "path", path);
}

static bool write_all(int file, const void *content, size_t size)
{
    const char *bytes = (const char *)content;
    size_t written = 0u;
    while (written < size) {
        const ssize_t count = write(file, bytes + written, size - written);
        if (count <= 0) { return false; }
        written += (size_t)count;
    }
    return true;
}

// writes one line into a file of the kernel
static bool write_setting(const char *path, const char *line)
{
    const int file = open(path, O_WRONLY | O_CLOEXEC);
    if (!has_worked(file >= 0, "open", path)) { return false; }
    const size_t length = strlen(line);
    const bool is_written = write_all(file, line, length);
    const bool is_good = has_worked(is_written, "write", path);
    (void)close(file);
    return is_good;
}

static bool write_group(size_t index, const char *name, const char *line)
{
    char path[PATH_ROOM];
    return write_path(path, GROUPS "/%zu/%s", index, name) && write_setting(path, line);
}

bool system_read_file(const char *path, char *text, size_t room)
{
    text[0] = '\0';
    const int file = open(path, O_RDONLY | O_CLOEXEC);
    if (!has_worked(file >= 0, "open", path)) { return false; }
    size_t used = 0u;
    ssize_t count = 1;
    while (count > 0 && used < room) {
        count = read(file, text + used, room - used);
        used += count > 0 ? (size_t)count : 0u;
    }
    const bool is_whole = has_worked(count == 0 && used < room, "read", path);
    (void)close(file);
    text[is_whole ? used : 0u] = '\0';
    return is_whole;
}

static bool make_folder(const char *path) { return has_worked(mkdir(path, 0755) == 0, "mkdir", path); }

static bool remove_folder(const char *path) { return has_worked(rmdir(path) == 0, "rmdir", path); }

static bool mount_new(const char *kind, const char *path, unsigned long flags, const char *options)
{
    return has_worked(mount(kind, path, kind, flags | MS_NOSUID | MS_NODEV, options) == 0, "mount", path);
}

// whether this process already has the scope that systemd-run makes for it
static bool find_scope(const char *scope, bool *is_there)
{
    char text[TEXT_ROOM];
    if (!system_read_file("/proc/self/cgroup", text, sizeof text)) { return false; }
    errno = ENOTSUP;
    if (!has_worked(strncmp(text, "0::/", 4u) == 0, "cgroups of", "version 2 alone")) { return false; }
    const char *last = strrchr(text, '/') + 1;
    const size_t length = strlen(scope);
    *is_there = strncmp(last, scope, length) == 0 && strcmp(last + length, "\n") == 0;
    return true;
}

// systemd-run becomes the program that it starts, so the process keeps its number; this returns only when that has not worked
static void start_in_scope(const char *scope, char *const arguments[], const share_t *share)
{
    char unit[PATH_ROOM];
    char memory[PATH_ROOM];
    char processes[PATH_ROOM];
    char processors[PATH_ROOM];
    char self[PATH_ROOM];
    const ssize_t length = readlink("/proc/self/exe", self, sizeof self - 1u);
    if (!has_worked(length > 0, "readlink", "/proc/self/exe")) { return; }
    if (!write_path(unit, "--unit=%s", scope)) { return; }
    if (!write_path(memory, "--property=MemoryMax=%llu", (unsigned long long)share->memory_bytes)) { return; }
    if (!write_path(processes, "--property=TasksMax=%llu", (unsigned long long)share->processes)) { return; }
    if (!write_path(processors, "--property=CPUQuota=%llu%%", (unsigned long long)share->processor_percent)) { return; }
    self[length] = '\0';
    const char *words[ARGUMENTS_MAX + 1u] = {
        "/usr/bin/systemd-run", "--user", "--scope", "--quiet", "--collect", unit, "--property=Delegate=yes",
        memory, "--property=MemorySwapMax=0", processes, processors, "--", self,
    };
    size_t count = 13u;                                              // the words that stand there already
    for (size_t i = 1u; arguments[0] != NULL && arguments[i] != NULL; ++i) {
        errno = E2BIG;
        if (!has_worked(count < ARGUMENTS_MAX, "start with", arguments[i])) { return; }
        words[count] = arguments[i];
        ++count;
    }
    (void)execv(words[0], (char *const *)(uintptr_t)words);          // POSIX promises that exec changes none of the words
    (void)has_worked(false, "start", words[0]);
}

static bool set_limit(__rlimit_resource_t resource, const char *name, const struct rlimit *limit)
{
    return has_worked(setrlimit(resource, limit) == 0, "setrlimit", name);
}

// drops what a step could inherit from the shell that called Momus: open files, the mask of new files, and the size of the stack
static bool forget_caller(void)
{
    const struct rlimit no_core = { .rlim_cur = 1u, .rlim_max = 1u };        // with 1 and not with 0, the kernel leaves out the crash handler
    struct rlimit stack;
    (void)umask(022);
    if (!has_worked(close_range(3u, ~0u, CLOSE_RANGE_CLOEXEC) == 0, "close_range", "")) { return false; }
    if (!has_worked(getrlimit(RLIMIT_STACK, &stack) == 0, "getrlimit", "stack")) { return false; }
    stack.rlim_cur = STACK_BYTES;
    return set_limit(RLIMIT_CORE, "core", &no_core) && set_limit(RLIMIT_STACK, "stack", &stack);
}

static bool map_number(const char *path, unsigned int number)
{
    char line[PATH_ROOM];
    return write_path(line, "%u %u 1", number, number) && write_setting(path, line);
}

// moves into new namespaces and keeps the user's own numbers in them
static bool leave_shared_world(void)
{
    const unsigned int user = getuid();
    const unsigned int group = getgid();
    const int spaces = CLONE_NEWUSER | CLONE_NEWNS | CLONE_NEWPID | CLONE_NEWCGROUP;
    if (!has_worked(unshare(spaces) == 0, "unshare", "")) { return false; }
    if (!map_number("/proc/self/uid_map", user)) { return false; }
    if (!write_setting("/proc/self/setgroups", "deny")) { return false; }
    return map_number("/proc/self/gid_map", group);
}

// lays out the folder of Momus, and leaves the topmost cgroup, which can limit the ones below it only while it holds no process
static bool settle(const char *image)
{
    if (!mount_new("tmpfs", BASE, 0u, "mode=0700,size=0,nr_inodes=0")) { return false; }
    if (!has_worked(symlink(image, BASE "/image") == 0, "symlink", image)) { return false; }
    if (!make_folder(GROUPS) || !mount_new("cgroup2", GROUPS, MS_NOEXEC, NULL)) { return false; }
    if (!make_folder(GROUPS "/momus") || !write_setting(GROUPS "/momus/cgroup.procs", "0")) { return false; }
    if (!write_setting(GROUPS "/memory.oom.group", "1")) { return false; }        // a run that uses up its whole share ends whole
    return write_setting(GROUPS "/cgroup.subtree_control", "+memory +pids");
}

// ends as Momus ends; a signal that ends this process ends Momus too
__attribute__((noreturn)) static void wait_for_momus(pid_t momus)
{
    int status = 0;
    if (waitpid(momus, &status, 0) != momus) { _exit(2); }
    _exit(WIFEXITED(status) ? WEXITSTATUS(status) : 128 + WTERMSIG(status));
}

// asks the kernel to kill Momus when the process that waits for it ends; alive closes with that process, so it shows whether that came first
static bool end_with(int alive)
{
    struct pollfd other = { .fd = alive, .events = 0, .revents = 0 };
    if (!has_worked(prctl(PR_SET_PDEATHSIG, SIGKILL) == 0, "prctl", "")) { return false; }
    return has_worked(poll(&other, 1u, 0) == 0, "poll", "");
}

bool system_machine(uint64_t *memory_bytes, uint32_t *processors)
{
    const long pages = sysconf(_SC_PHYS_PAGES);
    const long page_bytes = sysconf(_SC_PAGESIZE);
    const long count = sysconf(_SC_NPROCESSORS_ONLN);
    if (!has_worked(pages > 0 && page_bytes > 0 && count > 0, "sysconf", "")) { return false; }
    *memory_bytes = (uint64_t)pages * (uint64_t)page_bytes;
    *processors = (uint32_t)count;
    return true;
}

bool system_begin(char *const arguments[], const char *image, const share_t *share)
{
    char scope[PATH_ROOM];
    bool is_there = false;
    int alive[2];
    if (!write_path(scope, "momus-%ld.scope", (long)getpid())) { return false; }
    if (!find_scope(scope, &is_there)) { return false; }
    if (!is_there) {
        start_in_scope(scope, arguments, share);
        return false;
    }
    if (!forget_caller() || !leave_shared_world() || !settle(image)) { return false; }
    if (!has_worked(pipe2(alive, O_CLOEXEC) == 0, "pipe", "")) { return false; }
    const pid_t momus = fork();
    if (!has_worked(momus >= 0, "fork", "")) { return false; }
    if (momus > 0) { wait_for_momus(momus); }
    (void)close(alive[1]);
    if (!end_with(alive[0])) { return false; }
    (void)close(alive[0]);
    place_count = share->steps;
    ears = epoll_create1(EPOLL_CLOEXEC);
    if (!has_worked(ears >= 0, "epoll_create", "")) { return false; }
    return mount_new("proc", "/proc", MS_NOEXEC, NULL);
}

bool system_open_folder(size_t index)
{
    char path[PATH_ROOM];
    if (!write_path(path, BASE "/%zu", index) || !make_folder(path)) { return false; }
    return mount_new("tmpfs", path, 0u, "mode=0755,size=0,nr_inodes=0");
}

bool system_make_folder(size_t index, const char *name)
{
    char path[PATH_ROOM];
    return write_path(path, BASE "/%zu/%s", index, name) && make_folder(path);
}

bool system_write_file(size_t index, const char *folder, const char *path, const void *content, size_t size)
{
    char full[PATH_ROOM];
    if (!write_path(full, BASE "/%zu/%s/%s", index, folder, path)) { return false; }
    for (char *slash = strchr(full + sizeof BASE, '/'); slash != NULL; slash = strchr(slash + 1, '/')) {
        *slash = '\0';
        if (!has_worked(mkdir(full, 0755) == 0 || errno == EEXIST, "mkdir", full)) { return false; }
        *slash = '/';
    }
    if (!has_worked(unlink(full) == 0 || errno == ENOENT, "unlink", full)) { return false; }
    const int file = open(full, O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0644);
    if (!has_worked(file >= 0, "open", full)) { return false; }
    const bool is_written = has_worked(write_all(file, content, size), "write", full);
    const bool is_closed = has_worked(close(file) == 0, "close", full);
    return is_written && is_closed;
}

bool system_show_before(size_t index, size_t before)
{
    char from[PATH_ROOM];
    char path[PATH_ROOM];
    if (!write_path(from, BASE "/%zu/out", before) || !write_path(path, BASE "/%zu/before", index)) { return false; }
    return has_worked(mount(from, path, NULL, MS_BIND, NULL) == 0, "mount", path);
}

bool system_close_folder(size_t index)
{
    char path[PATH_ROOM];
    if (!write_path(path, BASE "/%zu", index)) { return false; }
    return has_worked(umount2(path, UMOUNT_NOFOLLOW | MNT_DETACH) == 0, "umount", path) && remove_folder(path);      // with what stands in before
}

static bool open_group(size_t index, const limit_t *limit)
{
    char path[PATH_ROOM];
    char bytes[PATH_ROOM];
    char processes[PATH_ROOM];
    if (!write_path(path, GROUPS "/%zu", index) || !make_folder(path)) { return false; }
    if (!write_path(bytes, "%llu", (unsigned long long)limit->memory_bytes)) { return false; }
    if (!write_path(processes, "%lu", (unsigned long)limit->processes)) { return false; }
    if (!write_group(index, "memory.max", bytes) || !write_group(index, "memory.swap.max", "0")) { return false; }
    return write_group(index, "memory.oom.group", "1") && write_group(index, "pids.max", processes);
}

// whether the kernel counts this process to the cgroup of the step
static bool is_in_group(size_t index, pid_t id)
{
    char path[PATH_ROOM];
    char wanted[PATH_ROOM];
    char text[TEXT_ROOM];
    if (!write_path(path, "/proc/%ld/cgroup", (long)id) || !write_path(wanted, "0::/%zu\n", index)) { return false; }
    if (!system_read_file(path, text, sizeof text)) { return false; }
    const bool is_there = strcmp(text, wanted) == 0;
    if (!is_there) { system_note("the step was not in its cgroup, so it was stopped before its program began"); }
    return is_there;
}

// starts a process that has nothing of Momus but three pipes, in a session of its own, where no key of the terminal reaches it
static bool spawn(size_t index, const char *const words[], int said, int told, int hold, pid_t *id)
{
    char folder[PATH_ROOM];
    char path[PATH_ROOM];
    char *const nothing[] = { NULL };
    sigset_t every;
    sigset_t none;
    posix_spawnattr_t how;
    posix_spawn_file_actions_t files;
    if (!write_path(folder, BASE "/%zu", index) || !write_path(path, GROUPS "/%zu", index)) { return false; }
    const int group = open(path, O_RDONLY | O_DIRECTORY | O_CLOEXEC);
    if (!has_worked(group >= 0, "open", path)) { return false; }
    (void)sigfillset(&every);
    (void)sigemptyset(&none);
    (void)posix_spawnattr_init(&how);                                // these two only clear the memory that they are given
    (void)posix_spawn_file_actions_init(&files);
    int error = posix_spawnattr_setflags(&how, POSIX_SPAWN_SETSID | POSIX_SPAWN_SETCGROUP | POSIX_SPAWN_SETSIGDEF | POSIX_SPAWN_SETSIGMASK);
    if (error == 0) { error = posix_spawnattr_setcgroup_np(&how, group); }
    if (error == 0) { error = posix_spawnattr_setsigdefault(&how, &every); }
    if (error == 0) { error = posix_spawnattr_setsigmask(&how, &none); }
    if (error == 0) { error = posix_spawn_file_actions_addopen(&files, 0, "/dev/null", O_RDONLY, 0u); }
    if (error == 0) { error = posix_spawn_file_actions_adddup2(&files, said, 1); }
    if (error == 0) { error = posix_spawn_file_actions_adddup2(&files, said, 2); }
    if (error == 0) { error = posix_spawn_file_actions_adddup2(&files, told, 3); }
    if (error == 0) { error = posix_spawn_file_actions_adddup2(&files, hold, 4); }
    if (error == 0) { error = posix_spawn_file_actions_addchdir_np(&files, folder); }
    if (error == 0) { error = posix_spawn(id, words[0], &files, &how, (char *const *)(uintptr_t)words, nothing); }
    (void)posix_spawn_file_actions_destroy(&files);
    (void)posix_spawnattr_destroy(&how);
    (void)close(group);
    errno = error;
    return has_worked(error == 0, "start", words[0]);
}

// from now on, system_wait tells of this file; the three numbers stand in one, because an event carries no more
static bool hear(size_t index, int file, event_t kind)
{
    const uint64_t place = (uint64_t)index * FILES + (uint64_t)file;
    struct epoll_event event = { .events = EPOLLIN, .data.u64 = place * KINDS + (uint64_t)kind };
    return has_worked(epoll_ctl(ears, EPOLL_CTL_ADD, file, &event) == 0, "epoll_ctl", "");
}

// opens the files that tell of a running step, and listens to them
static bool listen_to(size_t index, process_t *process)
{
    const struct timespec period = { .tv_sec = 0, .tv_nsec = SYSTEM_LOOK_MS * 1000000L };
    const struct itimerspec clock = { .it_interval = period, .it_value = period };
    process->watch = pidfd_open(process->id, 0u);
    process->clock = timerfd_create(CLOCK_MONOTONIC, TFD_CLOEXEC);
    if (!has_worked(process->watch >= 0, "pidfd_open", "")) { return false; }
    if (!has_worked(timerfd_settime(process->clock, 0, &clock, NULL) == 0, "timerfd", "")) { return false; }
    if (!hear(index, process->said, EVENT_SAID)) { return false; }
    if (!hear(index, process->watch, EVENT_ENDED)) { return false; }
    return hear(index, process->clock, EVENT_LOOK);
}

static void close_file(int file)
{
    if (file >= 0) { (void)close(file); }
}

static bool open_places(process_t *process)
{
    char path[PATH_ROOM];
    if (!write_path(path, "/run/user/%u/momus-places", getuid())) { return false; }        // systemd makes this folder for the user alone
    process->places = open(path, O_RDWR | O_CREAT | O_NOFOLLOW | O_CLOEXEC, 0600);
    return has_worked(process->places >= 0, "open", path);
}

// starts bubblewrap, which waits, and sees whether it is where it belongs
static bool start_and_listen(size_t index, const char *const words[], process_t *process)
{
    int said[2] = { -1, -1 };
    int told[2] = { -1, -1 };
    int hold[2] = { -1, -1 };
    pid_t id = 0;
    const bool has_pipes = pipe2(said, O_CLOEXEC) == 0 && pipe2(told, O_CLOEXEC) == 0 && pipe2(hold, O_CLOEXEC) == 0;
    const bool is_started = has_worked(has_pipes, "pipe", "") && spawn(index, words, said[1], told[1], hold[0], &id);
    *process = (process_t){ .id = id, .watch = -1, .clock = -1, .said = said[0], .told = told[0], .hold = hold[1], .places = -1 };
    close_file(said[1]);
    close_file(told[1]);
    close_file(hold[0]);
    if (is_started && is_in_group(index, id) && open_places(process) && listen_to(index, process)) { return true; }
    int32_t code = 0;
    const bool is_gone = !is_started || system_end(index, process, &code);       // before hold closes, which would let bubblewrap go too
    (void)is_gone;                                                   // if not, the cgroup stays, and the next start in this sandbox fails too
    return false;
}

bool system_start(size_t index, const limit_t *limit, const char *const *box, const words_t *step, process_t *process)
{
    static const char *words[2u * WORDS_MAX + 1u];
    size_t count = 0u;
    if (step_count == place_count) {                                 // the processes of one more, even waiting, are not in the share
        system_note("one step more than the share holds");
        return false;
    }
    ++step_count;
    *process = (process_t){ .id = 0, .watch = -1, .clock = -1, .said = -1, .told = -1, .hold = -1, .places = -1 };
    while (box[count] != NULL && count < WORDS_MAX) {
        words[count] = box[count];
        ++count;
    }
    for (size_t i = 0u; i < step->count; ++i) { words[count + i] = words_at(step, i); }
    words[count + step->count] = NULL;
    if (open_group(index, limit) && start_and_listen(index, words, process)) { return true; }
    const bool is_closed = system_close(index, process);
    (void)is_closed;                                                 // the same
    return false;
}

// a place is one byte of the file, locked by the open file and not by Momus, so that two steps of one run cannot share it
bool system_take_place(const process_t *process, bool *has_place)
{
    *has_place = false;
    for (uint32_t i = 0u; i < place_count && !*has_place; ++i) {
        struct flock place = { .l_type = F_WRLCK, .l_whence = SEEK_SET, .l_start = i, .l_len = 1 };
        *has_place = fcntl(process->places, F_OFD_SETLK, &place) == 0;
        if (!*has_place && errno != EAGAIN) { return has_worked(false, "lock", "a place"); }
    }
    return !*has_place || has_worked(write_all(process->hold, "", 1u), "write", "a pipe");
}

event_t system_wait(size_t *index)
{
    struct epoll_event event;
    int count = -1;
    do { count = epoll_wait(ears, &event, 1, -1); } while (count < 0 && errno == EINTR);      // a Momus that was paused gets this error
    if (!has_worked(count == 1, "epoll_wait", "")) { return EVENT_FAILED; }
    const event_t kind = (event_t)(event.data.u64 % KINDS);
    const uint64_t place = event.data.u64 / KINDS;
    *index = (size_t)(place / FILES);
    if (kind != EVENT_LOOK) { return kind; }
    const int clock = (int)(place % FILES);
    uint64_t rung = 0u;                                              // a clock that has rung several times makes one event, and it rings again only once it is read
    const bool is_read = has_worked(read(clock, &rung, sizeof rung) == (ssize_t)sizeof rung, "read", "a clock");
    return is_read ? kind : EVENT_FAILED;
}

bool system_read(int from, char *text, size_t room, size_t *count)
{
    const ssize_t got = read(from, text, room);
    if (!has_worked(got >= 0, "read", "a pipe")) { return false; }
    if (got == 0) { (void)epoll_ctl(ears, EPOLL_CTL_DEL, from, NULL); }      // a closed pipe would be heard of without end
    *count = (size_t)got;
    return true;
}

bool system_read_group(size_t index, const char *name, char *text, size_t room)
{
    char path[PATH_ROOM];
    return write_path(path, GROUPS "/%zu/%s", index, name) && system_read_file(path, text, room);
}

bool system_read_run(const char *name, char *text, size_t room)
{
    char path[PATH_ROOM];
    return write_path(path, GROUPS "/%s", name) && system_read_file(path, text, room);
}

static bool is_thread_asleep(const char *number)
{
    char path[PATH_ROOM];
    char text[TEXT_ROOM];
    if (!write_path(path, "/proc/%s/stat", number) || !system_read_file(path, text, sizeof text)) { return false; }
    const char *name_end = strrchr(text, ')');                       // a program's name may hold anything, and its state stands behind it
    return name_end != NULL && name_end[1] == ' ' && strchr("RD", name_end[2]) == NULL;
}

bool system_is_asleep(size_t index)
{
    char path[PATH_ROOM];
    char line[32];                                                   // one number of a thread
    if (!write_path(path, GROUPS "/%zu/cgroup.threads", index)) { return false; }
    FILE *threads = fopen(path, "re");
    if (threads == NULL) { return has_worked(false, "open", path); }
    bool is_asleep = true;
    while (is_asleep && fgets(line, sizeof line, threads) != NULL) {
        line[strcspn(line, "\n")] = '\0';
        is_asleep = is_thread_asleep(line);
    }
    (void)fclose(threads);
    return is_asleep;
}

bool system_end(size_t index, const process_t *process, int32_t *code)
{
    int status = 0;
    const bool is_killed = write_group(index, "cgroup.kill", "1");
    (void)kill(process->id, SIGKILL);                                // enough on its own too, because all else in the sandbox ends with bubblewrap
    const bool is_known = has_worked(waitpid(process->id, &status, 0) == process->id, "waitpid", "");
    while (waitpid(-process->id, NULL, 0) > 0) { }                   // Momus inherits the first process inside, which ends after all others in there
    *code = is_known && WIFEXITED(status) ? WEXITSTATUS(status) : -1;
    return is_killed && is_known;
}

bool system_close(size_t index, const process_t *process)
{
    char path[PATH_ROOM];
    --step_count;
    close_file(process->watch);
    close_file(process->clock);
    close_file(process->said);
    close_file(process->told);
    close_file(process->hold);
    close_file(process->places);
    return write_path(path, GROUPS "/%zu", index) && remove_folder(path);
}
