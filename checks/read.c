#include "read.h"
#include <string.h>

static void copy_cut(char *place, size_t room, const char *text, size_t count)
{
    const size_t kept = count < room - 1u ? count : room - 1u;
    (void)memcpy(place, text, kept);
    place[kept] = '\0';
}

void read_note(findings_t *findings, const char *path, size_t path_count, uint32_t line, const char *words, size_t word_count)
{
    if (findings->count == FINDINGS_MAX) {
        ++findings->left_out;
        return;
    }
    finding_t *finding = &findings->list[findings->count];
    ++findings->count;
    finding->line = line;
    copy_cut(finding->path, FINDING_PATH, path, path_count);
    copy_cut(finding->words, FINDING_WORDS, words, word_count);
}

static size_t skip_number(const char *line, size_t count, size_t from, uint32_t *number)
{
    size_t next = from;
    *number = 0u;
    while (next < count && line[next] >= '0' && line[next] <= '9' && *number < 100000000u) {
        *number = *number * 10u + (uint32_t)(line[next] - '0');
        ++next;
    }
    return next;
}

// path:line:column: error: words, or path:line: error: words
static bool read_compiler_line(const char *line, size_t count, findings_t *findings)
{
    static const char MARK[] = ": error: ";
    const char *path_end = memchr(line, ':', count);
    if (path_end == NULL || path_end == line) { return false; }
    const size_t path_count = (size_t)(path_end - line);
    uint32_t number = 0u;
    uint32_t column = 0u;
    size_t next = skip_number(line, count, path_count + 1u, &number);
    if (next < count && line[next] == ':') {
        const size_t behind = skip_number(line, count, next + 1u, &column);
        if (behind > next + 1u) { next = behind; }
    }
    const size_t mark_count = sizeof MARK - 1u;
    if (number == 0u || count - next < mark_count || memcmp(line + next, MARK, mark_count) != 0) { return false; }
    next += mark_count;
    read_note(findings, line, path_count, number, line + next, count - next);
    return true;
}

check_state_t read_compiler(const ended_t *ended, findings_t *findings)
{
    if (ended->code == 0) { return ended->said_count == 0u ? CHECK_PASSED : CHECK_NO_ANSWER; }
    bool has_found = false;
    size_t from = 0u;
    while (from < ended->said_count) {
        const char *line = ended->said + from;
        const char *line_end = memchr(line, '\n', ended->said_count - from);
        const size_t count = line_end == NULL ? ended->said_count - from : (size_t)(line_end - line);
        if (read_compiler_line(line, count, findings)) { has_found = true; }
        from += count + 1u;
    }
    return ended->code == 1 && has_found ? CHECK_FOUND : CHECK_NO_ANSWER;
}
