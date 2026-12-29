// gcc.c: gcc with its warnings as errors, on the code and its claims
#include "options.h"
#include "read.h"

extern const recipe_t RECIPE_GCC;

static const char *const WARNINGS[] = {
    "-Wall", "-Wextra", "-Wpedantic", "-Werror", "-Wconversion", "-Wsign-conversion", "-Wdouble-promotion", "-Wformat=2", "-Wformat-signedness",
    "-Wnull-dereference", "-Wcast-align=strict", "-Wcast-qual", "-Wwrite-strings", "-Wlogical-op", "-Wduplicated-cond", "-Wduplicated-branches",
    "-Wshadow", "-Wundef", "-Wvla", "-Wdate-time", "-Wbidi-chars=any", "-Warith-conversion", "-Wswitch-enum", "-Wstrict-prototypes",
    "-Wmissing-prototypes", "-Wmissing-variable-declarations", NULL,
};

static write_t write_step(const module_t *module, const char *claims_name, size_t number, const ended_t *last, step_t *step)
{
    (void)claims_name;
    (void)last;
    const char *const files[2] = { module->code, module->claims };
    if (number >= 2u || files[number] == NULL) { return WRITE_NO_MORE; }
    words_add(&step->words, "/usr/bin/gcc", "");
    words_add_all(&step->words, OPTIONS_MEANING);
    words_add_all(&step->words, WARNINGS);
    words_add(&step->words, "-O2", "");
    words_add(&step->words, "-c", "");
    words_add(&step->words, files[number], "");
    words_add(&step->words, "-o", "");
    words_add(&step->words, "/out/unused.o", "");
    return WRITE_STEP;
}

static check_state_t read_end(const module_t *module, const char *claims_name, size_t number, const ended_t *ended, findings_t *findings)
{
    (void)module;
    (void)claims_name;
    (void)number;
    return read_compiler(ended, findings);
}

static const fault_t FAULTS[] = {
    {
        .what = "a number that loses its upper bits",
        .code = "#include <stdint.h>\n"
                "uint8_t planted(uint32_t number);\n"
                "uint8_t planted(uint32_t number) { return number; }\n",
        .claims = NULL,
        .finding = "may change value",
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
