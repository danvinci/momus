// read.h: reading what the tools say, for every check
// A text is read from its front: a function that takes something off changes the rest only when it returns true
// A finding counts only when the tool itself has not failed; otherwise there is no answer, and the findings stay as they were
#pragma once
#include "src/recipe.h"

typedef struct {
    const char *text;                   // where it begins; no zero ends it
    size_t count;                       // how many bytes
} piece_t;

__attribute__((warn_unused_result)) bool read_begins(const piece_t *piece, const char *text);

// takes that text off the front
__attribute__((warn_unused_result)) bool read_skip(piece_t *rest, const char *text);

// takes a number of at most 18 digits off the front
__attribute__((warn_unused_result)) bool read_number(piece_t *rest, uint64_t *number);

// takes what stands in front of the first mark, and the mark too; false when there is no mark
__attribute__((warn_unused_result)) bool read_until(piece_t *rest, const char *mark, piece_t *taken);

// takes one line without its end; the last line may lack that end
__attribute__((warn_unused_result)) bool read_line(piece_t *rest, piece_t *line);

// takes a place in a file of the project, such as src/run.c:12:5 or /project/src/run.c:12
__attribute__((warn_unused_result)) bool read_place(piece_t *rest, piece_t *path, uint32_t *line);

// notes one finding, or counts it as left out when there is no more room; a text that is too long is cut
void read_note(findings_t *findings, const char *path, size_t path_count, uint32_t line, const char *words, size_t word_count);

// for a compiler whose product the next step uses: a pass is code 0 without a word, and a finding is code 1 with an error at a place
__attribute__((warn_unused_result)) check_state_t read_compiler(const ended_t *ended, findings_t *findings);

// whether all that was said is one rule for make, such as "/out/0.o: src/run.c src/run.h", and that file stands in it
__attribute__((warn_unused_result)) bool read_rule(const ended_t *ended, const char *object, const char *path);

// for C that clang has read as C++, where only a field that was left out counts, and no other error of C++ in the module's files
__attribute__((warn_unused_result)) check_state_t read_fields(const ended_t *ended, const char *object, findings_t *findings);

// a pass names both files, which clang-tidy does only when it is given two
__attribute__((warn_unused_result)) check_state_t read_tidy(const ended_t *ended, const char *const paths[2], findings_t *findings);

// a pass and a finding both need the count of checkers at the end, which Cppcheck leaves out after an error of its own
__attribute__((warn_unused_result)) check_state_t read_cppcheck(const ended_t *ended, const char *path, findings_t *findings);
