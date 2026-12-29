// tests.c: the claims with drawn values, on the objects that gcc has optimized
#include "drive.h"
#include "options.h"

extern const recipe_t RECIPE_TESTS;

static write_t write_step(const module_t *module, const char *claims_name, size_t number, const ended_t *last, step_t *step)
{
    (void)claims_name;
    (void)last;
    if (!drive_has_work(module, DRIVE_TEST)) { return WRITE_NO_ANSWER; }
    if (number >= 2u) { return WRITE_NO_MORE; }
    if (number == 1u) {
        words_add(&step->words, "/out/program", "");
        return WRITE_STEP;
    }
    words_add(&step->words, "/usr/bin/gcc", "");
    words_add(&step->words, "-B/usr/bin/", "");            // gcc looks for the linker through PATH, and a step has none
    words_add_all(&step->words, OPTIONS_MEANING);
    words_add(&step->words, "-O2", "");
    drive_link(step, module, DRIVE_TEST);
    return WRITE_STEP;
}

static check_state_t read_end(const module_t *module, const char *claims_name, size_t number, const ended_t *ended, findings_t *findings)
{
    (void)claims_name;
    return number == 0u ? read_compiler(ended, findings) : drive_read_end(module, DRIVE_TEST, ended, findings);
}

static const fault_t FAULTS[] = {
    {
        .what = "two calls in one argument list, which gcc runs from the right and clang from the left",
        .code = "#include <stdint.h>\n"
                "uint32_t planted(uint32_t bytes);\n"
                "static uint32_t take(uint32_t *bytes)\n"
                "{\n"
                "    const uint32_t byte = *bytes & 0xFFu;\n"
                "    *bytes >>= 8;\n"
                "    return byte;\n"
                "}\n"
                "static uint32_t join(uint32_t low, uint32_t high) { return low | (high << 8); }\n"
                "uint32_t planted(uint32_t bytes)\n"
                "{\n"
                "    uint32_t left = bytes;\n"
                "    return join(take(&left), take(&left));\n"
                "}\n",
        .claims = "#include \"momus.h\"\n"
                  "uint32_t planted(uint32_t bytes);\n"
                  "void claims_planted(void);\n"
                  "void claims_planted(void)\n"
                  "{\n"
                  "    const uint32_t bytes = any_u32();\n"
                  "    CLAIM(\"the first byte is the low one\", planted(bytes) == (bytes & 0xFFFFu));\n"
                  "}\n",
        .chip = NULL,
        .finding = "the first byte is the low one: planted(bytes) == (bytes & 0xFFFFu)",
    },
    {
        .what = "a claim that one draw in about sixty thousand breaks, without a branch that coverage could miss",
        .code = "#include <stdint.h>\n"
                "uint32_t planted(uint32_t number);\n"
                "uint32_t planted(uint32_t number) { return (uint32_t)((number >> 8) % 60000u != 59999u); }\n",
        .claims = "#include \"momus.h\"\n"
                  "uint32_t planted(uint32_t number);\n"
                  "void claims_planted(void);\n"
                  "void claims_planted(void)\n"
                  "{\n"
                  "    const uint32_t number = any_u32();\n"
                  "    CLAIM(\"every number gives 1\", planted(number) == 1u);\n"
                  "}\n",
        .chip = NULL,
        .finding = "every number gives 1",
    },
};

const recipe_t RECIPE_TESTS = {
    .name = "tests",
    .needs = "gcc",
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
