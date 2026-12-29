// read_claims.c: what must hold for the readers, whatever a tool has said
// Each output is put together from lines that the tools have printed, and each line says here what it has to mean
#include "momus.h"
#include "read.h"
#include <string.h>

#define TEXT_MAX 700u
#define ROWS_MAX 4u                         // lines drawn for one output
#define BYTES_MAX 6u                        // of a text with any bytes

void claims_pieces(void);
void claims_lines(void);
void claims_number(void);
void claims_place(void);
void claims_note(void);
void claims_silence(void);
void claims_compiler(void);
void claims_fields(void);
void claims_tidy(void);
void claims_cppcheck(void);
void claims_rule(void);
void cases_left_out(void);

typedef enum {
    MEANS_NOTHING = 0,                      // the reader passes over it
    MEANS_FAULT,                            // a finding
    MEANS_FAILURE,                          // the tool itself has failed, so there is no answer
} meaning_t;

typedef struct {
    meaning_t meaning;                      // what the line says about the module
    uint32_t line;                          // the line of the fault, or 0
    const char *path;                       // the file of the fault, or NULL
    const char *words;                      // its words, or NULL
    const char *text;                       // the whole line of the tool, with its end
} row_t;

#define FAULT(number, file, sentence, whole) { .meaning = MEANS_FAULT, .line = (number), .path = (file), .words = (sentence), .text = whole "\n" }
#define NOTHING(whole) { .meaning = MEANS_NOTHING, .line = 0u, .path = NULL, .words = NULL, .text = whole "\n" }
#define FAILURE(whole) { .meaning = MEANS_FAILURE, .line = 0u, .path = NULL, .words = NULL, .text = whole "\n" }

typedef struct {
    size_t count;                           // how many faults the output holds
    const row_t *faults[ROWS_MAX];          // the lines that tell them, in order
    bool has_failure;                       // one line says that the tool has failed
} expected_t;

static char said[TEXT_MAX];                 // the output
static size_t said_count;                   // how many bytes of it
static findings_t findings;                 // what the reader has noted

static void put(const char *text)
{
    for (size_t i = 0u; text[i] != '\0' && said_count < TEXT_MAX; ++i) {
        said[said_count] = text[i];
        ++said_count;
    }
}

static void put_rows(const row_t *rows, uint32_t row_count, expected_t *expected)
{
    const uint32_t count = any_below(ROWS_MAX + 1u);
    *expected = (expected_t){ .count = 0u, .faults = { NULL }, .has_failure = false };
    for (uint32_t i = 0u; i < count; ++i) {
        const row_t *row = &rows[any_below(row_count)];
        put(row->text);
        expected->has_failure = expected->has_failure || row->meaning == MEANS_FAILURE;
        if (row->meaning != MEANS_FAULT) { continue; }
        expected->faults[expected->count] = row;
        ++expected->count;
    }
}

static void fill_end(ended_t *ended, int code)
{
    *ended = (ended_t){ .has_exited = true, .code = code, .said = said, .said_count = said_count };
}

static void fill_any_end(ended_t *ended)    // a pass, a fault, a crashed gcc, or a tool that a signal has ended
{
    static const int CODES[5] = { 0, 1, 4, 139, 255 };
    fill_end(ended, CODES[any_below(5u)]);
}

static size_t begin_findings(void)          // some that an earlier step has left
{
    findings.count = any_below(3u);
    findings.left_out = 0u;
    return findings.count;
}

static void claim_findings(const expected_t *expected, check_state_t state, size_t before)
{
    const size_t added = state == CHECK_FOUND ? expected->count : 0u;
    const uint32_t any = any_below(ROWS_MAX);
    CLAIM("every fault is noted behind the earlier ones, and nothing is noted without an answer", findings.count == before + added && findings.left_out == 0u);
    if (any >= added) { return; }
    const finding_t *noted = &findings.list[before + any];
    const row_t *row = expected->faults[any];
    CLAIM("a fault keeps its line", noted->line == row->line);
    CLAIM("a fault keeps its file, without the folder of the sandbox", strcmp(noted->path, row->path) == 0);
    CLAIM("a fault keeps its words", strcmp(noted->words, row->words) == 0);
}

static const row_t COMPILER_ROWS[17] = {
    FAULT(12u, "src/a.c", "bad cast [-Werror=conversion]", "src/a.c:12:5: error: bad cast [-Werror=conversion]"),
    FAULT(7u, "src/a.h", "c: error: d", "/project/src/a.h:7: error: c: error: d"),
    FAULT(5u, "src/a.c", "unrecognizable insn:", "src/a.c:5:1: error: unrecognizable insn:"),
    NOTHING("src/a.c: In function 'planted':"),
    NOTHING("src/a.c:9:1: note: declared here"),
    NOTHING("   12 | puts(\"error: x\");"),
    NOTHING("cc1: all warnings being treated as errors"),
    FAILURE("src/a.c:5:1: internal compiler error: in extract_insn, at recog.cc:2812"),
    FAILURE("src/a.c:1:10: fatal error: x.h: No such file or directory"),
    FAILURE("src/a.c:3:1: fatal error: error writing to /tmp/cc.s: No space left on device"),
    FAILURE("fatal error: too many errors emitted, stopping now [-ferror-limit=]"),
    FAILURE("clang: error: clang frontend command failed with exit code 139"),
    FAILURE("collect2: error: ld returned 1 exit status"),
    FAILURE("/momus/drive.c:3:4: error: x"),
    FAILURE("<command-line-config>:1:11: error: x"),
    FAILURE("src/a.c:0: error: x"),
    FAILURE("src/a.c:4: error: "),
};

void claims_compiler(void)
{
    expected_t expected;
    ended_t ended;
    said_count = 0u;
    put_rows(COMPILER_ROWS, 17u, &expected);
    fill_any_end(&ended);
    const size_t before = begin_findings();
    const check_state_t state = read_compiler(&ended, &findings);
    const bool is_silent = ended.code == 0 && said_count == 0u;
    const bool has_fault = ended.code == 1 && expected.count > 0u && !expected.has_failure;
    CLAIM("a compiler passes with code 0 and without a word, and only then", (state == CHECK_PASSED) == is_silent);
    CLAIM("a compiler has found a fault when it tells one with code 1 and has not failed itself, and only then", (state == CHECK_FOUND) == has_fault);
    claim_findings(&expected, state, before);
}

void claims_silence(void)                   // and texts so short that no line fits
{
    static const char *const PATHS[2] = { "a.c", "a.c" };
    ended_t ended;
    said_count = any_below(BYTES_MAX);
    for (size_t i = 0u; i < said_count; ++i) { said[i] = (char)any_byte(); }
    fill_any_end(&ended);
    const size_t before = begin_findings();
    const bool is_silent = said_count == 0u && ended.code == 0;
    const check_state_t state = read_compiler(&ended, &findings);
    const check_state_t tidy = read_tidy(&ended, PATHS, &findings);
    const check_state_t cppcheck = read_cppcheck(&ended, "a.c", &findings);
    const check_state_t fields = read_fields(&ended, "/out/0.o", &findings);
    CLAIM("only a compiler may be silent, and only with code 0", state == (is_silent ? CHECK_PASSED : CHECK_NO_ANSWER));
    CLAIM("silence and scraps are no answer of any other tool", tidy == CHECK_NO_ANSWER && cppcheck == CHECK_NO_ANSWER && fields == CHECK_NO_ANSWER);
    CLAIM("silence and scraps are no rule", !read_rule(&ended, "/out/0.o", "a.c"));
    CLAIM("silence and scraps note nothing", findings.count == before && findings.left_out == 0u);
}

#define NO_LIMIT "missing field 'limit' initializer [-Werror,-Wmissing-designated-field-initializers]"
#define NO_B "missing field 'b' initializer [-Werror,-Wmissing-field-initializers]"

static const row_t FIELD_ROWS[8] = {
    FAULT(7u, "src/a.c", NO_LIMIT, "src/a.c:7:9: error: " NO_LIMIT),
    FAULT(8u, "src/a.c", NO_B, "src/a.c:8:9: error: " NO_B),
    NOTHING("src/a.c:6:17: error: cannot initialize a variable of type 'const char *' with an rvalue of type 'const void *'"),
    NOTHING("2 errors generated."),
    FAILURE("src/a.c:1:10: fatal error: 'x.h' file not found"),
    FAILURE("clang: error: unable to execute command: Segmentation fault"),
    FAILURE("/usr/include/math.h:3:4: error: x"),
    FAILURE("/usr/include/math.h:3:4: error: " NO_B),
};

void claims_fields(void)
{
    expected_t expected;
    ended_t ended;
    said_count = 0u;
    const uint32_t rule_kind = any_below(3u);              // in front of the other lines, behind them, or missing
    if (rule_kind == 0u) { put("/out/0.o: src/a.c src/a.h\n"); }
    put_rows(FIELD_ROWS, 8u, &expected);
    if (rule_kind == 1u) { put("/out/0.o: src/a.c src/a.h\n"); }
    const bool has_rule = rule_kind < 2u;
    fill_any_end(&ended);
    const size_t before = begin_findings();
    const check_state_t state = read_fields(&ended, "/out/0.o", &findings);
    const bool has_code = ended.code == 0 || ended.code == 1;
    const bool has_looked = has_rule && has_code && !expected.has_failure;
    const bool has_fault = has_looked && ended.code == 1 && expected.count > 0u;
    CLAIM("C passes when clang has read all of it as C++ and names no field, whatever else is no C++, and only then", (state == CHECK_PASSED) == (has_looked && expected.count == 0u));
    CLAIM("a field was left out when clang names it with code 1, and only then", (state == CHECK_FOUND) == has_fault);
    claim_findings(&expected, state, before);
}

void claims_tidy(void)
{
    static const char *const PATHS[2] = { "src/a.c", "src/a_claims.c" };
    static const char WHOLE[] = "[1/2] Processing file /project/src/a.c.\n[2/2] Processing file /project/src/a_claims.c.\n";
    expected_t expected;
    ended_t ended;
    said_count = 0u;
    put(WHOLE);
    if (any_bool()) {                       // it did not get to both files
        said_count = any_below((uint32_t)said_count);
        put("\n");
    }
    const size_t named_count = said_count;
    put_rows(COMPILER_ROWS, 17u, &expected);
    const bool is_broken = any_below(4u) == 0u;
    if (is_broken) { put("/project/src/a.c:1:10: error: 'x.h' file not found [clang-diagnostic-error]\n"); }
    const bool is_quiet = said_count == named_count;
    const bool is_whole = named_count == sizeof WHOLE - 1u;
    fill_any_end(&ended);
    const size_t before = begin_findings();
    const check_state_t state = read_tidy(&ended, PATHS, &findings);
    const bool has_fault = ended.code == 1 && expected.count > 0u && !expected.has_failure && !is_broken;
    CLAIM("clang-tidy passes with code 0 when it names both files and nothing else, and only then", (state == CHECK_PASSED) == (ended.code == 0 && is_whole && is_quiet));
    CLAIM("clang-tidy has found a fault when it tells one with code 1 and every file has compiled, and only then", (state == CHECK_FOUND) == has_fault);
    claim_findings(&expected, state, before);
}

static const row_t CPPCHECK_ROWS[8] = {
    FAULT(3u, "src/a.c", "Uninitialized variable: x [uninitvar]", "src/a.c:3:12: error: Uninitialized variable: x [uninitvar]"),
    FAULT(4u, "src/a.c", "Null [nullPointer]", "src/a.c:4:5: warning: Null [nullPointer]"),
    FAULT(8u, "src/a.c", "Shift [shiftNegativeLHS]", "src/a.c:8:1: portability: Shift [shiftNegativeLHS]"),
    NOTHING("Checking src/a.c: MODE=MODE..."),
    NOTHING("Checking src/a.c: CHIP..."),
    FAILURE("src/a.c:0:0: information: Too many #ifdef configurations - cppcheck only checks 12 of 15 configurations. [toomanyconfigs]"),
    FAILURE("src/a.c:1:0: information: Limiting analysis of branches. [normalCheckLevelMaxBranches]"),
    FAILURE("src/a.c:1:2: information: Include file: \"x.h\" not found. [missingInclude]"),
};

#define ACTIVE "nofile:0:0: information: Active checkers: "
#define DETAILS " (use --checkers-report=<filename> to see details) [checkersReport]\n"

void claims_cppcheck(void)
{
    // only the first one says that the checkers ran; the second one stands behind syntaxError, unknownMacro and internalAstError
    static const char *const ENDS[6] = {
        ACTIVE "81/189" DETAILS, ACTIVE "There was critical errors" DETAILS, ACTIVE "0/189" DETAILS, ACTIVE "81\n", ACTIVE "81/189" DETAILS "x\n", "",
    };
    static const char *const BEGINS[4] = { "Checking src/a.c ...\n", "Checking src/a.c ...\n", "Checking src/b.c ...\n", "" };
    expected_t expected;
    ended_t ended;
    said_count = 0u;
    const uint32_t first = any_below(4u);
    put(BEGINS[first]);
    put_rows(CPPCHECK_ROWS, 8u, &expected);
    const uint32_t last = any_below(12u);
    const bool is_counted = last == 0u || last > 5u;
    put(ENDS[is_counted ? 0u : last]);
    fill_any_end(&ended);
    const size_t before = begin_findings();
    const check_state_t state = read_cppcheck(&ended, "src/a.c", &findings);
    const bool has_looked = first < 2u && is_counted && !expected.has_failure;
    const bool has_fault = has_looked && ended.code == 1 && expected.count > 0u;
    const bool is_clean = has_looked && ended.code == 0 && expected.count == 0u;
    CLAIM("Cppcheck passes with code 0 when it began with the file, left nothing out and counted its checkers, and only then", (state == CHECK_PASSED) == is_clean);
    CLAIM("Cppcheck has found a fault when it tells one with code 1 and has left nothing out, and only then", (state == CHECK_FOUND) == has_fault);
    claim_findings(&expected, state, before);
}

void claims_rule(void)
{
    static const char *const RULES[4] = {
        "/out/0.o: src/a.c src/a.h\n", "/out/0.o: src/a.c src/b.h \\\n src/a.h\n", "/out/0.o: \\\n src/a.c src/a.h", "/out/0.o: src/a.h \\\n src/a.c src/b.h\n",
    };
    static const char *const OTHERS[9] = {
        "/out/0.o src/a.c\n",
        "/out/0.o: src/a.c \\\nx\n",
        "/out/1.o: src/a.c src/a.h\n",
        "/out/0.o: src/a.c src/a.h \\\n",
        "/out/0.o: src/a.c src/a.h\nsrc/a.c:1: warning: x\n",
        "/out/0.o: src/a.cc xsrc/a.c src/a.h.c\n",
        "/out/0.o: src/a.c src/a.h\n\n",
        "/out/0.o:src/a.c\n",
        "src/a.c src/a.h\n",
    };
    ended_t ended;
    said_count = 0u;
    put(RULES[any_below(4u)]);
    fill_end(&ended, 0);
    CLAIM("a rule lists the files that it names, on whichever line", read_rule(&ended, "/out/0.o", "src/a.c") && read_rule(&ended, "/out/0.o", "src/a.h"));
    CLAIM("a rule lists no other file", !read_rule(&ended, "/out/0.o", "src/a") && !read_rule(&ended, "/out/0.o", "a.c"));
    said_count = 0u;
    put(OTHERS[any_below(9u)]);
    fill_end(&ended, 0);
    CLAIM("a rule for another object, a cut one, and one with words around it list nothing", !read_rule(&ended, "/out/0.o", "src/a.c"));
}

static void draw_text(char text[BYTES_MAX], piece_t *piece)
{
    static const char LETTERS[4] = { 'a', 'b', '\n', '1' };
    for (size_t i = 0u; i < BYTES_MAX; ++i) { text[i] = LETTERS[any_below(4u)]; }
    *piece = (piece_t){ .text = text, .count = any_below(BYTES_MAX + 1u) };
}

static bool is_rest(const piece_t *rest, const piece_t *whole, size_t from)
{
    return rest->text == whole->text + from && rest->count == whole->count - from;
}

void claims_pieces(void)
{
    char text[BYTES_MAX];
    piece_t whole;
    piece_t taken = { .text = NULL, .count = 0u };
    draw_text(text, &whole);
    size_t place = 0u;                      // of the first "ab"
    while (place + 1u < whole.count && (text[place] != 'a' || text[place + 1u] != 'b')) { ++place; }
    const bool has_mark = place + 1u < whole.count;
    piece_t rest = whole;
    const bool is_taken = read_until(&rest, "ab", &taken);
    CLAIM("a text is cut at its first mark, and only when it has one", is_taken == has_mark);
    CLAIM("what is taken ends in front of the mark", !is_taken || (taken.text == text && taken.count == place));
    CLAIM("the rest begins behind the mark, or is untouched", is_rest(&rest, &whole, is_taken ? place + 2u : 0u));

    const bool has_front = whole.count >= 2u && text[0] == 'b' && text[1] == '1';
    rest = whole;
    CLAIM("a text begins with another one when all its bytes stand there", read_begins(&rest, "b1") == has_front);
    CLAIM("only what stands in front is skipped", read_skip(&rest, "b1") == has_front);
    CLAIM("the rest begins behind what was skipped, or is untouched", is_rest(&rest, &whole, has_front ? 2u : 0u));
}

void claims_lines(void)
{
    char text[BYTES_MAX];
    piece_t whole;
    piece_t line = { .text = NULL, .count = 0u };
    draw_text(text, &whole);
    size_t count = 0u;                      // of the bytes in front of the first end of a line
    while (count < whole.count && text[count] != '\n') { ++count; }
    const size_t behind = count < whole.count ? count + 1u : count;
    piece_t rest = whole;
    const bool has_line = read_line(&rest, &line);
    CLAIM("there is a line as long as a byte is left", has_line == (whole.count > 0u));
    CLAIM("a line stops in front of its end", !has_line || (line.text == text && line.count == count));
    CLAIM("the rest begins behind the end of the line", is_rest(&rest, &whole, behind));
}

void claims_number(void)
{
    char text[24];
    uint64_t wanted = 0u;
    uint64_t number = 77u;
    const uint32_t digits = any_below(21u);
    const uint32_t digit = any_below(10u);
    for (uint32_t i = 0u; i < 24u; ++i) { text[i] = 'x'; }
    for (uint32_t i = 0u; i < digits; ++i) {
        text[i] = (char)('0' + (int)digit);
        wanted = i < 18u ? wanted * 10u + digit : wanted;
    }
    const piece_t whole = { .text = text, .count = digits + any_below(3u) };       // with something behind it, or not
    piece_t rest = whole;
    const bool is_read = read_number(&rest, &number);
    CLAIM("a number has 1 to 18 digits", is_read == (digits > 0u && digits <= 18u));
    CLAIM("a number is what its digits say, and is left alone otherwise", number == (is_read ? wanted : 77u));
    CLAIM("the rest begins behind the last digit, or is untouched", is_rest(&rest, &whole, is_read ? digits : 0u));
}

void claims_place(void)
{
    static const char *const PATHS[6] = { "src/a.c", "/project/src/a.c", "/usr/a.c", "<built-in>", " src/a.c", "" };
    static const char *const LINES[5] = { ":12", ":4294967295", ":0", ":4294967296", ":x" };
    static const char *const ENDS[4] = { ":5: error", ": error", "", ":y" };
    const uint32_t path_kind = any_below(6u);
    const uint32_t line_kind = any_below(5u);
    const uint32_t end_kind = any_below(4u);
    said_count = 0u;
    put(PATHS[path_kind]);
    put(LINES[line_kind]);
    const size_t behind = said_count + (end_kind == 0u ? 2u : 0u);
    put(ENDS[end_kind]);
    const piece_t whole = { .text = said, .count = said_count };
    piece_t rest = whole;
    piece_t path = { .text = NULL, .count = 0u };
    uint32_t line = 0u;
    const bool is_read = read_place(&rest, &path, &line);
    CLAIM("a place is a line above 0 in a file of the project, and nothing else", is_read == (path_kind < 2u && line_kind < 2u));
    CLAIM("the rest begins behind the place and its column, or is untouched", is_rest(&rest, &whole, is_read ? behind : 0u));
    if (!is_read) { return; }
    CLAIM("a place keeps its line", line == (line_kind == 0u ? 12u : UINT32_MAX));
    CLAIM("a place keeps its path, without the folder of the sandbox", path.count == 7u && memcmp(path.text, "src/a.c", 7u) == 0);
}

void claims_note(void)
{
    char text[FINDING_WORDS + 2u];
    (void)memset(text, 'w', sizeof text);
    const size_t total = FINDINGS_MAX - 2u + any_below(4u);
    findings.count = total < FINDINGS_MAX ? total : FINDINGS_MAX;
    findings.left_out = total - findings.count;
    const uint32_t line = any_u32();
    const size_t path_count = any_below(FINDING_PATH + 2u);
    const size_t word_count = any_below(FINDING_WORDS + 2u);
    const bool has_room = total < FINDINGS_MAX;
    read_note(&findings, text, path_count, line, text, word_count);
    CLAIM("each finding is noted or counted as left out", findings.count + findings.left_out == total + 1u);
    CLAIM("a finding is noted as long as there is room", findings.count == (has_room ? total + 1u : FINDINGS_MAX));
    if (!has_room) { return; }
    const finding_t *noted = &findings.list[total];
    const size_t path_kept = path_count < FINDING_PATH ? path_count : FINDING_PATH - 1u;
    const size_t word_kept = word_count < FINDING_WORDS ? word_count : FINDING_WORDS - 1u;
    CLAIM("a finding keeps its line, whatever it is", noted->line == line);
    CLAIM("a path is kept up to its room, with a zero behind it", noted->path[path_kept] == '\0' && memcmp(noted->path, text, path_kept) == 0);
    CLAIM("words are kept up to their room, with a zero behind them", noted->words[word_kept] == '\0' && memcmp(noted->words, text, word_kept) == 0);
}

void cases_left_out(void)                   // more faults than there is room for
{
    ended_t ended;
    said_count = 0u;
    for (uint32_t i = 0u; i < 30u; ++i) { put("a.c:1: error: x\n"); }
    fill_end(&ended, 1);
    findings.count = FINDINGS_MAX - 10u;
    findings.left_out = 0u;
    CLAIM("faults without room are still a finding", read_compiler(&ended, &findings) == CHECK_FOUND);
    CLAIM("each fault without room is counted", findings.count == FINDINGS_MAX && findings.left_out == 20u);
    CLAIM("a list that is full already changes nothing about that", read_compiler(&ended, &findings) == CHECK_FOUND && findings.left_out == 50u);
    put("collect2: error: ld returned 1 exit status\n");
    fill_end(&ended, 1);
    CLAIM("a tool that failed takes nothing away from earlier findings", read_compiler(&ended, &findings) == CHECK_NO_ANSWER);
    CLAIM("nor does it add any", findings.count == FINDINGS_MAX && findings.left_out == 50u);
}
