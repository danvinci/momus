// coverage.c: whether the claims with drawn values reach every line, branch and condition of the module's code
// A condition is reached when it alone has changed the outcome of its decision, which is called MC/DC
#include "drive.h"
#include "options.h"

extern const recipe_t RECIPE_COVERAGE;

enum { STEP_BUILD, STEP_RUN, STEP_MERGE, STEP_SHOW_CODE, STEP_SHOW_HEADER };

static const file_t *find_file(const module_t *module, const char *path)
{
    for (size_t i = 0u; i < module->file_count; ++i) {
        if (strcmp(module->files[i].path, path) == 0) { return &module->files[i]; }
    }
    return NULL;
}

// the header that belongs to the code, such as src/run.h to src/run.c, because functions in it are code of the module too
static const file_t *find_header(const module_t *module)
{
    char path[FINDING_PATH];
    const size_t count = strlen(module->code);
    if (count == 0u || count >= sizeof path) { return NULL; }
    (void)memcpy(path, module->code, count + 1u);
    path[count - 1u] = 'h';
    return find_file(module, path);
}

static write_t write_step(const module_t *module, const char *claims_name, size_t number, const ended_t *last, step_t *step)
{
    static const char *const BUILD[] = {
        "-Werror", "-O0", "-fprofile-instr-generate=/out/raw", "-fcoverage-mapping", "-fcoverage-mcdc", NULL,
    };
    static const char *const MERGE[] = { "/usr/bin/llvm-profdata", "merge", "-o", "/out/data", "/out/raw", NULL };
    static const char *const SHOW[] = {
        "/usr/bin/llvm-cov", "show", "/out/program", "-instr-profile=/out/data", "-show-branches=count", "-show-mcdc",
        "-show-expansions",                                // without it, the branches of a macro from another file stay unseen
        "-show-instantiations=false", NULL,
    };
    (void)claims_name;
    (void)last;
    if (!drive_has_work(module, DRIVE_DRAWN)) { return WRITE_NO_ANSWER; }
    const file_t *header = find_header(module);
    switch (number) {
        case STEP_BUILD:
            words_add(&step->words, "/usr/bin/clang", "");
            words_add_all(&step->words, OPTIONS_MEANING);
            words_add_all(&step->words, BUILD);
            drive_add(step, module, DRIVE_DRAWN);
            return WRITE_STEP;
        case STEP_RUN:
            words_add(&step->words, "/out/program", "");
            return WRITE_STEP;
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
    uint32_t line;                  // the last line of the file that was shown, from 1
    bool is_reached;                // a claim has reached it, or it holds no code
    uint32_t reached_count;         // how many lines a claim has reached
    uint32_t gap_from;              // the first of the lines that no claim has reached, or 0 outside of such a gap
    uint32_t gap_end;               // the last of them
    size_t decision;                // where the report of the present decision begins
    uint32_t decision_line;         // the line on which that decision begins
} view_t;

static void note(const view_t *view, uint32_t line, const char *words)
{
    const size_t path_count = strlen(view->path);
    read_note(view->findings, view->path, path_count, line, words, strlen(words));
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

static void skip_spaces(const ended_t *ended, size_t *next)
{
    while (drive_skip(ended, next, " ")) { }
}

// a count as llvm-cov writes it, such as 0, 17 or 4.39M
static bool skip_count(const ended_t *ended, size_t *next, bool *is_zero)
{
    static const char *const UNITS[] = { "k", "M", "G", "T", "P", "E" };
    const size_t from = *next;
    uint64_t number = 0u;
    if (!drive_skip_number(ended, next, &number)) { return false; }
    if (drive_skip(ended, next, ".") && !drive_skip_number(ended, next, &number)) { return false; }
    for (size_t i = 0u; i < sizeof UNITS / sizeof UNITS[0]; ++i) {
        if (drive_skip(ended, next, UNITS[i])) { break; }
    }
    *is_zero = *next == from + 1u && ended->said[from] == '0';
    return true;
}

// "   12|  4.39M|text" for a line of code, "   13|       |text" for any other; each line of the file has to come, in order
static bool read_source_line(view_t *view, size_t from)
{
    const ended_t *ended = view->ended;
    size_t next = from;
    uint64_t number = 0u;
    bool is_zero = false;
    skip_spaces(ended, &next);
    if (!drive_skip_number(ended, &next, &number) || !drive_skip(ended, &next, "|")) { return false; }
    if (number != view->line + 1u) { return false; }
    view->line = (uint32_t)number;
    view->is_reached = true;
    skip_spaces(ended, &next);
    if (drive_skip(ended, &next, "|")) { return true; }
    if (!skip_count(ended, &next, &is_zero) || !drive_skip(ended, &next, "|")) { return false; }
    view->is_reached = !is_zero;
    if (is_zero) {
        if (view->gap_from == 0u) { view->gap_from = view->line; }
        view->gap_end = view->line;
        return true;
    }
    ++view->reached_count;
    end_gap(view);
    return true;
}

// "True: 17" or "Folded", which is a side that the compiler has ruled out
static bool skip_side(const ended_t *ended, size_t *next, const char *name, bool *is_missing)
{
    *is_missing = false;
    if (drive_skip(ended, next, "Folded")) { return true; }
    return drive_skip(ended, next, name) && skip_count(ended, next, is_missing);
}

// "12:9): [True: 89.0k, False: 0]", behind the words "Branch ("
static bool read_branch(const view_t *view, size_t from, bool is_in_macro)
{
    const ended_t *ended = view->ended;
    const size_t place_end = drive_find(ended, from, ")");
    size_t next = place_end;
    bool lacks_true = false;
    bool lacks_false = false;
    if (!drive_skip(ended, &next, "): [")) { return false; }
    if (drive_skip(ended, &next, "Folded - Ignored]")) { return true; }
    if (!skip_side(ended, &next, "True: ", &lacks_true) || !drive_skip(ended, &next, ", ")) { return false; }
    if (!skip_side(ended, &next, "False: ", &lacks_false) || !drive_skip(ended, &next, "]")) { return false; }
    if (!view->is_reached || (!lacks_true && !lacks_false)) { return true; }
    const char *missing = "evaluated";
    if (!lacks_false) { missing = "true"; }
    if (!lacks_true) { missing = "false"; }
    const char *macro = is_in_macro ? " of a macro" : "";
    char words[FINDING_WORDS];
    (void)snprintf(words, sizeof words, "the condition at %.*s%s is never %s", (int)(place_end - from), ended->said + from, macro, missing);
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
static bool read_pair(const view_t *view, size_t from, size_t line_end)
{
    const ended_t *ended = view->ended;
    size_t next = from;
    uint64_t number = 0u;
    if (!drive_skip_number(ended, &next, &number) || !drive_skip(ended, &next, "-Pair: ")) { return false; }
    if (drive_skip(ended, &next, "covered: ") || drive_skip(ended, &next, "constant folded")) { return true; }
    if (!drive_skip(ended, &next, "not covered") || next != line_end || view->decision_line == 0u) { return false; }
    if (!view->is_reached) { return true; }
    char words[FINDING_WORDS];
    (void)snprintf(words, sizeof words, "Condition C%" PRIu64 " --> (", number);
    const size_t condition = drive_find(ended, view->decision, words);
    if (condition >= from) { return false; }
    const size_t place = condition + strlen(words);
    const size_t place_end = drive_find(ended, place, ")");
    (void)snprintf(words, sizeof words, "the condition at %.*s ", (int)(place_end - place), ended->said + place);
    if (is_noted(view, words)) { return true; }
    (void)snprintf(words, sizeof words, "the condition at %.*s never decides alone", (int)(place_end - place), ended->said + place);
    note(view, view->decision_line, words);
    return true;
}

// a line of a report, which begins with one bar, or with more inside the expansion of a macro
static bool read_report_line(view_t *view, size_t from, size_t line_end)
{
    const ended_t *ended = view->ended;
    size_t next = from;
    uint32_t bars = 0u;
    skip_spaces(ended, &next);
    while (drive_skip(ended, &next, "|")) {
        ++bars;
        skip_spaces(ended, &next);
    }
    if (drive_skip(ended, &next, "Branch (")) { return read_branch(view, next, bars > 1u); }
    if (drive_skip(ended, &next, "--> MC/DC Decision Region (") || drive_skip(ended, &next, "---> MC/DC Decision Region (")) {
        uint64_t number = 0u;
        view->decision = from;
        if (!drive_skip_number(ended, &next, &number)) { return false; }
        view->decision_line = (uint32_t)number;
        return true;
    }
    const size_t pair = drive_find(ended, next, "-Pair: ");
    if (pair < line_end && drive_skip(ended, &next, "C")) { return read_pair(view, next, line_end); }
    return true;
}

static uint32_t count_lines(const file_t *file)
{
    uint32_t count = 0u;
    for (size_t i = 0u; i < file->size; ++i) { count += file->content[i] == (uint8_t)'\n' ? 1u : 0u; }
    return count;
}

static bool read_line(view_t *view, size_t from, size_t line_end)
{
    size_t next = from;
    if (line_end == from || drive_skip(view->ended, &next, "  ----")) { return true; }
    if (drive_skip(view->ended, &next, "  |")) { return read_report_line(view, from, line_end); }
    return read_source_line(view, from);
}

// no answer unless this reader knows every line, and all lines of the file have come
static check_state_t read_view(const file_t *file, bool may_be_empty, const ended_t *ended, findings_t *findings)
{
    if (file == NULL || ended->code != 0) { return CHECK_NO_ANSWER; }
    if (ended->said_count == 0u) { return may_be_empty ? CHECK_PASSED : CHECK_NO_ANSWER; }
    view_t view = { .ended = ended, .path = file->path, .findings = findings };
    for (size_t from = 0u; from < ended->said_count;) {
        const size_t line_end = drive_line_end(ended, from);
        if (!read_line(&view, from, line_end)) { return CHECK_NO_ANSWER; }
        from = line_end + 1u;
    }
    end_gap(&view);
    if (view.line < count_lines(file) || (view.reached_count == 0u && !may_be_empty)) { return CHECK_NO_ANSWER; }
    return findings->count == 0u ? CHECK_PASSED : CHECK_FOUND;
}

static check_state_t read_end(const module_t *module, const char *claims_name, size_t number, const ended_t *ended, findings_t *findings)
{
    (void)claims_name;
    switch (number) {
        case STEP_BUILD: return read_compiler(ended, findings);
        case STEP_RUN: return drive_read_end(module, DRIVE_DRAWN, ended, findings);
        case STEP_MERGE: return ended->code == 0 && ended->said_count == 0u ? CHECK_PASSED : CHECK_NO_ANSWER;
        case STEP_SHOW_CODE: return read_view(find_file(module, module->code), false, ended, findings);
        case STEP_SHOW_HEADER: return read_view(find_header(module), true, ended, findings);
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
        .finding = "the condition at 5:9 is never true",
    },
    {
        .what = "the same, inside a macro",
        .code = "#include <stdbool.h>\n"
                "#define EITHER(first, second) ((first) ? (first) : (second))\n"
                "bool planted(bool a, bool b, bool c);\n"
                "bool planted(bool a, bool b, bool c)\n"
                "{\n"
                "    const bool result = EITHER(b, c);\n"
                "    return result != EITHER(a, c);\n"
                "}\n",
        .claims = PLANTED_CLAIMS("!a"),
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
        .finding = "the condition at 5:18 never decides alone",
    },
    {
        .what = "a decision inside another one, which clang leaves out of its count",
        .code = "#include <stdbool.h>\n"
                "bool planted(bool a, bool b, bool c);\n"
                "static bool is_same(bool left, bool right) { return left == right; }\n"
                "bool planted(bool a, bool b, bool c)\n"
                "{\n"
                "    return a && is_same(b && c, c);\n"
                "}\n",
        .claims = PLANTED_CLAIMS("true"),
        .finding = "unsupported MC/DC boolean expression",
    },
};

const recipe_t RECIPE_COVERAGE = {
    .name = "coverage",
    .needs = "tests",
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
