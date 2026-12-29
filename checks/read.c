#include "read.h"
#include <string.h>

#define DIGITS_MAX 18u                  // so many always fit into 64 bits

static void drop(piece_t *rest, size_t count)
{
    rest->text += count;
    rest->count -= count;
}

bool read_begins(const piece_t *piece, const char *text)
{
    const size_t count = strlen(text);
    return piece->count >= count && memcmp(piece->text, text, count) == 0;
}

bool read_skip(piece_t *rest, const char *text)
{
    if (!read_begins(rest, text)) { return false; }
    drop(rest, strlen(text));
    return true;
}

bool read_number(piece_t *rest, uint64_t *number)
{
    uint64_t value = 0u;
    size_t digits = 0u;
    while (digits < rest->count && rest->text[digits] >= '0' && rest->text[digits] <= '9') {
        if (digits == DIGITS_MAX) { return false; }
        value = value * 10u + (uint64_t)(rest->text[digits] - '0');
        ++digits;
    }
    if (digits == 0u) { return false; }
    *number = value;
    drop(rest, digits);
    return true;
}

bool read_until(piece_t *rest, const char *mark, piece_t *taken)
{
    piece_t behind = *rest;
    while (behind.count > 0u && !read_begins(&behind, mark)) { drop(&behind, 1u); }
    if (behind.count == 0u) { return false; }
    *taken = (piece_t){ .text = rest->text, .count = rest->count - behind.count };
    drop(&behind, strlen(mark));
    *rest = behind;
    return true;
}

bool read_line(piece_t *rest, piece_t *line)
{
    if (rest->count == 0u) { return false; }
    if (read_until(rest, "\n", line)) { return true; }
    *line = *rest;
    drop(rest, rest->count);
    return true;
}

bool read_place(piece_t *rest, piece_t *path, uint32_t *line)
{
    piece_t behind = *rest;
    piece_t name;
    uint64_t number = 0u;
    uint64_t column = 0u;
    if (!read_skip(&behind, "/project/") && read_begins(&behind, "/")) { return false; }             // a file of the image
    if (!read_until(&behind, ":", &name) || name.count == 0u) { return false; }
    if (name.text[0] == '<' || name.text[0] == ' ') { return false; }                                // <built-in>, or a quoted line
    if (!read_number(&behind, &number) || number == 0u || number > UINT32_MAX) { return false; }
    piece_t behind_column = behind;
    if (read_skip(&behind_column, ":") && read_number(&behind_column, &column)) { behind = behind_column; }
    *path = name;
    *line = (uint32_t)number;
    *rest = behind;
    return true;
}

static void copy_cut(char *place, size_t room, const char *text, size_t count)
{
    const size_t kept = count < room - 1u ? count : room - 1u;
    if (kept > 0u) { (void)memcpy(place, text, kept); }
    place[kept] = '\0';
}

void read_note(findings_t *findings, const char *path, size_t path_count, uint32_t line, const char *words, size_t word_count)
{
    if (findings->count >= FINDINGS_MAX) {
        ++findings->left_out;
        return;
    }
    finding_t *finding = &findings->list[findings->count];
    ++findings->count;
    finding->line = line;
    copy_cut(finding->path, FINDING_PATH, path, path_count);
    copy_cut(finding->words, FINDING_WORDS, words, word_count);
}

static bool has_text(const piece_t *piece, const char *text)
{
    piece_t rest = *piece;
    piece_t before;
    return read_until(&rest, text, &before);
}

// notes a line such as src/run.c:12:5: error: words, with one of the marks between place and words
static bool note_line(const piece_t *line, const char *const *marks, findings_t *findings)
{
    piece_t rest = *line;
    piece_t path;
    uint32_t number = 0u;
    if (!read_place(&rest, &path, &number)) { return false; }
    for (size_t i = 0u; marks[i] != NULL; ++i) {
        if (!read_skip(&rest, marks[i])) { continue; }
        if (rest.count == 0u) { return false; }
        read_note(findings, path.text, path.count, number, rest.text, rest.count);
        return true;
    }
    return false;
}

// notes every error at a place in the project; false after any other error, such as a crash, a missing file or a full folder
static bool note_errors(const ended_t *ended, findings_t *findings)
{
    static const char *const MARKS[] = { ": error: ", NULL };
    piece_t rest = { .text = ended->said, .count = ended->said_count };
    piece_t line;
    while (read_line(&rest, &line)) {
        if (note_line(&line, MARKS, findings) || read_begins(&line, " ")) { continue; }              // a blank begins a quoted line
        if (has_text(&line, "error: ")) { return false; }
    }
    return true;
}

// notes what Cppcheck found; false unless every line is one that this reader knows, because Cppcheck says in lines what it leaves out
static bool note_cppcheck(piece_t *rest, findings_t *findings)
{
    static const char *const MARKS[] = { ": error: ", ": warning: ", ": portability: ", NULL };
    piece_t line;
    uint64_t active = 0u;
    while (read_line(rest, &line)) {
        if (note_line(&line, MARKS, findings) || read_begins(&line, "Checking ")) { continue; }
        if (!read_skip(&line, "nofile:0:0: information: Active checkers: ")) { return false; }
        return read_number(&line, &active) && active > 0u && read_begins(&line, "/") && rest->count == 0u;
    }
    return false;
}

static size_t count_noted(const findings_t *findings) { return findings->count + findings->left_out; }

// a finding needs code 1, a pass code 0, and both a tool that came to its end; otherwise all that was noted since before goes again
static check_state_t judge(const ended_t *ended, bool is_whole, size_t before, findings_t *findings)
{
    const bool has_found = count_noted(findings) > before;
    if (is_whole && has_found && ended->code == 1) { return CHECK_FOUND; }
    findings->count = before < FINDINGS_MAX ? before : FINDINGS_MAX;
    findings->left_out = before - findings->count;
    return is_whole && !has_found && ended->code == 0 ? CHECK_PASSED : CHECK_NO_ANSWER;
}

check_state_t read_compiler(const ended_t *ended, findings_t *findings)
{
    const size_t before = count_noted(findings);
    const bool is_whole = ended->code == 0 ? ended->said_count == 0u : note_errors(ended, findings);
    return judge(ended, is_whole, before, findings);
}

bool read_rule(const ended_t *ended, const char *object, const char *path)
{
    piece_t rest = { .text = ended->said, .count = ended->said_count };
    piece_t line;
    bool is_listed = false;
    bool goes_on = true;                // the line before has ended with a backslash
    if (!read_skip(&rest, object) || !read_skip(&rest, ":")) { return false; }
    while (goes_on && read_line(&rest, &line)) {
        goes_on = false;
        while (read_skip(&line, " ")) {
            piece_t after = line;
            const bool is_here = read_skip(&after, path) && (after.count == 0u || after.text[0] == ' ');
            is_listed = is_listed || is_here;
            goes_on = read_begins(&line, "\\");
            while (line.count > 0u && line.text[0] != ' ') { drop(&line, 1u); }
        }
        if (line.count > 0u) { return false; }
    }
    return is_listed && !goes_on && rest.count == 0u;
}

check_state_t read_fields(const ended_t *ended, const char *object, findings_t *findings)
{
    static const char *const MARKS[] = { ": error: ", NULL };
    const size_t before = count_noted(findings);
    piece_t rest = { .text = ended->said, .count = ended->said_count };
    piece_t line;
    bool has_rule = false;              // clang writes it at the end of the file, after errors too
    bool is_whole = ended->code == 0 || ended->code == 1;
    while (read_line(&rest, &line)) {
        piece_t path;
        uint32_t number = 0u;
        if (read_begins(&line, object)) { has_rule = true; }
        if (!has_text(&line, "error: ")) { continue; }
        if (has_text(&line, "field-initializers]") && note_line(&line, MARKS, findings)) { continue; }
        const bool is_in_module = read_place(&line, &path, &number) && read_begins(&line, ": error: ");
        is_whole = is_whole && is_in_module;
    }
    if (is_whole && has_rule && count_noted(findings) == before) { return CHECK_PASSED; }            // right C that is no C++ gets here too
    return judge(ended, is_whole && has_rule, before, findings);
}

check_state_t read_tidy(const ended_t *ended, const char *const paths[2], findings_t *findings)
{
    static const char *const BEGINS[2] = { "[1/2] Processing file /project/", "[2/2] Processing file /project/" };
    const size_t before = count_noted(findings);
    piece_t rest = { .text = ended->said, .count = ended->said_count };
    if (has_text(&rest, "[clang-diagnostic-")) { return CHECK_NO_ANSWER; }                           // a file did not compile
    if (ended->code != 0) { return judge(ended, note_errors(ended, findings), before, findings); }
    for (size_t i = 0u; i < 2u; ++i) {
        if (!read_skip(&rest, BEGINS[i]) || !read_skip(&rest, paths[i])) { return CHECK_NO_ANSWER; }
        if (!read_skip(&rest, ".\n")) { return CHECK_NO_ANSWER; }
    }
    return rest.count == 0u ? CHECK_PASSED : CHECK_NO_ANSWER;
}

check_state_t read_cppcheck(const ended_t *ended, const char *path, findings_t *findings)
{
    const size_t before = count_noted(findings);
    piece_t rest = { .text = ended->said, .count = ended->said_count };
    if (!read_skip(&rest, "Checking ") || !read_skip(&rest, path)) { return CHECK_NO_ANSWER; }
    const bool is_whole = read_skip(&rest, " ...\n") && note_cppcheck(&rest, findings);
    return judge(ended, is_whole, before, findings);
}
