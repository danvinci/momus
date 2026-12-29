#include "unit.h"
#include <string.h>

#define PROJECT "/project/"                    // where a step finds the project
#define MOMUS_HEADER "/momus/momus.h"          // the one file that Momus itself brings along
#define CLAIMS_END "_claims.c"

enum { NO_FILE = UNIT_FILES_MAX, TWO_FILES };  // two places that no file has

typedef struct {
    unit_t *unit;                              // takes the words behind the last name in its text
    const char *path;                          // the file that the program was asked about
    const ended_t *ended;                      // how the program ended, and what it said
    size_t place;                              // the first byte that is not read yet
    unit_error_t *error;                       // what was wrong
} reader_t;

static bool refuse(unit_error_t *error, const char *path, const char *name, const char *why)
{
    *error = (unit_error_t){ .path = path, .name = name, .why = why };
    return false;
}

static bool has_begin(const char *text, const char *begin) { return strncmp(text, begin, strlen(begin)) == 0; }

static bool has_end(const char *text, const char *end)
{
    const size_t length = strlen(text);
    const size_t end_length = strlen(end);
    return length >= end_length && strcmp(&text[length - end_length], end) == 0;
}

static bool is_claims_of(const char *claims, const char *code)
{
    const size_t stem = strlen(code) - strlen(".c");
    return strncmp(claims, code, stem) == 0 && strcmp(&claims[stem], CLAIMS_END) == 0;
}

static bool is_in_folder(const char *path, const char *folder)
{
    return folder[0] == '\0' || (has_begin(path, folder) && path[strlen(folder)] == '/');
}

static bool is_claims_name(const char *name) { return has_begin(name, "claims_") || has_begin(name, "cases_"); }

static bool has_answer(const ended_t *ended) { return ended->has_exited && ended->code == 0 && ended->said_count > 0u; }

static bool is_in_word(char letter) { return letter > ' ' && letter <= '~' && letter != '\\'; }

// copies the next word behind the last name, where the one after it will overwrite it, or returns NULL
static char *take_word(reader_t *reader)
{
    const ended_t *ended = reader->ended;
    const size_t room = UNIT_TEXT_BYTES - reader->unit->text_count;
    char *word = &reader->unit->text[reader->unit->text_count];
    size_t length = 0u;
    while (reader->place < ended->said_count && is_in_word(ended->said[reader->place])) {
        if (length < room) { word[length] = ended->said[reader->place]; }
        ++length;
        ++reader->place;
    }
    if (length == 0u || length >= room) {
        (void)refuse(reader->error, reader->path, NULL, length == 0u ? "its list is cut or of another form" : "the names of all files are more than fit");
        return NULL;
    }
    word[length] = '\0';
    return word;
}

// a rule goes on behind a backslash at the end of a line, and is over at the first end of a line without one
static bool is_rule_over(reader_t *reader)
{
    const char *said = reader->ended->said;
    const size_t count = reader->ended->said_count;
    while (reader->place < count) {
        const bool is_blank = said[reader->place] == ' ';
        const bool goes_on = count - reader->place > 1u && memcmp(&said[reader->place], "\\\n", 2u) == 0;
        if (!is_blank && !goes_on) { break; }
        reader->place += goes_on ? 2u : 1u;
    }
    return count - reader->place == 1u && said[reader->place] == '\n';
}

// turns a path of gcc into one from the project's folder, without . and .. in it; false when it leads out of the project
static bool make_plain(char *path)
{
    const bool is_whole = has_begin(path, PROJECT);
    if (path[0] == '/' && !is_whole) { return false; }
    size_t from = is_whole ? strlen(PROJECT) : 0u;
    size_t end = 0u;                           // of the part that is plain already
    while (path[from] != '\0') {
        const size_t length = strcspn(&path[from], "/");
        const bool is_here = length == 0u || (length == 1u && path[from] == '.');
        const bool is_up = length == 2u && path[from] == '.' && path[from + 1u] == '.';
        if (is_up && end == 0u) { return false; }
        if (is_up) {
            do { --end; } while (end > 0u && path[end] != '/');
        } else if (!is_here) {
            if (end > 0u) {
                path[end] = '/';
                ++end;
            }
            (void)memmove(&path[end], &path[from], length);
            end += length;
        }
        from += length;
        if (path[from] == '/') { ++from; }
    }
    path[end] = '\0';
    return true;
}

static size_t find_file(const unit_t *unit, const char *path)
{
    for (size_t file = 0u; file < unit->file_count; ++file) {
        if (strcmp(unit->files[file].path, path) == 0) { return file; }
    }
    return NO_FILE;
}

bool unit_begin(unit_t *unit, const file_t *files, size_t file_count, unit_error_t *error)
{
    if (file_count > UNIT_FILES_MAX) { return refuse(error, "", NULL, "the project has more files than fit"); }
    for (size_t source = 0u; source < file_count; ++source) {
        if (source > 0u && strcmp(files[source - 1u].path, files[source].path) >= 0) { return refuse(error, files[source].path, NULL, "the files are not sorted by path"); }
        for (size_t file = 0u; file < file_count; ++file) { unit->reads[source][file] = false; }
        unit->has_names[source] = false;
    }
    unit->files = files;
    unit->file_count = file_count;
    unit->symbol_count = 0u;
    unit->text_count = 0u;
    return true;
}

bool unit_read_files(unit_t *unit, size_t source, const ended_t *ended, unit_error_t *error)
{
    reader_t reader = { .unit = unit, .path = unit->files[source].path, .ended = ended, .place = 0u, .error = error };
    if (!has_answer(ended)) { return refuse(error, reader.path, NULL, "gcc did not list what it reads"); }
    size_t words = 0u;
    for (; !is_rule_over(&reader); ++words) {
        char *word = take_word(&reader);
        if (word == NULL) { return false; }
        if (words == 0u && !has_end(word, ":")) { return refuse(error, reader.path, word, "this is no rule of gcc -MM"); }
        if (words == 0u || (words > 1u && strcmp(word, MOMUS_HEADER) == 0)) { continue; }
        const size_t file = make_plain(word) ? find_file(unit, word) : NO_FILE;
        if (words == 1u && file != source) { return refuse(error, reader.path, word, "this rule is about another file"); }
        if (file == NO_FILE) { return refuse(error, reader.path, word, "it reads a file that is not in the project"); }
        if (file != source) { unit->reads[source][file] = true; }
    }
    if (words < 2u) { return refuse(error, reader.path, NULL, "the rule names no file"); }
    unit->reads[source][source] = true;
    return true;
}

static bool is_need(char kind) { return kind == 'U' || kind == 'w' || kind == 'v'; }

// reads the line behind a name: a letter for the kind, and for a definition its value and size; returns the letter, or a zero for another form
static char take_kind(reader_t *reader)
{
    const char *rest = &reader->ended->said[reader->place];
    const size_t count = reader->ended->said_count - reader->place;
    if (count < 4u || rest[0] != ' ' || rest[2] != ' ' || is_need(rest[1]) != (rest[3] == ' ')) { return '\0'; }
    size_t length = 3u;
    while (length < count && rest[length] != '\0' && strchr(" 0123456789abcdef", rest[length]) != NULL) { ++length; }
    if (length == 3u || length == count || rest[length] != '\n') { return '\0'; }
    reader->place += length + 1u;
    return rest[1];
}

static bool take_line(reader_t *reader, size_t source)
{
    unit_t *unit = reader->unit;
    const char *name = take_word(reader);
    if (name == NULL) { return false; }
    const char kind = take_kind(reader);
    const bool is_local = kind == 't' || kind == 'd' || kind == 'b' || kind == 'r';
    if (kind == '\0' || strchr("TDBRCWVtdbrUwv", kind) == NULL) { return refuse(reader->error, reader->path, name, "the line for this name is cut or of another form"); }
    if (!is_need(kind) && is_claims_name(name) && (kind != 'T' || !has_end(reader->path, CLAIMS_END))) {
        return refuse(reader->error, reader->path, name, "only a global function of a claims file may be called claims_ or cases_");
    }
    if (is_local) { return true; }
    if (unit->symbol_count == UNIT_SYMBOLS_MAX) { return refuse(reader->error, reader->path, name, "the names of all files are more than fit"); }
    unit->symbols[unit->symbol_count] = (symbol_t){ .name = name, .source = source, .definer = NO_FILE, .is_needed = is_need(kind) };
    ++unit->symbol_count;
    unit->text_count += strlen(name) + 1u;
    return true;
}

bool unit_read_names(unit_t *unit, size_t source, const ended_t *ended, unit_error_t *error)
{
    reader_t reader = { .unit = unit, .path = unit->files[source].path, .ended = ended, .place = 0u, .error = error };
    const size_t symbols_before = unit->symbol_count;
    const size_t text_before = unit->text_count;
    if (!unit->reads[source][source] || unit->has_names[source]) { return refuse(error, reader.path, NULL, "its rule has to come first, and its names once"); }
    if (!has_answer(ended)) { return refuse(error, reader.path, NULL, "nm did not list its names"); }
    while (reader.place < ended->said_count) {
        if (take_line(&reader, source)) { continue; }
        unit->symbol_count = symbols_before;
        unit->text_count = text_before;
        return false;
    }
    unit->has_names[source] = true;
    return true;
}

static bool is_defined_by(const unit_t *unit, size_t source, const char *name)
{
    for (size_t i = 0u; i < unit->symbol_count; ++i) {
        const symbol_t *symbol = &unit->symbols[i];
        if (symbol->source == source && !symbol->is_needed && strcmp(symbol->name, name) == 0) { return true; }
    }
    return false;
}

// the code that defines a name, NO_FILE or TWO_FILES; what a claims file defines counts in its own module only
static size_t find_definer(const unit_t *unit, const char *name)
{
    size_t definer = NO_FILE;
    for (size_t i = 0u; i < unit->symbol_count; ++i) {
        const symbol_t *symbol = &unit->symbols[i];
        if (symbol->is_needed || strcmp(symbol->name, name) != 0 || has_end(unit->files[symbol->source].path, CLAIMS_END)) { continue; }
        if (definer != NO_FILE) { return TWO_FILES; }
        definer = symbol->source;
    }
    return definer;
}

// adds the files that define what the program needs, and what those need, until nothing new comes
static bool add_others(const unit_t *unit, size_t code, size_t claims, bool is_inside[UNIT_FILES_MAX], unit_error_t *error)
{
    bool is_new = true;
    while (is_new) {
        is_new = false;
        for (size_t i = 0u; i < unit->symbol_count; ++i) {
            const symbol_t *symbol = &unit->symbols[i];
            if (!symbol->is_needed || !is_inside[symbol->source] || symbol->definer == NO_FILE) { continue; }
            if (symbol->definer != TWO_FILES && is_inside[symbol->definer]) { continue; }
            if (is_defined_by(unit, code, symbol->name) || is_defined_by(unit, claims, symbol->name)) { continue; }
            if (symbol->definer == TWO_FILES) { return refuse(error, unit->files[symbol->source].path, symbol->name, "it needs a name that two files define"); }
            is_inside[symbol->definer] = true;
            is_new = true;
        }
    }
    return true;
}

static bool add_names(const unit_t *unit, size_t claims, unit_module_t *made, unit_error_t *error)
{
    size_t claims_count = 0u;
    size_t cases_count = 0u;
    for (size_t i = 0u; i < unit->symbol_count; ++i) {
        const symbol_t *symbol = &unit->symbols[i];
        if (symbol->source != claims || symbol->is_needed || !is_claims_name(symbol->name)) { continue; }
        const bool is_case = has_begin(symbol->name, "cases_");
        const char **names = is_case ? made->cases_names : made->claims_names;
        size_t *count = is_case ? &cases_count : &claims_count;
        if (*count == UNIT_NAMES_MAX) { return refuse(error, unit->files[claims].path, symbol->name, "it has more claims than fit"); }
        names[*count] = symbol->name;
        ++*count;
    }
    made->claims_names[claims_count] = NULL;
    made->cases_names[cases_count] = NULL;
    if (claims != NO_FILE && claims_count + cases_count == 0u) { return refuse(error, unit->files[claims].path, NULL, "it defines no claims_ and no cases_"); }
    return true;
}

static bool is_read_inside(const unit_t *unit, const bool is_inside[UNIT_FILES_MAX], size_t file)
{
    for (size_t source = 0u; source < unit->file_count; ++source) {
        if (is_inside[source] && unit->reads[source][file]) { return true; }
    }
    return false;
}

static bool fill_module(const unit_t *unit, const unit_spec_t *spec, size_t code, unit_module_t *made, unit_error_t *error)
{
    bool is_inside[UNIT_FILES_MAX];            // the program that the checks build
    size_t claims = NO_FILE;
    size_t files = 0u;
    size_t others = 0u;
    for (size_t file = 0u; file < unit->file_count; ++file) {
        if (is_claims_of(unit->files[file].path, unit->files[code].path)) { claims = file; }
        is_inside[file] = file == code || file == claims;
    }
    if (!add_others(unit, code, claims, is_inside, error)) { return false; }
    if (!add_names(unit, claims, made, error)) { return false; }
    for (size_t file = 0u; file < unit->file_count; ++file) {
        if (is_read_inside(unit, is_inside, file)) {
            made->files[files] = unit->files[file];
            ++files;
        }
        if (is_inside[file] && file != code && file != claims) {
            made->others[others] = unit->files[file].path;
            ++others;
        }
    }
    made->others[others] = NULL;
    made->module = (module_t){
        .bar = spec->bar,
        .chip = spec->chip,
        .files = made->files,
        .file_count = files,
        .code = unit->files[code].path,
        .claims = claims == NO_FILE ? NULL : unit->files[claims].path,
        .others = made->others,
        .claims_names = made->claims_names,
        .cases_names = made->cases_names,
    };
    return true;
}

static bool has_code(const unit_t *unit, const char *claims)
{
    for (size_t file = 0u; file < unit->file_count; ++file) {
        const char *path = unit->files[file].path;
        if (has_end(path, ".c") && !has_end(path, CLAIMS_END) && is_claims_of(claims, path)) { return true; }
    }
    return false;
}

static bool is_in_unit(const unit_t *unit, const unit_spec_t *spec, size_t file)
{
    return has_end(unit->files[file].path, ".c") && is_in_folder(unit->files[file].path, spec->folder);
}

bool unit_join(unit_t *unit, const unit_spec_t *spec, unit_module_t *modules, size_t room, size_t *count, unit_error_t *error)
{
    size_t made = 0u;
    for (size_t file = 0u; file < unit->file_count; ++file) {
        const char *path = unit->files[file].path;
        if (!is_in_unit(unit, spec, file)) { continue; }
        if (!unit->has_names[file]) { return refuse(error, path, NULL, "this file was not read"); }
        if (has_end(path, CLAIMS_END) && !has_code(unit, path)) { return refuse(error, path, NULL, "these claims have no code beside them"); }
    }
    for (size_t i = 0u; i < unit->symbol_count; ++i) {
        symbol_t *symbol = &unit->symbols[i];
        if (symbol->is_needed) { symbol->definer = find_definer(unit, symbol->name); }
    }
    for (size_t file = 0u; file < unit->file_count; ++file) {
        const char *path = unit->files[file].path;
        if (!is_in_unit(unit, spec, file) || has_end(path, CLAIMS_END)) { continue; }
        if (made == room) { return refuse(error, path, NULL, "the unit has more modules than fit"); }
        if (!fill_module(unit, spec, file, &modules[made], error)) { return false; }
        ++made;
    }
    if (made == 0u) { return refuse(error, spec->folder, NULL, "there is no .c file in this folder"); }
    *count = made;
    return true;
}
