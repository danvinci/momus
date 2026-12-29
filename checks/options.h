// options.h: the words that more than one check gives to its tools; NULL ends each list
#pragma once
#include "src/recipe.h"

extern const char *const OPTIONS_MEANING[];         // what C the code is, the same for every compiler and in every check
extern const char *const OPTIONS_SANITIZE[];        // clang's checks of memory and of what C leaves undefined
extern const char *const OPTIONS_CHIP_GCC[];        // for every chip, beside the words that name the processor
extern const char *const OPTIONS_CHIP_CLANG[];

extern const chip_t CHIPS[];                        // the chips that Momus knows
extern const size_t CHIP_COUNT;
