#include "options.h"

const char *const OPTIONS_MEANING[] = {
    "-std=c17", "-fno-fast-math", "-ffp-contract=off", "-fno-math-errno", "-fno-strict-aliasing", "-I/project", "-isystem", "/momus", NULL,
};

const char *const OPTIONS_SANITIZE[] = {
    "-O1", "-g", "-fsanitize=address,undefined,float-cast-overflow,float-divide-by-zero", "-fno-sanitize-recover=all", "-fstrict-flex-arrays=3", NULL,
};

const char *const OPTIONS_CHIP_GCC[] = { "-mthumb", "-fwrapv", "-ftrivial-auto-var-init=zero", NULL };

const char *const OPTIONS_CHIP_CLANG[] = { "--target=arm-none-eabi", "-fshort-enums", "-isystem", "/opt/arm/arm-none-eabi/include", NULL };

static const char *const CORTEX_M0PLUS[] = { "-mcpu=cortex-m0plus", "-mfloat-abi=soft", NULL };
static const char *const CORTEX_M4[] = { "-mcpu=cortex-m4", "-mfpu=fpv4-sp-d16", "-mfloat-abi=hard", NULL };
static const char *const CORTEX_M7[] = { "-mcpu=cortex-m7", "-mfpu=fpv5-d16", "-mfloat-abi=hard", NULL };
static const char *const CORTEX_M33[] = { "-mcpu=cortex-m33", "-mfpu=fpv5-sp-d16", "-mfloat-abi=hard", NULL };

const chip_t CHIPS[] = {
    { .name = "cortex-m0plus", .processor = CORTEX_M0PLUS, .float_bits = 0u },
    { .name = "cortex-m4", .processor = CORTEX_M4, .float_bits = 32u },
    { .name = "cortex-m7", .processor = CORTEX_M7, .float_bits = 64u },
    { .name = "cortex-m33", .processor = CORTEX_M33, .float_bits = 32u },
};
const size_t CHIP_COUNT = sizeof CHIPS / sizeof CHIPS[0];
