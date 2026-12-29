// clang_tidy.c: the rules of clang-tidy that find faults, on the code and its claims as the PC sees them, and on the code as the chip does
#include "drive.h"
#include "options.h"

extern const recipe_t RECIPE_CLANG_TIDY;

// the notes of the skill dev-c hold the reason for each rule that is left out
static const char RULES[] =
    "--config={Checks: '-*,bugprone-*,misc-no-recursion,readability-suspicious-call-argument,-bugprone-easily-swappable-parameters', "
    "WarningsAsErrors: '*', HeaderFilterRegex: '.*', CheckOptions: {bugprone-signed-bitwise.IgnorePositiveIntegerLiterals: true, "
    "bugprone-unused-return-value.CheckedFunctions: '.*', bugprone-unused-return-value.AllowCastToVoid: true}}";

// clang-tidy names each file only when it has two, so a file without a second one stands there twice
static void find_paths(const module_t *module, size_t number, const char *paths[2])
{
    const bool has_claims = number == 0u && module->claims != NULL;
    paths[0] = module->code;
    paths[1] = has_claims ? module->claims : module->code;
}

static write_t write_step(const module_t *module, const char *claims_name, size_t number, const ended_t *last, step_t *step)
{
    (void)claims_name;
    (void)last;
    const char *paths[2];
    const size_t step_count = module->chip == NULL ? 1u : 2u;
    if (number >= step_count) { return WRITE_NO_MORE; }
    find_paths(module, number, paths);
    words_add(&step->words, "/opt/clang-tidy/bin/clang-tidy", "");
    words_add(&step->words, "--quiet", "");
    words_add(&step->words, RULES, "");
    words_add(&step->words, paths[0], "");
    words_add(&step->words, paths[1], "");
    words_add(&step->words, "--", "");
    words_add_all(&step->words, OPTIONS_MEANING);
    if (number == 1u) {
        words_add_all(&step->words, OPTIONS_CHIP_CLANG);
        words_add_all(&step->words, module->chip->processor);
    }
    return WRITE_STEP;
}

static check_state_t read_end(const module_t *module, const char *claims_name, size_t number, const ended_t *ended, findings_t *findings)
{
    (void)claims_name;
    const char *paths[2];
    find_paths(module, number, paths);
    return read_tidy(ended, paths, findings);
}

static const fault_t FAULTS[] = {
    {
        .what = "a byte shifted into the sign bit",
        .code = "#include <stdint.h>\n"
                "uint32_t planted(const uint8_t *bytes);\n"
                "uint32_t planted(const uint8_t *bytes)\n"
                "{\n"
                "    return (uint32_t)((bytes[0] << 24) | (bytes[1] << 16) | (bytes[2] << 8) | bytes[3]);\n"
                "}\n",
        .claims = NULL,
        .chip = NULL,
        .finding = "bugprone-signed-bitwise",
    },
    {
        .what = "whole numbers divided inside a formula of floats",
        .code = "#include <math.h>\n"
                "float planted(float x);\n"
                "float planted(float x) { return powf(x, 2 / 7); }\n",
        .claims = NULL,
        .chip = NULL,
        .finding = "bugprone-integer-division",
    },
    {
        .what = "a loop that counts in floats",
        .code = "int planted(void);\n"
                "int planted(void)\n"
                "{\n"
                "    int count = 0;\n"
                "    for (float t = 0.0f; t != 1.0f && count < 100; t += 0.1f) { ++count; }\n"
                "    return count;\n"
                "}\n",
        .claims = NULL,
        .chip = NULL,
        .finding = "bugprone-float-loop-counter",
    },
    {
        .what = "two arguments of one type that changed places",
        .code = "float law(float wanted, float measured);\n"
                "float law(float wanted, float measured) { return 2.0f * (wanted - measured); }\n"
                "float planted(float wanted, float measured);\n"
                "float planted(float wanted, float measured) { return law(measured, wanted); }\n",
        .claims = NULL,
        .chip = NULL,
        .finding = "readability-suspicious-call-argument",
    },
    {
        .what = "two functions that call each other",
        .code = "int is_even(unsigned n);\n"
                "int is_odd(unsigned n);\n"
                "int is_even(unsigned n) { return n == 0u ? 1 : is_odd(n - 1u); }\n"
                "int is_odd(unsigned n) { return n == 0u ? 0 : is_even(n - 1u); }\n",
        .claims = NULL,
        .chip = NULL,
        .finding = "misc-no-recursion",
    },
    {
        .what = "a macro that lacks parentheses around its parameter",
        .code = "#define DOUBLE(x) (2 * x)\n"
                "int planted(int a, int b);\n"
                "int planted(int a, int b) { return DOUBLE(a + b); }\n",
        .claims = NULL,
        .chip = NULL,
        .finding = "bugprone-macro-parentheses",
    },
    {
        .what = "a macro that counts up twice",
        .code = "#define MAX_OF(a, b) ((a) > (b) ? (a) : (b))\n"
                "int planted(int *count);\n"
                "int planted(int *count) { return MAX_OF((*count)++, 0); }\n",
        .claims = NULL,
        .chip = NULL,
        .finding = "bugprone-macro-repeated-side-effects",
    },
    {
        .what = "a product that gets its 64 bits too late",
        .code = "#include <stdint.h>\n"
                "uint64_t planted(uint32_t rows, uint32_t columns);\n"
                "uint64_t planted(uint32_t rows, uint32_t columns) { return rows * columns; }\n",
        .claims = NULL,
        .chip = NULL,
        .finding = "bugprone-implicit-widening-of-multiplication-result",
    },
    {
        .what = "structs compared together with the bytes between their fields",
        .code = "#include <stdbool.h>\n"
                "#include <stdint.h>\n"
                "#include <string.h>\n"
                "typedef struct { uint8_t kind; uint32_t size; } record_t;\n"
                "bool planted(const record_t *a, const record_t *b);\n"
                "bool planted(const record_t *a, const record_t *b) { return memcmp(a, b, sizeof *a) == 0; }\n",
        .claims = NULL,
        .chip = NULL,
        .finding = "bugprone-suspicious-memory-comparison",
    },
    {
        .what = "a status that nobody looks at",
        .code = "#include <stddef.h>\n"
                "#include <stdint.h>\n"
                "int bus_send(const uint8_t *bytes, int count);\n"
                "int bus_send(const uint8_t *bytes, int count) { return bytes == NULL || count > 8 ? -1 : 0; }\n"
                "void planted(void);\n"
                "void planted(void)\n"
                "{\n"
                "    const uint8_t bytes[2] = { 1, 2 };\n"
                "    bus_send(bytes, 2);\n"
                "}\n",
        .claims = NULL,
        .chip = NULL,
        .finding = "bugprone-unused-return-value",
    },
    {
        .what = "a macro without parentheses that only the chip reads",
        .code = "int planted(int a, int b);\n"
                "#ifdef __arm__\n"
                "#define DOUBLE(x) (2 * x)\n"
                "#else\n"
                "#define DOUBLE(x) (2 * (x))\n"
                "#endif\n"
                "int planted(int a, int b) { return DOUBLE(a + b); }\n",
        .claims = NULL,
        .chip = "cortex-m33",
        .finding = "bugprone-macro-parentheses",
    },
};

const recipe_t RECIPE_CLANG_TIDY = {
    .name = "clang_tidy",
    .needs = NULL,
    .kind = KIND_ANALYZERS,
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
