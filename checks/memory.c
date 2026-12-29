// memory.c: the claims with drawn values, under clang's checks of memory and of what C leaves undefined
// The run leaves in /out what it has reached, which coverage reads
#include "drive.h"
#include "options.h"

extern const recipe_t RECIPE_MEMORY;

static write_t write_step(const module_t *module, const char *claims_name, size_t number, const ended_t *last, step_t *step)
{
    (void)claims_name;
    (void)last;
    if (!drive_has_work(module, DRIVE_MEMORY)) { return WRITE_NO_ANSWER; }
    if (number >= 2u) { return WRITE_NO_MORE; }
    if (number == 1u) {
        words_add(&step->words, "/out/program", "");
        return WRITE_STEP;
    }
    words_add(&step->words, "/usr/bin/clang", "");
    words_add_all(&step->words, OPTIONS_MEANING);
    words_add_all(&step->words, OPTIONS_SANITIZE);
    words_add(&step->words, DRIVE_PROFILE, "");
    drive_link(step, module, DRIVE_MEMORY);
    return WRITE_STEP;
}

static check_state_t read_end(const module_t *module, const char *claims_name, size_t number, const ended_t *ended, findings_t *findings)
{
    (void)claims_name;
    return number == 0u ? read_compiler(ended, findings) : drive_read_end(module, DRIVE_MEMORY, ended, findings);
}

// each fault lies on a fixed example, which random input never calls, and leaves every claim true
#define PLANTED_CASE                                                  \
    "#include \"momus.h\"\n"                                          \
    "uint32_t planted(uint32_t number);\n"                            \
    "void cases_planted(void);\n"                                     \
    "void claims_planted(void);\n"                                    \
    "void cases_planted(void) { CLAIM(\"an example\", planted(8u) <= 9u); }\n" \
    "void claims_planted(void) { CLAIM(\"any other\", planted(any_below(8u)) <= 9u); }\n"

static const fault_t FAULTS[] = {
    {
        .what = "a copy of one byte too many",
        .code = "#include <stdint.h>\n"
                "#include <string.h>\n"
                "uint32_t planted(uint32_t number);\n"
                "uint32_t planted(uint32_t number)\n"
                "{\n"
                "    static const uint8_t NUMBERS[9] = { 1u };\n"
                "    uint8_t copy[8];\n"
                "    (void)memcpy(copy, NUMBERS, number + 1u);\n"
                "    return copy[number % 8u];\n"
                "}\n",
        .claims = PLANTED_CASE,
        .chip = NULL,
        .finding = "stack-buffer-overflow",
    },
    {
        .what = "a sum that leaves its type",
        .code = "#include <stdint.h>\n"
                "uint32_t planted(uint32_t number);\n"
                "uint32_t planted(uint32_t number)\n"
                "{\n"
                "    const int32_t sum = INT32_MAX - 7 + (int32_t)number;\n"
                "    return sum == 5 ? 1u : 0u;\n"
                "}\n",
        .claims = PLANTED_CASE,
        .chip = NULL,
        .finding = "signed integer overflow: 2147483640 + 8",
    },
    {
        .what = "memory that is given back on every way but one",
        .code = "#include <stdint.h>\n"
                "#include <stdlib.h>\n"
                "uint32_t planted(uint32_t number);\n"
                "uint32_t planted(uint32_t number)\n"
                "{\n"
                "    uint32_t *volatile place = (uint32_t *)malloc(sizeof(uint32_t));\n"
                "    free(number < 8u ? place : NULL);\n"
                "    place = NULL;\n"
                "    return number;\n"
                "}\n",
        .claims = PLANTED_CASE,
        .chip = NULL,
        .finding = "4 byte(s) leaked in 1 allocation(s)",
    },
};

const recipe_t RECIPE_MEMORY = {
    .name = "memory",
    .needs = "clang",
    .kind = KIND_TESTS,
    .is_slow = false,
    .is_for_each_claims = false,
    .is_for_standard = true,
    .needs_claims = true,
    .needs_chip = false,
    .reads_every_end = false,
    .processors = 1u,
    .write_step = write_step,
    .read_end = read_end,
    .faults = FAULTS,
    .fault_count = sizeof FAULTS / sizeof FAULTS[0],
};
