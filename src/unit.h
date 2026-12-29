// unit.h: the modules of one unit: the code, the claims and every file that these read, as gcc and nm tell them
//
// For each .c file the caller runs gcc -MM, then gcc -O0 -c and nm -P on the object, from the project's folder and with the options of the unit's chip
// For a claims file gcc -c also takes -fkeep-static-functions -fkeep-inline-functions -Dinline=, or it leaves out functions that nobody calls
// Each .c file in the unit's folder has to be read, and one outside of it when the unit needs it, because a file that was not read defines nothing
#pragma once
#include "recipe.h"

#define UNIT_FILES_MAX 512u
#define UNIT_SYMBOLS_MAX 8192u
#define UNIT_TEXT_BYTES 262144u
#define UNIT_NAMES_MAX 128u

typedef struct {
    const char *folder;                                 // such as src, with the folders inside it; empty for the whole project
    bar_t bar;                                          // critical or standard
    const chip_t *chip;                                 // NULL when the code runs on a PC
} unit_spec_t;

typedef struct {
    const char *path;                                   // the file or the folder that is refused
    const char *name;                                   // the name or the path that it is about, or NULL; it stays until the next text is read
    const char *why;                                    // what is wrong, in words
} unit_error_t;

typedef struct {
    const char *name;                                   // as C spells it
    size_t source;                                      // the place in files of the .c file whose object holds it
    size_t definer;                                     // the place of the code that defines a needed name, filled by unit_join
    bool is_needed;                                     // the object needs it from another one, and otherwise defines it for all
} symbol_t;

typedef struct {
    const file_t *files;                                // every file of the project, sorted by path
    size_t file_count;                                  // how many files
    bool reads[UNIT_FILES_MAX][UNIT_FILES_MAX];         // whether the first file reads the second one; true for itself once all of its rule is read
    bool has_names[UNIT_FILES_MAX];                     // whether the names in its object are read
    symbol_t symbols[UNIT_SYMBOLS_MAX];                 // the names of all objects, but no local ones
    size_t symbol_count;                                // how many symbols
    char text[UNIT_TEXT_BYTES];                         // the letters of the names, each name with a zero behind it
    size_t text_count;                                  // how many bytes of text are taken
} unit_t;

typedef struct {
    module_t module;                                    // points into the rest, so this struct stays where it is
    file_t files[UNIT_FILES_MAX];                       // what module.files points to
    const char *others[UNIT_FILES_MAX + 1u];            // what module.others points to
    const char *claims_names[UNIT_NAMES_MAX + 1u];      // what module.claims_names points to
    const char *cases_names[UNIT_NAMES_MAX + 1u];       // what module.cases_names points to
} unit_module_t;

// begins with nothing read; false when the files are too many or not sorted
__attribute__((warn_unused_result)) bool unit_begin(unit_t *unit, const file_t *files, size_t file_count, unit_error_t *error);

// takes the rule of gcc -MM for the .c file at that place; false when the rule is cut, of another form or about another file
__attribute__((warn_unused_result)) bool unit_read_files(unit_t *unit, size_t source, const ended_t *ended, unit_error_t *error);

// takes the lines of nm -P for the object of the same file, once its rule is read; false when a line is cut or of another form
__attribute__((warn_unused_result)) bool unit_read_names(unit_t *unit, size_t source, const ended_t *ended, unit_error_t *error);

// fills one place of modules for each .c file of the unit that holds no claims, in the order of files; false when anything is missing or in doubt
__attribute__((warn_unused_result)) bool unit_join(unit_t *unit, const unit_spec_t *spec, unit_module_t *modules, size_t room, size_t *count, unit_error_t *error);
