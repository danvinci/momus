// cppcheck.c: Cppcheck on the code, for all choices of #ifdef that it can think of; it does not read the claims
#include "options.h"
#include "read.h"

extern const recipe_t RECIPE_CPPCHECK;

static const char *const OPTIONS[] = {
    "--std=c17", "--error-exitcode=1", "-I/project", "-I/momus",
    "--enable=warning,portability,information,missingInclude",     // information tells what it leaves out and how many checkers ran
    "--force",                                                     // more than 12 choices of #ifdef
    "--check-level=exhaustive",                                    // functions with many branches too
    "--suppress=missingIncludeSystem", "--suppress=unmatchedSuppression",
    "--template={file}:{line}:{column}: {severity}: {message} [{id}]", NULL,
};

static write_t write_step(const module_t *module, const char *claims_name, size_t number, const ended_t *last, step_t *step)
{
    (void)claims_name;
    (void)last;
    if (number > 0u) { return WRITE_NO_MORE; }
    words_add(&step->words, "/opt/cppcheck/bin/cppcheck", "");
    words_add_all(&step->words, OPTIONS);
    if (module->chip != NULL) { words_add(&step->words, "--platform=unix32", ""); }
    words_add(&step->words, module->code, "");
    return WRITE_STEP;
}

static check_state_t read_end(const module_t *module, const char *claims_name, size_t number, const ended_t *ended, findings_t *findings)
{
    (void)claims_name;
    (void)number;
    return read_cppcheck(ended, module->code, findings);
}

#define CHOICE(name) "#ifdef " name "\n    if (values == NULL) { return 1; }\n#endif\n"
#define SEVEN_CHOICES(name) CHOICE(name "1") CHOICE(name "2") CHOICE(name "3") CHOICE(name "4") CHOICE(name "5") CHOICE(name "6") CHOICE(name "7")

#define BRANCH(number) "    if (a == " number ") { sum += " number "; }\n"
#define FOUR_BRANCHES(ten) BRANCH(ten "1") BRANCH(ten "2") BRANCH(ten "3") BRANCH(ten "4")

static const fault_t FAULTS[] = {
    {
        .what = "a pointer that is read before it is compared with null",
        .code = "#include <stddef.h>\n"
                "int planted(const int *values);\n"
                "int planted(const int *values)\n"
                "{\n"
                "    const int value = values[0];\n"
                "    if (values == NULL) { return 0; }\n"
                "    return value;\n"
                "}\n",
        .claims = NULL,
        .chip = NULL,
        .finding = "nullPointerRedundantCheck",
    },
    {
        .what = "a field that never gets a value",
        .code = "typedef struct { float kp; float ki; } gains_t;\n"
                "gains_t planted(float kp);\n"
                "gains_t planted(float kp)\n"
                "{\n"
                "    gains_t gains;\n"
                "    gains.kp = kp;\n"
                "    return gains;\n"
                "}\n",
        .claims = NULL,
        .chip = NULL,
        .finding = "uninitvar",
    },
    {
        .what = "a fault behind the last of 15 choices of #ifdef, none of which any build takes",
        .code = "#include <stddef.h>\n"
                "int planted(const int *values);\n"
                "int planted(const int *values)\n"
                "{\n" SEVEN_CHOICES("A") SEVEN_CHOICES("B")
                "#ifdef C1\n"
                "    const int value = values[0];\n"
                "    if (values == NULL) { return value; }\n"
                "#endif\n"
                "    return values == NULL ? 0 : values[0];\n"
                "}\n",
        .claims = NULL,
        .chip = NULL,
        .finding = "nullPointerRedundantCheck",
    },
    {
        .what = "an index that one of 13 branches sets too high",
        .code = "int planted(int a, int b);\n"
                "int planted(int a, int b)\n"
                "{\n"
                "    static const int NUMBERS[4] = { 1, 2, 3, 4 };\n"
                "    int sum = b;\n"
                "    int place = 0;\n"
                "    if (a > 90) { place = 4; }\n" FOUR_BRANCHES("1") FOUR_BRANCHES("2") FOUR_BRANCHES("3")
                "    return NUMBERS[place] + sum;\n"
                "}\n",
        .claims = NULL,
        .chip = NULL,
        .finding = "arrayIndexOutOfBounds",
    },
};

const recipe_t RECIPE_CPPCHECK = {
    .name = "cppcheck",
    .needs = NULL,
    .kind = KIND_ANALYZERS,
    .is_slow = false,
    .is_for_each_claims = false,
    .is_for_standard = false,
    .needs_claims = false,
    .needs_chip = false,
    .reads_every_end = false,
    .processors = 1u,
    .write_step = write_step,
    .read_end = read_end,
    .faults = FAULTS,
    .fault_count = sizeof FAULTS / sizeof FAULTS[0],
};
