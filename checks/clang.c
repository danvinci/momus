// clang.c: clang with all its warnings as errors, in the one build that the memory checker, coverage and random input share
// It leaves in /out an object for each place of drive_file, such as 0.o
#include "drive.h"
#include "options.h"

extern const recipe_t RECIPE_CLANG;

static const char *const WARNINGS[] = {
    "-Weverything", "-Werror", "-Wno-nrvo", "-Wno-covered-switch-default", "-Wno-switch-default", "-Wno-padded", "-Wno-thread-safety-negative",
    "-Wno-pre-c11-compat", "-Wno-c99-compat", "-Wno-c++-keyword", "-Wno-declaration-after-statement", "-Wno-unsafe-buffer-usage", NULL,
};
// clang stops after 19 errors by itself, and with -MMD and -MF - it prints the files that it has read
static const char *const SAYS[] = { "-ferror-limit=0", "-fno-caret-diagnostics", "-MMD", "-MF", "-", NULL };
// in C, no compiler reports a field that { .a = 1 } leaves out; as C++, clang does
static const char *const AS_CPP[] = {
    "-x", "c++", "-std=c++20", "-nostdinc++", "-Drestrict=__restrict", "-I/project", "-isystem", "/momus",
    "-Wno-everything", "-Wmissing-field-initializers", "-Wmissing-designated-field-initializers", "-Werror", NULL,
};

typedef enum {
    STEP_FIELDS = 1,                // the code as C++, for fields that were left out
    STEP_CHIP,                      // the code as the chip sees it; this clang makes no code for the chip
    STEP_BUILD,                     // one file for the PC
    STEP_NONE,                      // there are no more
} kind_of_step_t;

static kind_of_step_t find_step(const module_t *module, size_t number, size_t *file)
{
    const size_t fields_count = module->bar == BAR_CRITICAL ? 1u : 0u;
    const size_t chip_count = module->chip == NULL ? 0u : 1u;
    const size_t checks_count = fields_count + chip_count;
    *file = 0u;
    if (number < fields_count) { return STEP_FIELDS; }
    if (number < checks_count) { return STEP_CHIP; }
    *file = number - checks_count;
    return *file < drive_count_files(module) ? STEP_BUILD : STEP_NONE;
}

static void add_check(words_t *words, const module_t *module, kind_of_step_t kind)
{
    if (kind == STEP_FIELDS) {
        words_add_all(words, AS_CPP);
    } else {
        words_add_all(words, OPTIONS_MEANING);
        words_add_all(words, OPTIONS_CHIP_CLANG);
        words_add_all(words, module->chip->processor);
        words_add_all(words, WARNINGS);
    }
    words_add(words, "-fsyntax-only", "");
    words_add(words, "-MT", "");
}

static void add_build(words_t *words, const module_t *module, const char *path)
{
    words_add_all(words, OPTIONS_MEANING);
    words_add_all(words, OPTIONS_SANITIZE);
    words_add(words, DRIVE_PROFILE, "");
    words_add(words, "-fcoverage-mapping", "");
    words_add(words, "-fcoverage-mcdc", "");
    words_add(words, "-fsanitize=fuzzer-no-link", "");
    if (path == module->code || path == module->claims) {
        words_add_all(words, WARNINGS);
    } else {
        words_add(words, "-w", "");                        // it is a module of its own, with a check of its own
    }
    if (path == module->claims) { words_add(words, "-Wno-float-equal", ""); }          // a claim may ask for the very same bits
    words_add(words, "-c", "");
    words_add(words, "-o", "");
}

static write_t write_step(const module_t *module, const char *claims_name, size_t number, const ended_t *last, step_t *step)
{
    (void)claims_name;
    (void)last;
    object_t object;
    size_t file = 0u;
    const kind_of_step_t kind = find_step(module, number, &file);
    if (kind == STEP_NONE) { return WRITE_NO_MORE; }
    const char *path = drive_file(module, file);
    drive_name_object(&object, "/out/", file);
    words_add(&step->words, "/usr/bin/clang", "");
    words_add_all(&step->words, SAYS);
    if (kind == STEP_BUILD) {
        add_build(&step->words, module, path);
    } else {
        add_check(&step->words, module, kind);
    }
    words_add(&step->words, object.path, "");
    words_add(&step->words, path, "");
    return WRITE_STEP;
}

static check_state_t read_end(const module_t *module, const char *claims_name, size_t number, const ended_t *ended, findings_t *findings)
{
    (void)claims_name;
    object_t object;
    size_t file = 0u;
    const kind_of_step_t kind = find_step(module, number, &file);
    const char *path = drive_file(module, file);
    drive_name_object(&object, "/out/", file);
    if (kind == STEP_FIELDS) { return read_fields(ended, object.path, findings); }
    if (ended->code != 0) { return read_compiler(ended, findings); }
    if (!read_rule(ended, object.path, path)) { return CHECK_NO_ANSWER; }
    const file_t *header = drive_find_header(module);      // coverage could not tell a header without functions from one that nothing reads
    const bool is_header_read = path != module->code || header == NULL || read_rule(ended, object.path, header->path);
    return is_header_read ? CHECK_PASSED : CHECK_NO_ANSWER;
}

#define ONE_ERROR "    total += left == right ? 1 : 2;\n"
#define FIVE_ERRORS ONE_ERROR ONE_ERROR ONE_ERROR ONE_ERROR ONE_ERROR

static const fault_t FAULTS[] = {
    {
        .what = "a variable that one branch leaves unset, where the other one sets a constant",
        .code = "int planted(int code);\n"
                "int planted(int code)\n"
                "{\n"
                "    int mode;\n"
                "    if (code > 3) { mode = 5; }\n"
                "    return mode;\n"
                "}\n",
        .claims = NULL,
        .chip = NULL,
        .finding = "sometimes-uninitialized",
    },
    {
        .what = "an index just past the end of an array",
        .code = "static const float GAINS[4] = { 1.0f, 2.0f, 3.0f, 4.0f };\n"
                "float planted(void);\n"
                "float planted(void) { return GAINS[4]; }\n",
        .claims = NULL,
        .chip = NULL,
        .finding = "array-bounds",
    },
    {
        .what = "an atomic count that is read and written in two steps",
        .code = "#include <stdatomic.h>\n"
                "static _Atomic int hits;\n"
                "void planted(void);\n"
                "void planted(void) { hits = hits + 1; }\n",
        .claims = NULL,
        .chip = NULL,
        .finding = "atomic-implicit-seq-cst",
    },
    {
        .what = "any number stored as a mode",
        .code = "typedef enum { OFF, RUN } drive_mode_t;\n"
                "void planted(drive_mode_t *mode, int raw);\n"
                "void planted(drive_mode_t *mode, int raw) { *mode = raw; }\n",
        .claims = NULL,
        .chip = NULL,
        .finding = "implicit-int-enum-cast",
    },
    {
        .what = "two floats compared for the very same bits",
        .code = "#include <stdbool.h>\n"
                "bool planted(float left, float right);\n"
                "bool planted(float left, float right) { return left == right; }\n",
        .claims = NULL,
        .chip = NULL,
        .finding = "float-equal",
    },
    {
        .what = "a lock that an early return keeps",
        .code = "#ifdef __clang__\n"
                "#define SAYS(what) __attribute__((what))\n"
                "#else\n"
                "#define SAYS(what)\n"
                "#endif\n"
                "typedef struct SAYS(capability(\"mutex\")) { int held; } lock_t;\n"
                "static lock_t total_lock;\n"
                "static int total SAYS(guarded_by(total_lock));\n"
                "static void take(lock_t *lock) SAYS(acquire_capability(*lock)) SAYS(no_thread_safety_analysis) { lock->held = 1; }\n"
                "static void give(lock_t *lock) SAYS(release_capability(*lock)) SAYS(no_thread_safety_analysis) { lock->held = 0; }\n"
                "int planted(int number);\n"
                "int planted(int number)\n"
                "{\n"
                "    take(&total_lock);\n"
                "    if (number < 0) { return -1; }\n"
                "    total += number;\n"
                "    give(&total_lock);\n"
                "    return number;\n"
                "}\n",
        .claims = NULL,
        .chip = NULL,
        .finding = "not held on every path",
    },
    {
        .what = "a field that was left out, in C that is no C++",
        .code = "#include <string.h>\n"
                "typedef struct { float kp; float ki; float limit; } gains_t;\n"
                "gains_t planted(const char *text);\n"
                "gains_t planted(const char *text)\n"
                "{\n"
                "    const char *place = memchr(text, 'x', 8u);\n"
                "    return (gains_t){ .kp = place == NULL ? 1.0f : 3.0f, .ki = 2.0f };\n"
                "}\n",
        .claims = NULL,
        .chip = NULL,
        .finding = "missing field 'limit' initializer",
    },
    {
        .what = "a fault behind twenty others",
        .code = "int planted(float left, float right, int code);\n"
                "int planted(float left, float right, int code)\n"
                "{\n"
                "    int total = 0;\n" FIVE_ERRORS FIVE_ERRORS FIVE_ERRORS FIVE_ERRORS
                "    int mode;\n"
                "    if (code > 3) { mode = 5; }\n"
                "    return total + mode;\n"
                "}\n",
        .claims = NULL,
        .chip = NULL,
        .finding = "sometimes-uninitialized",
    },
    {
        .what = "a decision inside another one, which clang leaves out when it counts what the claims reach",
        .code = "#include <stdbool.h>\n"
                "bool planted(bool a, bool b, bool c);\n"
                "static bool is_same(bool left, bool right) { return left == right; }\n"
                "bool planted(bool a, bool b, bool c)\n"
                "{\n"
                "    return a && is_same(b && c, c);\n"
                "}\n",
        .claims = NULL,
        .chip = NULL,
        .finding = "unsupported MC/DC boolean expression",
    },
    {
        .what = "a branch that only the chip compiles",
        .code = "int planted(int code);\n"
                "int planted(int code)\n"
                "{\n"
                "#ifdef __arm__\n"
                "    int mode;\n"
                "    if (code > 3) { mode = 5; }\n"
                "    return mode;\n"
                "#else\n"
                "    return code;\n"
                "#endif\n"
                "}\n",
        .claims = NULL,
        .chip = "cortex-m33",
        .finding = "sometimes-uninitialized",
    },
};

const recipe_t RECIPE_CLANG = {
    .name = "clang",
    .needs = NULL,
    .kind = KIND_COMPILERS,
    .is_slow = false,
    .is_for_each_claims = false,
    .is_for_standard = true,
    .needs_claims = false,
    .needs_chip = false,
    .reads_every_end = false,
    .processors = 1u,
    .write_step = write_step,
    .read_end = read_end,
    .faults = FAULTS,
    .fault_count = sizeof FAULTS / sizeof FAULTS[0],
};
