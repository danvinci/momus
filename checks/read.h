// read.h: reading what the tools say, for more than one check
#pragma once
#include "src/recipe.h"

// notes one finding, or counts it as left out when there is no more room; a text that is too long is cut
void read_note(findings_t *findings, const char *path, size_t path_count, uint32_t line, const char *words, size_t word_count);

// a pass is return code 0 without a word; a finding is code 1 with a line such as src/run.c:12:5: error: words
__attribute__((warn_unused_result)) check_state_t read_compiler(const ended_t *ended, findings_t *findings);
