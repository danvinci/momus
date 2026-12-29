// coverage.c: whether the claims with drawn values reach every line, branch and condition of the module's code
// A condition is reached when it alone has changed the outcome of its decision, which is called MC/DC
// It reads what the program of memory has left behind, so nothing is built or run again
#include "drive.h"

extern const recipe_t RECIPE_COVERAGE;

enum { STEP_MERGE, STEP_SHOW_CODE, STEP_SHOW_HEADER };

static const file_t *find_code(const module_t *module)
{
    for (size_t i = 0u; i < module->file_count; ++i) {
        if (strcmp(module->files[i].path, module->code) == 0) { return &module->files[i]; }
    }
    return NULL;
}

static write_t write_step(const module_t *module, const char *claims_name, size_t number, const ended_t *last, step_t *step)
{
    static const char *const MERGE[] = { "/usr/bin/llvm-profdata", "merge", "-o", "/out/data", "/before/raw", NULL };
    static const char *const SHOW[] = {
        "/usr/bin/llvm-cov", "show", "/before/program", "-instr-profile=/out/data", "-show-branches=count", "-show-mcdc",
        "-show-expansions",                                // without it, the branches of a macro from another file stay unseen
        "-show-instantiations=false", NULL,
    };
    (void)claims_name;
    (void)last;
    const file_t *header = drive_find_header(module);
    switch (number) {
        case STEP_MERGE:
            words_add_all(&step->words, MERGE);
            return WRITE_STEP;
        case STEP_SHOW_CODE:
            words_add_all(&step->words, SHOW);
            words_add(&step->words, module->code, "");
            return WRITE_STEP;
        case STEP_SHOW_HEADER:
            if (header == NULL) { return WRITE_NO_MORE; }
            words_add_all(&step->words, SHOW);
            words_add(&step->words, header->path, "");
            return WRITE_STEP;
        default: return WRITE_NO_MORE;
    }
}

typedef struct {
    const ended_t *ended;           // what llvm-cov said
    const char *path;               // the file that it shows
    findings_t *findings;           // what has been found in it
    piece_t text;                   // the last line of the file that was shown, without its number and its count
    uint32_t line;                  // the number of that line, from 1
    bool is_reached;                // a claim has reached it, or it holds no code
    uint32_t reached_count;         // how many lines a claim has reached
    uint32_t gap_from;              // the first of the lines that no claim has reached, or 0 outside of such a gap
    uint32_t gap_end;               // the last of them
    piece_t decision;               // the output from where the report of the present decision begins
    uint32_t decision_line;         // the line on which that decision begins
} view_t;

static void note(const view_t *view, uint32_t line, const char *words)
{
    const size_t path_count = strlen(view->path);
    const size_t word_count = strlen(words);
    read_note(view->findings, view->path, path_count, line, words, word_count);
}

static void end_gap(view_t *view)
{
    char words[FINDING_WORDS];
    if (view->gap_from == 0u) { return; }
    if (view->gap_from == view->gap_end) {
        (void)snprintf(words, sizeof words, "no claim reaches this line");
    } else {
        (void)snprintf(words, sizeof words, "no claim reaches the lines %" PRIu32 " to %" PRIu32, view->gap_from, view->gap_end);
    }
    note(view, view->gap_from, words);
    view->gap_from = 0u;
}

static void skip_spaces(piece_t *rest)
{
    while (read_skip(rest, " ")) { }
}

// a count as llvm-cov writes it, such as 0, 17 or 4.39M
static bool skip_count(piece_t *rest, bool *is_zero)
{
    static const char *const UNITS[] = { "k", "M", "G", "T", "P", "E" };
    const char *from = rest->text;
    uint64_t number = 0u;
    if (!read_number(rest, &number)) { return false; }
    if (read_skip(rest, ".") && !read_number(rest, &number)) { return false; }
    for (size_t i = 0u; i < sizeof UNITS / sizeof UNITS[0]; ++i) {
        if (read_skip(rest, UNITS[i])) { break; }
    }
    *is_zero = rest->text == from + 1u && from[0] == '0';
    return true;
}

// "   12|  4.39M|text" for a line of code, "   13|       |text" for any other; each line of the file has to come, in order
static bool read_source_line(view_t *view, piece_t rest)
{
    uint64_t number = 0u;
    bool is_zero = false;
    skip_spaces(&rest);
    if (!read_number(&rest, &number) || !read_skip(&rest, "|") || number != view->line + 1u) { return false; }
    view->line = (uint32_t)number;
    view->is_reached = true;
    skip_spaces(&rest);
    const bool has_no_code = read_skip(&rest, "|");
    if (!has_no_code && (!skip_count(&rest, &is_zero) || !read_skip(&rest, "|"))) { return false; }
    view->text = rest;
    view->is_reached = !is_zero;
    if (has_no_code) { return true; }
    if (is_zero) {
        if (view->gap_from == 0u) { view->gap_from = view->line; }
        view->gap_end = view->line;
        return true;
    }
    ++view->reached_count;
    end_gap(view);
    return true;
}

// behind the expansion of a macro, llvm-cov shows the same line once more, with blanks in place of its number and its count
static bool is_shown_again(const view_t *view, piece_t rest)
{
    static const char BLANKS[] = "              ";
    if (!read_skip(&rest, BLANKS)) { return false; }
    return rest.count == view->text.count && memcmp(rest.text, view->text.text, rest.count) == 0;
}

// "True: 17" or "Folded", which is a side that the compiler has ruled out
static bool skip_side(piece_t *rest, const char *name, bool *is_missing)
{
    *is_missing = false;
    if (read_skip(rest, "Folded")) { return true; }
    return read_skip(rest, name) && skip_count(rest, is_missing);
}

// "12:9): [True: 89.0k, False: 0]", behind the words "Branch ("
static bool read_branch(const view_t *view, piece_t rest, bool is_in_macro)
{
    piece_t place;
    bool lacks_true = false;
    bool lacks_false = false;
    if (!read_until(&rest, "): [", &place)) { return false; }
    if (read_skip(&rest, "Folded - Ignored]")) { return true; }
    if (!skip_side(&rest, "True: ", &lacks_true) || !read_skip(&rest, ", ")) { return false; }
    if (!skip_side(&rest, "False: ", &lacks_false) || !read_skip(&rest, "]")) { return false; }
    if (!view->is_reached || (!lacks_true && !lacks_false)) { return true; }
    const char *missing = "evaluated";
    if (!lacks_false) { missing = "true"; }
    if (!lacks_true) { missing = "false"; }
    const char *macro = is_in_macro ? " of a macro" : "";
    char words[FINDING_WORDS];
    (void)snprintf(words, sizeof words, "the condition at %.*s%s is never %s", (int)place.count, place.text, macro, missing);
    note(view, view->line, words);
    return true;
}

// a condition that is never true or never false cannot decide anything, and is noted already
static bool is_noted(const view_t *view, const char *words)
{
    const size_t word_count = strlen(words);
    for (size_t i = 0u; i < view->findings->count; ++i) {
        const finding_t *one = &view->findings->list[i];
        if (one->line >= view->decision_line && strncmp(one->words, words, word_count) == 0) { return true; }
    }
    return false;
}

// "2-Pair: not covered", behind the letter C; the same report has said before where condition 2 stands
static bool read_pair(const view_t *view, piece_t rest)
{
    uint64_t number = 0u;
    char words[FINDING_WORDS];
    piece_t behind = view->decision;
    piece_t before;
    piece_t place;
    if (!read_number(&rest, &number) || !read_skip(&rest, "-Pair: ")) { return false; }
    if (read_begins(&rest, "covered: ") || read_begins(&rest, "constant folded")) { return true; }
    if (!read_skip(&rest, "not covered") || rest.count > 0u || view->decision_line == 0u) { return false; }
    if (!view->is_reached) { return true; }
    (void)snprintf(words, sizeof words, "Condition C%" PRIu64 " --> (", number);
    if (!read_until(&behind, words, &before) || behind.text > rest.text || !read_until(&behind, ")", &place)) { return false; }
    (void)snprintf(words, sizeof words, "the condition at %.*s ", (int)place.count, place.text);
    if (is_noted(view, words)) { return true; }
    (void)snprintf(words, sizeof words, "the condition at %.*s never decides alone", (int)place.count, place.text);
    note(view, view->decision_line, words);
    return true;
}

// a line of a report, which begins with one bar, or with more inside the expansion of a macro
static bool read_report_line(view_t *view, piece_t line)
{
    piece_t rest = line;
    piece_t before;
    uint32_t bars = 0u;
    uint64_t number = 0u;
    skip_spaces(&rest);
    while (read_skip(&rest, "|")) {
        ++bars;
        skip_spaces(&rest);
    }
    if (read_skip(&rest, "Branch (")) { return read_branch(view, rest, bars > 1u); }
    if (read_skip(&rest, "--> MC/DC Decision Region (") || read_skip(&rest, "---> MC/DC Decision Region (")) {
        const size_t used = (size_t)(line.text - view->ended->said);
        view->decision = (piece_t){ .text = line.text, .count = view->ended->said_count - used };
        if (!read_number(&rest, &number)) { return false; }
        view->decision_line = (uint32_t)number;
        return true;
    }
    piece_t pair = rest;
    if (read_until(&pair, "-Pair: ", &before) && read_skip(&rest, "C")) { return read_pair(view, rest); }
    return true;
}

static uint32_t count_lines(const file_t *file)
{
    uint32_t count = 0u;
    for (size_t i = 0u; i < file->size; ++i) { count += file->content[i] == (uint8_t)'\n' ? 1u : 0u; }
    return count;
}

static bool read_view_line(view_t *view, piece_t line)
{
    if (line.count == 0u || read_begins(&line, "  ----")) { return true; }
    if (read_begins(&line, "  |")) { return read_report_line(view, line); }
    return is_shown_again(view, line) || read_source_line(view, line);
}

// no answer unless this reader knows every line, and all lines of the file have come
static check_state_t read_view(const file_t *file, bool may_be_empty, const ended_t *ended, findings_t *findings)
{
    if (file == NULL || ended->code != 0) { return CHECK_NO_ANSWER; }
    if (ended->said_count == 0u) { return may_be_empty ? CHECK_PASSED : CHECK_NO_ANSWER; }
    const piece_t nothing = { .text = "", .count = 0u };
    view_t view = {
        .ended = ended,
        .path = file->path,
        .findings = findings,
        .text = nothing,
        .line = 0u,
        .is_reached = true,
        .reached_count = 0u,
        .gap_from = 0u,
        .gap_end = 0u,
        .decision = nothing,
        .decision_line = 0u,
    };
    piece_t rest = { .text = ended->said, .count = ended->said_count };
    piece_t line;
    while (read_line(&rest, &line)) {
        if (!read_view_line(&view, line)) { return CHECK_NO_ANSWER; }
    }
    end_gap(&view);
    if (view.line < count_lines(file) || (view.reached_count == 0u && !may_be_empty)) { return CHECK_NO_ANSWER; }
    return findings->count == 0u ? CHECK_PASSED : CHECK_FOUND;
}

// llvm-cov says nothing about a header without a function, nor about one that nobody reads; clang has shown that the code reads it
static check_state_t read_end(const module_t *module, const char *claims_name, size_t number, const ended_t *ended, findings_t *findings)
{
    (void)claims_name;
    switch (number) {
        case STEP_MERGE: return ended->code == 0 && ended->said_count == 0u ? CHECK_PASSED : CHECK_NO_ANSWER;
        case STEP_SHOW_CODE: return read_view(find_code(module), false, ended, findings);
        case STEP_SHOW_HEADER: return read_view(drive_find_header(module), true, ended, findings);
        default: return CHECK_NO_ANSWER;
    }
}

#define PLANTED_CLAIMS(condition)                                     \
    "#include \"momus.h\"\n"                                          \
    "bool planted(bool a, bool b, bool c);\n"                         \
    "void claims_planted(void);\n"                                    \
    "void claims_planted(void)\n"                                     \
    "{\n"                                                             \
    "    const bool a = any_bool();\n"                                \
    "    const bool b = any_bool();\n"                                \
    "    const bool c = any_bool();\n"                                \
    "    ASSUME(" condition ");\n"                                    \
    "    const bool result = planted(a, b, c);\n"                     \
    "    CLAIM(\"any answer will do\", result || !result);\n"         \
    "}\n"

static const fault_t FAULTS[] = {
    {
        .what = "lines that no claim reaches",
        .code = "#include <stdbool.h>\n"
                "bool planted(bool a, bool b, bool c);\n"
                "bool planted(bool a, bool b, bool c)\n"
                "{\n"
                "    bool result = a;\n"
                "    if (b && c) {\n"
                "        result = !result;\n"
                "        result = result && b;\n"
                "    }\n"
                "    return result;\n"
                "}\n",
        .claims = PLANTED_CLAIMS("!b || !c"),
        .chip = NULL,
        .finding = "no claim reaches the lines 7 to 9",
    },
    {
        .what = "a way out that no claim takes, on a line that every claim reaches",
        .code = "#include <stdbool.h>\n"
                "bool planted(bool a, bool b, bool c);\n"
                "bool planted(bool a, bool b, bool c)\n"
                "{\n"
                "    if (a) { return b; }\n"
                "    return c;\n"
                "}\n",
        .claims = PLANTED_CLAIMS("!a"),
        .chip = NULL,
        .finding = "the condition at 5:9 is never true",
    },
    {
        .what = "the same, inside the second of two macros on one line",
        .code = "#include <stdbool.h>\n"
                "#define EITHER(first, second) ((first) ? (first) : (second))\n"
                "bool planted(bool a, bool b, bool c);\n"
                "bool planted(bool a, bool b, bool c)\n"
                "{\n"
                "    return EITHER(b, c) != EITHER(a, c);\n"
                "}\n",
        .claims = PLANTED_CLAIMS("!a"),
        .chip = NULL,
        .finding = "of a macro is never true",
    },
    {
        .what = "a condition that is true and false, but never decides",
        .code = "#include <stdbool.h>\n"
                "bool planted(bool a, bool b, bool c);\n"
                "bool planted(bool a, bool b, bool c)\n"
                "{\n"
                "    return (a && b) || c;\n"
                "}\n",
        .claims = PLANTED_CLAIMS("!a || b || c"),
        .chip = NULL,
        .finding = "the condition at 5:18 never decides alone",
    },
};

const recipe_t RECIPE_COVERAGE = {
    .name = "coverage",
    .needs = "memory",
    .kind = KIND_TESTS,
    .is_slow = false,
    .is_for_each_claims = false,
    .is_for_standard = false,
    .needs_claims = true,
    .needs_chip = false,
    .reads_every_end = false,
    .processors = 1u,
    .write_step = write_step,
    .read_end = read_end,
    .faults = FAULTS,
    .fault_count = sizeof FAULTS / sizeof FAULTS[0],
};
