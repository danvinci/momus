// system.h: what Momus asks of the operating system; system.c is the only file that calls it
// Each function makes its calls and says whether all of them have worked; what follows from that is decided in sandbox.c
// A sandbox has a number, which names its folder and the cgroup of the step that runs in it
#pragma once
#include "limits.h"
#include "words.h"
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define SYSTEM_LOOK_MS 100u

typedef struct {
    int32_t id;                     // the number of its first process, which is bubblewrap
    int watch;                      // tells when that process has ended
    int clock;                      // tells when to look at the step again
    int said;                       // brings all that the step prints
    int told;                       // brings what bubblewrap tells about the step
    int hold;                       // bubblewrap waits for a byte from here before it does anything
    int places;                     // the file with the places of all steps; closing it gives the place of this one back
} process_t;

typedef enum {
    EVENT_FAILED = 0,               // the call did not work, so nothing more will be heard of any step
    EVENT_SAID,                     // the step has printed something, or has closed its output
    EVENT_ENDED,                    // its first process has ended
    EVENT_LOOK,                     // at least one more SYSTEM_LOOK_MS has gone by
} event_t;

// how much memory and how many processors this machine has
__attribute__((warn_unused_result)) bool system_machine(uint64_t *memory_bytes, uint32_t *processors);

// reads any file whole, with a zero behind it
__attribute__((warn_unused_result)) bool system_read_file(const char *path, char *text, size_t room);

// starts Momus again in a cgroup that holds share, with folders and process numbers that end with it; true in the new process; image is a full path
__attribute__((warn_unused_result)) bool system_begin(char *const arguments[], const char *image, const share_t *share);

// reads one file of the cgroup that holds the whole run
__attribute__((warn_unused_result)) bool system_read_run(const char *name, char *text, size_t room);

// what last went wrong, in words for a person
__attribute__((warn_unused_result)) const char *system_failure(void);

// keeps these words for system_failure
void system_note(const char *words);

// makes the folder of a sandbox, in memory and empty
__attribute__((warn_unused_result)) bool system_open_folder(size_t index);

// makes one folder in the folder of a sandbox
__attribute__((warn_unused_result)) bool system_make_folder(size_t index, const char *name);

// writes a new file into that folder, and the folders on its way, in place of a file or link that stands there; the path may not lead upwards
__attribute__((warn_unused_result)) bool system_write_file(size_t index, const char *folder, const char *path, const void *content, size_t size);

// shows the folder out of the sandbox before in the folder before of this one, where it stays also when its own sandbox closes
__attribute__((warn_unused_result)) bool system_show_before(size_t index, size_t before);

// removes the folder of a sandbox with all that it holds
__attribute__((warn_unused_result)) bool system_close_folder(size_t index);

// starts the words of box and then those of step in a new cgroup with that limit, where box waits for a byte from 4; after a failure, nothing runs
__attribute__((warn_unused_result)) bool system_start(size_t index, const limit_t *limit, const char *const *box, const words_t *step, process_t *process);

// lets the step go when one of the places is free, of which all runs of this user share as many as a share has steps; has_place says whether it was
__attribute__((warn_unused_result)) bool system_take_place(const process_t *process, bool *has_place);

// waits until there is something to hear of a step, and sets index to its sandbox
__attribute__((warn_unused_result)) event_t system_wait(size_t *index);

// takes what stands in said or told, at most room bytes; count becomes 0 when no more can come
__attribute__((warn_unused_result)) bool system_read(int from, char *text, size_t room, size_t *count);

// reads one file of the step's cgroup whole, with a zero behind it
__attribute__((warn_unused_result)) bool system_read_group(size_t index, const char *name, char *text, size_t room);

// true when every thread of the step sleeps; one that waits for a processor or for a disk does not
__attribute__((warn_unused_result)) bool system_is_asleep(size_t index);

// kills what is left of the step and waits until it is gone; code becomes the return code of its first process, or -1 after a signal
__attribute__((warn_unused_result)) bool system_end(size_t index, const process_t *process, int32_t *code);

// removes the cgroup of a step and closes its pipes; false also when something of the step still runs
__attribute__((warn_unused_result)) bool system_close(size_t index, const process_t *process);
