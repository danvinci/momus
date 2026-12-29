// gcc.c: gcc with its warnings as errors, for the PC and for the chip; it says what each file reads and which names its object holds
// It leaves in /out an object for each place of drive_file: 0.o for the PC, and for the chip chip0.o with its calls and stack frames in chip0.ci
#include "drive.h"
#include "options.h"

extern const recipe_t RECIPE_GCC;

static const char *const WARNINGS[] = {
    "-Wall", "-Wextra", "-Wpedantic", "-Werror", "-Wconversion", "-Wsign-conversion", "-Wdouble-promotion", "-Wformat=2", "-Wformat-signedness",
    "-Wnull-dereference", "-Wcast-align=strict", "-Wcast-qual", "-Wwrite-strings", "-Wlogical-op", "-Wduplicated-cond", "-Wduplicated-branches",
    "-Wshadow", "-Wundef", "-Wvla", "-Wdate-time", "-Wbidi-chars=any", "-Warith-conversion", "-Wswitch-enum", "-Wstrict-prototypes",
    "-Wmissing-prototypes", "-Wmissing-variable-declarations", NULL,
};
// -MMD with -MF - prints the files that were read, which is how a pass shows that gcc has looked
static const char *const BUILD[] = { "-O2", "-fdiagnostics-plain-output", "-MMD", "-MF", "-", "-c", NULL };

typedef enum {
    STEP_PC = 1,                    // one file for the PC
    STEP_CHIP,                      // one file for the chip, where the claims stay out
    STEP_NAMES,                     // the names in all objects for the PC
    STEP_NONE,                      // there are no more
} kind_of_step_t;

static kind_of_step_t find_step(const module_t *module, size_t number, size_t *file)
{
    const size_t file_count = drive_count_files(module);
    const size_t claims_count = module->claims == NULL ? 0u : 1u;
    const size_t chip_count = module->chip == NULL ? 0u : file_count - claims_count;
    *file = number < file_count ? number : number - file_count;
    if (number < file_count) { return STEP_PC; }
    if (*file < chip_count) { return STEP_CHIP; }
    return *file == chip_count ? STEP_NAMES : STEP_NONE;
}

static void add_warnings(words_t *words, const module_t *module, bool is_for_chip, bool is_other)
{
    if (is_other) {                 // it is a module of its own, with a check of its own
        words_add(words, "-w", "");
        return;
    }
    words_add_all(words, WARNINGS);
    if (!is_for_chip) { return; }
    words_add(words, "-Wstack-usage=256", "");
    if (module->chip->float_bits == 32u) { words_add(words, "-Wunsuffixed-float-constants", ""); }
}

static void add_chip(words_t *words, const chip_t *chip)
{
    words_add_all(words, OPTIONS_CHIP_GCC);
    words_add_all(words, chip->processor);
    words_add(words, "-g", "");
    words_add(words, "-fcallgraph-info=su", "");
}

static write_t write_step(const module_t *module, const char *claims_name, size_t number, const ended_t *last, step_t *step)
{
    (void)claims_name;
    (void)last;
    words_t *words = &step->words;
    object_t object;
    size_t file = 0u;
    const kind_of_step_t kind = find_step(module, number, &file);
    if (kind == STEP_NONE) { return WRITE_NO_MORE; }
    if (kind == STEP_NAMES) {
        words_add(words, "/usr/bin/nm", "");
        words_add(words, "-P", "");
        for (size_t i = 0u; drive_file(module, i) != NULL; ++i) {
            drive_name_object(&object, "/out/", i);
            words_add(words, object.path, "");
        }
        return WRITE_STEP;
    }
    const char *path = drive_file(module, file);
    const bool is_for_chip = kind == STEP_CHIP;
    const bool is_other = path != module->code && path != module->claims;
    words_add(words, is_for_chip ? "/opt/arm/bin/arm-none-eabi-gcc" : "/usr/bin/gcc", "");
    words_add_all(words, OPTIONS_MEANING);
    if (is_for_chip) { add_chip(words, module->chip); }
    add_warnings(words, module, is_for_chip, is_other);
    words_add_all(words, BUILD);
    words_add(words, path, "");
    words_add(words, "-o", "");
    drive_name_object(&object, is_for_chip ? "/out/chip" : "/out/", file);
    words_add(words, object.path, "");
    return WRITE_STEP;
}

static bool is_in(const piece_t *name, const char *const *list)
{
    for (size_t i = 0u; list[i] != NULL; ++i) {
        if (name->count == strlen(list[i]) && read_begins(name, list[i])) { return true; }
    }
    return false;
}

static size_t count_names(const char *const *list)
{
    size_t count = 0u;
    while (list[count] != NULL) { ++count; }
    return count;
}

// "claims_next T 5c0 6de": the claims that the objects define have to be those of the module's lists, or a claim would never run
static check_state_t read_names(const module_t *module, const ended_t *ended)
{
    piece_t rest = { .text = ended->said, .count = ended->said_count };
    piece_t line;
    piece_t name;
    piece_t before;
    size_t headings = 0u;           // nm writes one above each object, but none above a lone one
    size_t names = 0u;
    size_t found = 0u;
    const size_t wanted = count_names(module->claims_names) + count_names(module->cases_names);
    const size_t file_count = drive_count_files(module);
    if (ended->code != 0) { return CHECK_NO_ANSWER; }
    while (read_line(&rest, &line)) {
        if (read_begins(&line, "/out/")) {
            ++headings;
            continue;
        }
        if (!read_until(&line, " ", &name)) { return CHECK_NO_ANSWER; }
        ++names;
        piece_t part = name;
        if (read_until(&part, ".", &before)) { continue; }                     // such as claims_next.cold, which gcc has split off
        if (!read_begins(&name, "claims_") && !read_begins(&name, "cases_")) { continue; }
        const bool is_listed = is_in(&name, module->claims_names) || is_in(&name, module->cases_names);
        if (!is_listed || !read_begins(&line, "T ")) { return CHECK_NO_ANSWER; }
        ++found;
    }
    const bool has_all = names > 0u && headings == (file_count > 1u ? file_count : 0u);
    return has_all && found == wanted ? CHECK_PASSED : CHECK_NO_ANSWER;
}

static check_state_t read_end(const module_t *module, const char *claims_name, size_t number, const ended_t *ended, findings_t *findings)
{
    (void)claims_name;
    object_t object;
    size_t file = 0u;
    const kind_of_step_t kind = find_step(module, number, &file);
    if (kind == STEP_NAMES) { return read_names(module, ended); }
    if (ended->code != 0) { return read_compiler(ended, findings); }
    drive_name_object(&object, kind == STEP_CHIP ? "/out/chip" : "/out/", file);
    return read_rule(ended, object.path, drive_file(module, file)) ? CHECK_PASSED : CHECK_NO_ANSWER;
}

static const fault_t FAULTS[] = {
    {
        .what = "a number that loses its upper bits",
        .code = "#include <stdint.h>\n"
                "uint8_t planted(uint32_t number);\n"
                "uint8_t planted(uint32_t number) { return number; }\n",
        .claims = NULL,
        .chip = NULL,
        .finding = "may change value",
    },
    {
        .what = "a pointer to an array that is gone once the function returns",
        .code = "#include <stdio.h>\n"
                "const char *planted(int number);\n"
                "const char *planted(int number)\n"
                "{\n"
                "    char text[8];\n"
                "    const int written = snprintf(text, sizeof text, \"%d\", number % 100);\n"
                "    const char *start = written > 0 ? text : text + 1;\n"
                "    return start;\n"
                "}\n",
        .claims = NULL,
        .chip = NULL,
        .finding = "return-local-addr",
    },
    {
        .what = "a null pointer that is read on one way",
        .code = "#include <stddef.h>\n"
                "static const int VALUES[2] = { 1, 2 };\n"
                "static const int *find(int key) { return key == 1 ? VALUES : NULL; }\n"
                "int planted(int key);\n"
                "int planted(int key) { return *find(key); }\n",
        .claims = NULL,
        .chip = NULL,
        .finding = "null-dereference",
    },
    {
        .what = "a fixed text behind a pointer that may write",
        .code = "char *planted(void);\n"
                "char *planted(void) { return \"abc\"; }\n",
        .claims = NULL,
        .chip = NULL,
        .finding = "discarded-qualifiers",
    },
    {
        .what = "a character that turns the direction of the text, so that a reader sees other code",
        .code = "int planted(void);\n"
                "int planted(void) { return 1; } /* \xE2\x80\xAE */\n",
        .claims = NULL,
        .chip = NULL,
        .finding = "bidi-chars",
    },
    {
        .what = "a length that fits on the PC and not in the 32 bits of the chip",
        .code = "#include <stddef.h>\n"
                "#include <stdint.h>\n"
                "size_t planted(uint64_t bytes);\n"
                "size_t planted(uint64_t bytes) { return bytes; }\n",
        .claims = NULL,
        .chip = "cortex-m33",
        .finding = "may change value",
    },
    {
        .what = "a stack frame that is too large for the chip",
        .code = "#include <stdint.h>\n"
                "uint32_t planted(uint32_t place);\n"
                "uint32_t planted(uint32_t place)\n"
                "{\n"
                "    volatile uint32_t numbers[80];\n"
                "    for (uint32_t i = 0u; i < 80u; ++i) { numbers[i] = i; }\n"
                "    return numbers[place % 80u];\n"
                "}\n",
        .claims = NULL,
        .chip = "cortex-m33",
        .finding = "stack usage is",
    },
    {
        .what = "a constant in 64 bits, on a chip that computes floats in 32",
        .code = "float planted(void);\n"
                "float planted(void) { return 0.5; }\n",
        .claims = NULL,
        .chip = "cortex-m33",
        .finding = "unsuffixed-float-constants",
    },
};

const recipe_t RECIPE_GCC = {
    .name = "gcc",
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
