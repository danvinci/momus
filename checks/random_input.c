// random_input.c: the claims under input that libFuzzer shapes by what each run has reached, with clang's checks of memory
#include "drive.h"
#include "options.h"

extern const recipe_t RECIPE_RANDOM_INPUT;

#define SEED_DIGITS 11u

// FNV-1a over the paths and bytes of the module's files, so that each version of them tries other input
static uint32_t seed_of(const module_t *module)
{
    uint32_t hash = 2166136261u;
    for (size_t i = 0u; i < module->file_count; ++i) {
        const file_t *file = &module->files[i];
        for (const char *letter = file->path; *letter != '\0'; ++letter) { hash = (hash ^ (uint8_t)*letter) * 16777619u; }
        for (size_t place = 0u; place < file->size; ++place) { hash = (hash ^ file->content[place]) * 16777619u; }
    }
    return hash % 1000000000u + 1u;                        // libFuzzer takes the clock when the seed is 0
}

static void add_link(step_t *step, const module_t *module)
{
    words_add(&step->words, "/usr/bin/clang", "");
    words_add_all(&step->words, OPTIONS_MEANING);
    words_add_all(&step->words, OPTIONS_SANITIZE);
    words_add(&step->words, DRIVE_PROFILE, "");            // the objects count what they reach, for coverage
    words_add(&step->words, "-fsanitize=fuzzer", "");
    drive_link(step, module, DRIVE_RANDOM);
}

static write_t write_step(const module_t *module, const char *claims_name, size_t number, const ended_t *last, step_t *step)
{
    static const char *const OPTIONS[] = {
        "-max_len=2000",                                   // in bytes, for the 500 values that drive.c keeps
        "-timeout=0",                                      // this one and the next four turn off what libFuzzer does by the clock
        "-rss_limit_mb=0",
        "-purge_allocator_interval=-1",                    // a purge moves later addresses, and with them the input that follows
        "-reload=0",
        "-report_slow_units=1000000",                      // in seconds
        "-handle_abrt=0",                                  // the memory checker names the place of an abort
        "-error_exitcode=1",
        "-verbosity=0",
        NULL,
    };
    (void)claims_name;
    (void)last;
    char seed[SEED_DIGITS];
    if (!drive_has_work(module, DRIVE_RANDOM)) { return WRITE_NO_ANSWER; }
    if (number >= 2u) { return WRITE_NO_MORE; }
    if (number == 0u) {
        add_link(step, module);
        return WRITE_STEP;
    }
    (void)snprintf(seed, sizeof seed, "%" PRIu32, seed_of(module));
    words_add(&step->words, "/usr/bin/setarch", "");
    words_add(&step->words, "-R", "");                     // libFuzzer learns from addresses too, so they have to stay the same
    words_add(&step->words, "/out/program", "");
    words_add(&step->words, "-seed=", seed);
    words_add(&step->words, "-runs=", DRIVE_TEXT(DRIVE_RUNS));
    words_add_all(&step->words, OPTIONS);
    return WRITE_STEP;
}

static check_state_t read_end(const module_t *module, const char *claims_name, size_t number, const ended_t *ended, findings_t *findings)
{
    (void)claims_name;
    return number == 0u ? read_compiler(ended, findings) : drive_read_end(module, DRIVE_RANDOM, ended, findings);
}

#define PLANTED_CLAIMS                                                \
    "#include \"momus.h\"\n"                                          \
    "uint32_t planted(uint32_t number);\n"                            \
    "void claims_planted(void);\n"                                    \
    "void claims_planted(void)\n"                                     \
    "{\n"                                                             \
    "    const uint32_t number = any_u32();\n"                        \
    "    CLAIM(\"no number gives more than 1\", planted(number) <= 1u);\n" \
    "}\n"

static const fault_t FAULTS[] = {
    {
        .what = "a claim that one number in four billion breaks, without a branch that coverage could miss",
        .code = "#include <stdint.h>\n"
                "uint32_t planted(uint32_t number);\n"
                "uint32_t planted(uint32_t number) { return 2u * (uint32_t)(number == 1589831585u); }\n",
        .claims = PLANTED_CLAIMS,
        .chip = NULL,
        .finding = "values 1 to 1: 1589831585",
    },
    {
        .what = "an index that one number in four billion carries past the end",
        .code = "#include <stdint.h>\n"
                "uint32_t planted(uint32_t number);\n"
                "uint32_t planted(uint32_t number)\n"
                "{\n"
                "    static const uint8_t NUMBERS[2] = { 1u, 0u };\n"
                "    const uint32_t place = (uint32_t)(number == 1589831585u);\n"
                "    return NUMBERS[place + place];\n"
                "}\n",
        .claims = PLANTED_CLAIMS,
        .chip = NULL,
        .finding = "index 2 out of bounds",
    },
};

const recipe_t RECIPE_RANDOM_INPUT = {
    .name = "random_input",
    .needs = "clang",
    .kind = KIND_TESTS,
    .is_slow = true,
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
