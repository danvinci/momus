// unit_claims.c: a module holds all that gcc and nm have told about its files, and a text that is cut, wrong or about another file is refused
//
// claims_files and claims_names write a list as gcc and nm do, with at most one fault in it, and know what has to come out; claims_bytes takes any text
// claims_join draws who needs and who defines what among four files; the cases hold what gcc and nm have printed for words.c, and each limit
#include "momus.h"
#include "unit.h"
#include <stdio.h>
#include <string.h>

#define FILES 7u
#define PLACES 4u                              // files that a rule names behind its own one
#define LINES 4u
#define BYTES 12u                              // of any text
#define CLAIMS_MAX 4u                          // claims functions in one file
#define SAID_ROOM 400u
#define NEED " U         \n"
#define DEFINITION " T 1f 8\n"

void claims_files(void);
void claims_names(void);
void claims_bytes(void);
void claims_join(void);
void cases_words(void);
void cases_refusals(void);
void cases_wrong_lines(void);
void cases_limits(void);

enum { HEADER = 0, A, A_HEADER, A_CLAIMS, B, C };       // the places in PROJECT, whose first path has the first and the last letter that a word may hold

enum { FAULT_NONE = 0, FAULT_CUT, FAULT_MORE, FAULT_NO_RULE, FAULT_OTHER, FAULT_LOST, FAULT_CODE, FAULT_KILLED, FAULTS_END };

static const file_t PROJECT[FILES] = {
    { .path = "i/!~.h" }, { .path = "src/a.c" }, { .path = "src/a.h" }, { .path = "src/a_claims.c" }, { .path = "src/b.c" }, { .path = "src/c.c" }, { .path = "test/d_claims.c" },
};
static const char *const CLAIMS_LINES[CLAIMS_MAX] = { "claims_0" DEFINITION, "claims_1" DEFINITION, "claims_2" DEFINITION, "claims_3" DEFINITION };
static const unit_spec_t SPEC = { .folder = "src", .bar = BAR_CRITICAL, .chip = NULL };

static unit_t unit;
static unit_module_t modules[3];
static unit_error_t error;
static char said[SAID_ROOM];                   // what gcc or nm is made to say
static size_t said_count;

static void add(const char *text)
{
    const size_t length = strlen(text);
    (void)memcpy(&said[said_count], text, length + 1u);
    said_count += length;
}

static void add_if(bool is_there, const char *text) { add(is_there ? text : ""); }

static bool take_files(size_t source, const char *text)
{
    const ended_t ended = { .has_exited = true, .code = 0, .said = text, .said_count = strlen(text) };
    return unit_read_files(&unit, source, &ended, &error);
}

static bool take_names(size_t source, const char *text)
{
    const ended_t ended = { .has_exited = true, .code = 0, .said = text, .said_count = strlen(text) };
    return unit_read_names(&unit, source, &ended, &error);
}

static bool is_need(char kind) { return kind == 'U' || kind == 'w' || kind == 'v'; }

static void add_path(size_t file)              // in one of the ways in which gcc spells it
{
    static const char *const WAYS[7] = { " ", " \\\n ", " \\\n", " /project/", " src/../", " /project/inc/y/../..//./", " a./.b/..c/../../../" };
    add(WAYS[any_below(7u)]);
    add(PROJECT[file].path);
}

void claims_files(void)
{
    static const char *const LOST[5] = { " src/lost.h", " /usr/x.h", " src/../../src/a.h", " /momus/drive.c", " /src/a.h" };
    const uint32_t fault = any_below(FAULTS_END);
    const size_t source = any_bool() ? A : B;
    bool is_named[FILES] = { false };
    const bool has_begun = unit_begin(&unit, PROJECT, FILES, &error);
    said_count = 0u;
    add(fault == FAULT_NO_RULE ? "a.o" : "a.o:");
    add_path(fault == FAULT_OTHER ? C : source);
    add_if(any_bool(), " /momus/momus.h");
    is_named[source] = true;
    for (uint32_t i = 0u; i < PLACES; ++i) {
        const uint32_t file = any_below(FILES);
        add_path(file);
        is_named[file] = true;
    }
    add_if(fault == FAULT_LOST, LOST[any_below(5u)]);
    add("\n");
    add_if(fault == FAULT_MORE, "x");
    if (fault == FAULT_CUT) { said_count = any_below((uint32_t)said_count); }

    const ended_t ended = { .has_exited = fault != FAULT_KILLED, .code = fault == FAULT_CODE ? 1 : 0, .said = said, .said_count = said_count };
    const bool is_taken = unit_read_files(&unit, source, &ended, &error);
    const uint32_t any = any_below(FILES);
    CLAIM("a rule is read when it is whole and about this file, and only then", has_begun && is_taken == (fault == FAULT_NONE));
    if (is_taken) {
        CLAIM("a file reads what its rule names, however gcc spells it, and nothing else", unit.reads[source][any] == is_named[any]);
    } else {
        CLAIM("a file without a rule cannot give its names", !take_names(source, "a" DEFINITION));
    }
}

typedef struct {
    uint32_t begin;                            // the place of its first letters in BEGINS
    char kind;                                 // the letter of nm
    char end;                                  // its last letter
} name_t;

static const char *const BEGINS[4] = { "claims_", "cases_", "claims", "a_cases_" };

static void add_line(uint32_t number, name_t *name)
{
    static const char KINDS[15] = { 'T', 'D', 'B', 'R', 'C', 'W', 'V', 't', 'd', 'b', 'r', 'U', 'w', 'v', 'N' };      // N is for debugging alone
    const uint32_t begin = any_below(4u);
    const uint32_t kind = any_bool() ? any_below(15u) : 0u;
    *name = (name_t){ .begin = begin, .kind = KINDS[kind], .end = (char)('0' + (char)number) };
    const char middle[4] = { name->end, ' ', name->kind, '\0' };
    add(BEGINS[begin]);
    add(middle);
    add(is_need(name->kind) ? "         \n" : " 1f 8\n");
}

static bool is_spelled(const char *text, const name_t *name)
{
    const size_t length = strlen(BEGINS[name->begin]);
    return strncmp(text, BEGINS[name->begin], length) == 0 && text[length] == name->end && text[length + 1u] == '\0';
}

// a list that is cut between two lines looks whole, so only the way in which nm ended can tell that
void claims_names(void)
{
    const bool is_claims = any_bool();
    const size_t source = is_claims ? A_CLAIMS : A;
    const uint32_t lines = any_below(LINES + 1u);
    name_t names[LINES + 1u];                  // those that have to be kept
    uint32_t kept = 0u;
    bool is_right = lines > 0u;
    said_count = 0u;
    for (uint32_t i = 0u; i < lines; ++i) {
        const name_t *name = &names[kept];
        add_line(i, &names[kept]);
        const bool is_local = name->kind == 't' || name->kind == 'd' || name->kind == 'b' || name->kind == 'r';
        const bool is_proof = name->begin < 2u && !is_need(name->kind);
        if (name->kind == 'N' || (is_proof && (name->kind != 'T' || !is_claims))) { is_right = false; }
        kept += is_local ? 0u : 1u;
    }
    const uint32_t place = any_below((uint32_t)said_count + 1u);
    const bool is_cut = any_bool() && place > 0u && said[place - 1u] != '\n';
    const uint32_t end = any_below(16u);       // 0 is a signal, 1 a code that is not 0, and the rest a good end
    if (is_cut) { said_count = place; }
    is_right = is_right && !is_cut && end > 1u;
    const ended_t ended = { .has_exited = end != 0u, .code = end == 1u ? 1 : 0, .said = said, .said_count = said_count };
    const bool has_begun = unit_begin(&unit, PROJECT, FILES, &error);
    const bool has_rule = take_files(source, is_claims ? "a.o: src/a_claims.c\n" : "a.o: src/a.c\n");
    const bool is_taken = unit_read_names(&unit, source, &ended, &error);
    CLAIM("names are read when each line is whole and each claims_ or cases_ is a global function of a claims file, and only then", has_begun && has_rule && is_taken == is_right);
    CLAIM("all global names and all needs are kept, and after a refusal none", unit.symbol_count == (is_right ? kept : 0u));
    if (is_right && kept > 0u) {
        const uint32_t any = any_below(kept);
        const symbol_t *symbol = &unit.symbols[any];
        CLAIM("each name is kept as nm spells it, with its file", is_spelled(symbol->name, &names[any]) && symbol->source == source);
        CLAIM("a name is needed or defined, as its letter says", symbol->is_needed == is_need(names[any].kind));
    }
}

static bool take_bytes(bool is_rule, size_t count)
{
    const ended_t ended = { .has_exited = true, .code = 0, .said = said, .said_count = count };
    if (!unit_begin(&unit, PROJECT, FILES, &error)) { return false; }
    if (is_rule) { return unit_read_files(&unit, A, &ended, &error); }
    return take_files(A, "a.o: src/a.c\n") && unit_read_names(&unit, A, &ended, &error);
}

void claims_bytes(void)
{
    static const char SIGNS[16] = { ' ', ' ', '\n', '\n', '\\', ':', '/', '.', 'a', 'T', 'U', '0', 'f', '\0', '\t', '\x7f' };
    const bool is_rule = any_bool();
    const uint32_t bytes = any_below(BYTES + 1u);
    said_count = 0u;
    add(is_rule ? "a.o: src/a.c" : "x T 0");
    for (uint32_t i = 0u; i < bytes; ++i) {
        said[said_count] = SIGNS[any_below(16u)];
        ++said_count;
    }
    error.why = NULL;
    const bool is_taken = take_bytes(is_rule, said_count);
    CLAIM("whatever the text, a refusal says why, and only a refusal does", is_taken == (error.why == NULL));
    CLAIM("whatever the text, it is read only when it ends with a whole line", !is_taken || said[said_count - 1u] == '\n');
    CLAIM("a text that is read is refused once its last byte is cut off", !is_taken || !take_bytes(is_rule, said_count - 1u));
}

// true when the word stands in the list exactly once, or not at all
static bool stands(const char *const *list, const char *word, bool is_wanted)
{
    uint32_t found = 0u;
    for (size_t i = 0u; list[i] != NULL; ++i) { found += strcmp(list[i], word) == 0 ? 1u : 0u; }
    return found == (is_wanted ? 1u : 0u);
}

static uint32_t count_file(const module_t *module, size_t file)
{
    uint32_t found = 0u;
    for (size_t i = 0u; i < module->file_count; ++i) { found += module->files[i].path == PROJECT[file].path ? 1u : 0u; }
    return found;
}

static bool are_sorted(const module_t *module)
{
    for (size_t i = 1u; i < module->file_count; ++i) {
        if (strcmp(module->files[i - 1u].path, module->files[i].path) >= 0) { return false; }
    }
    return true;
}

typedef struct {
    uint32_t claims_count;                     // how many claims functions a_claims.c defines
    bool has_case;                             // a_claims.c defines a cases function
    bool is_double;                            // c.c defines the name of b.c too
    bool a_needs_b;                            // a.c needs the name of b.c
    bool a_needs_c;                            // a.c needs the name of c.c
    bool b_needs_a;                            // b.c needs the name of a.c
    bool b_needs_c;                            // b.c needs the name of c.c
    bool c_needs_b;                            // c.c needs the name of b.c
    bool claims_need_b;                        // a_claims.c needs the name of b.c
    bool claims_define_b;                      // a_claims.c defines the name of b.c and so stands in for it
    bool claims_define_c;                      // a_claims.c defines the name of c.c and so stands in for it
    bool reads_header[FILES];                  // whether the .c file at that place reads the first file of PROJECT
} program_t;

static void draw_program(program_t *program)
{
    program->claims_count = any_below(CLAIMS_MAX + 1u);
    program->has_case = any_bool();
    program->is_double = any_bool();
    program->a_needs_b = any_bool();
    program->a_needs_c = any_bool();
    program->b_needs_a = any_bool();
    program->b_needs_c = any_bool();
    program->c_needs_b = !program->is_double && any_bool();        // no object both defines and needs a name
    program->claims_define_b = any_bool();
    program->claims_define_c = any_bool();
    program->claims_need_b = !program->claims_define_b && any_bool();
    for (uint32_t i = 0u; i < FILES; ++i) { program->reads_header[i] = any_bool(); }
}

static void add_names(const program_t *program, size_t source)
{
    if (source == A) {
        add_if(program->a_needs_b, "b" NEED);
        add_if(program->a_needs_c, "c" NEED);
        add("a" DEFINITION "memcpy" NEED);
    } else if (source == B) {
        add_if(program->b_needs_a, "a" NEED);
        add_if(program->b_needs_c, "c" NEED);
        add("b" DEFINITION);
    } else if (source == C) {
        add_if(program->c_needs_b, "b" NEED);
        add_if(program->is_double, "b" DEFINITION);
        add("c" DEFINITION);
    } else {
        add_if(program->claims_define_b, "b" DEFINITION);
        for (uint32_t i = 0u; i < program->claims_count; ++i) { add(CLAIMS_LINES[i]); }
        add_if(program->has_case, "cases_p" DEFINITION);
        add_if(program->claims_need_b, "b" NEED);
        add_if(program->claims_define_c, "c" DEFINITION);
        add("a" NEED "momus_claim" NEED);
    }
}

static bool take_source(const program_t *program, size_t source)
{
    said_count = 0u;
    add("x.o: ");
    add(PROJECT[source].path);
    add_if(source == A || source == A_CLAIMS, " src/a.h");
    add_if(program->reads_header[source], " i/!~.h");
    add("\n");
    if (!take_files(source, said)) { return false; }
    said_count = 0u;
    add_names(program, source);
    return take_names(source, said);
}

void claims_join(void)
{
    static const size_t SOURCES[4] = { A, A_CLAIMS, B, C };
    program_t program;
    size_t count = 0u;
    draw_program(&program);
    const uint32_t first = any_below(4u);      // the files may be read in any order; this turns it round
    const bool is_backward = any_bool();
    bool is_read = unit_begin(&unit, PROJECT, FILES, &error);
    for (uint32_t i = 0u; i < 4u; ++i) {
        const uint32_t next = is_backward ? first + 4u - i : first + i;
        is_read = is_read && take_source(&program, SOURCES[next % 4u]);
    }
    const bool is_joined = unit_join(&unit, &SPEC, modules, 3u, &count, &error);

    const bool calls_b = (program.a_needs_b && !program.claims_define_b) || program.claims_need_b;
    const bool calls_c = program.a_needs_c && !program.claims_define_c;
    const bool has_b = calls_b || (calls_c && program.c_needs_b && !program.claims_define_b);
    const bool has_c = calls_c || (calls_b && program.b_needs_c && !program.claims_define_c);
    const bool is_read_by_others = (has_b && program.reads_header[B]) || (has_c && program.reads_header[C]);
    const bool has_header = program.reads_header[A] || program.reads_header[A_CLAIMS] || is_read_by_others;
    const bool is_right = (program.claims_count > 0u || program.has_case) && !(program.is_double && calls_b);
    CLAIM("a unit is joined when its claims file holds claims and no program needs a name that two files define, and only then", is_read && is_joined == is_right);
    if (!is_joined) { return; }

    const bool is_wanted[FILES] = { [HEADER] = has_header, [A] = true, [A_HEADER] = true, [A_CLAIMS] = true, [B] = has_b, [C] = has_c };
    const module_t *module = &modules[0].module;
    const module_t *second = &modules[1].module;
    const module_t *third = &modules[2].module;
    const uint32_t any = any_below(FILES);
    const bool is_other_right = stands(module->others, PROJECT[B].path, has_b) && stands(module->others, PROJECT[C].path, has_c);
    const bool has_no_own = stands(module->others, PROJECT[A].path, false) && stands(module->others, PROJECT[A_CLAIMS].path, false);
    const uint32_t any_name = any_below(CLAIMS_MAX);
    const char *name = module->claims_names[any_name];
    const bool is_listed = any_name >= program.claims_count || (name != NULL && strncmp(name, CLAIMS_LINES[any_name], strlen("claims_0")) == 0);
    CLAIM("each file that holds code is a module, in the order of the files", count == 3u && module->code == PROJECT[A].path && second->code == PROJECT[B].path && third->code == PROJECT[C].path);
    CLAIM("claims belong to the code beside them, and other code has none", module->claims == PROJECT[A_CLAIMS].path && second->claims == NULL && second->claims_names[0] == NULL);
    CLAIM("nothing that the program reads is missing in files, and nothing stands there twice", count_file(module, any) == (is_wanted[any] ? 1u : 0u));
    CLAIM("files are sorted by path", are_sorted(module) && are_sorted(second) && are_sorted(third));
    CLAIM("others are the code that the program needs and that the claims do not stand in for", is_other_right && has_no_own);
    CLAIM("every claims function of the object is in the list, and nothing else", is_listed && module->claims_names[program.claims_count] == NULL);
    CLAIM("a cases function has a list of its own", stands(module->cases_names, "cases_p", program.has_case) && module->cases_names[program.has_case ? 1u : 0u] == NULL);
    CLAIM("bar and chip are those of the unit", module->bar == BAR_CRITICAL && module->chip == NULL);
}

// what gcc and nm have printed for words.c, and the lines of nm for claims that a scanner of C once missed
void cases_words(void)
{
    static const file_t WORDS[4] = { { .path = "momus.h" }, { .path = "src/words.c" }, { .path = "src/words.h" }, { .path = "src/words_claims.c" } };
    size_t count = 0u;
    bool is_read = unit_begin(&unit, WORDS, 4u, &error);
    is_read = is_read && take_files(1u, "words.o: src/words.c src/words.h\n");
    is_read = is_read && take_files(3u, "words_claims.o: src/words_claims.c /project/momus.h src/words.h\n");
    is_read = is_read && take_names(1u, "memcpy U         \nstrlen U         \nwords_add T 2a 131\nwords_add_all T 15b 68\nwords_at T 1c3 41\nwords_clear T 0 2a\n");
    is_read = is_read && take_names(3u, "any_u32 t 0 b\nclaims_macro T 0 7\nclaims_split T 7 7\nmomus_any_u32 U         \nshared_words b 0 9018\nwords_add U         \n");
    CLAIM("the lists of the two programs are read", is_read && unit_join(&unit, &SPEC, modules, 1u, &count, &error) && count == 1u);
    const module_t *module = &modules[0].module;
    CLAIM("the module reads four files and calls no other code", module->file_count == 4u && module->others[0] == NULL);
    CLAIM("claims behind a macro or a split word are there", stands(module->claims_names, "claims_macro", true) && stands(module->claims_names, "claims_split", true));
}

// joins files that all define x and nothing else, and returns why that is refused, or an empty text
static const char *join(const file_t *files, size_t file_count, size_t read_count, size_t room, const char *folder)
{
    const unit_spec_t spec = { .folder = folder, .bar = BAR_STANDARD, .chip = NULL };
    size_t count = 0u;
    bool is_read = unit_begin(&unit, files, file_count, &error);
    for (size_t i = 0u; is_read && i < read_count; ++i) {
        said_count = 0u;
        add("x.o: ");
        add(files[i].path);
        add("\n");
        is_read = take_files(i, said) && take_names(i, "x" DEFINITION);
    }
    return is_read && unit_join(&unit, &spec, modules, room, &count, &error) ? "" : error.why;
}

static bool says(const char *text, const char *words) { return strstr(text, words) != NULL; }

void cases_refusals(void)
{
    static const file_t CODE[3] = { { .path = "src/a.c" }, { .path = "src/b.c" }, { .path = "srcs/c.c" } };
    static const file_t LOST[2] = { { .path = "src/a.c" }, { .path = "src/ab_claims.c" } };
    static const file_t NAMELESS[1] = { { .path = "_claims.c" } };
    static const file_t TWICE[2] = { { .path = "src/a_claims.c" }, { .path = "src/a_claims_claims.c" } };
    static const file_t EMPTY[2] = { { .path = "src/a.c" }, { .path = "src/a_claims.c" } };
    static const file_t UNSORTED[2] = { { .path = "src/b.c" }, { .path = "src/a.c" } };
    static const file_t SAME[2] = { { .path = "src/a.c" }, { .path = "src/a.c" } };
    CLAIM("two files may define a name that nobody needs", join(CODE, 3u, 3u, 3u, "")[0] == '\0');
    CLAIM("code outside of the folder need not be read", join(CODE, 3u, 2u, 2u, "src")[0] == '\0');
    CLAIM("the first file of a project is one like all others", modules[0].module.file_count == 1u && modules[0].module.files[0].path == CODE[0].path);
    CLAIM("code in the folder has to be", says(join(CODE, 3u, 1u, 3u, "src"), "not read"));
    CLAIM("a folder without code", says(join(CODE, 3u, 3u, 3u, "sr"), "no .c file"));
    CLAIM("more modules than fit", says(join(CODE, 3u, 3u, 2u, ""), "more modules"));
    CLAIM("claims without code", says(join(LOST, 2u, 2u, 3u, "src"), "no code"));
    CLAIM("claims without a name of their own", says(join(NAMELESS, 1u, 1u, 3u, ""), "no code"));
    CLAIM("claims beside other claims are without code too", says(join(TWICE, 2u, 2u, 3u, "src"), "no code"));
    CLAIM("a claims file without a claims function", says(join(EMPTY, 2u, 2u, 3u, "src"), "no claims_"));
    CLAIM("files that are not sorted", says(join(UNSORTED, 2u, 2u, 3u, "src"), "not sorted"));
    CLAIM("a file that stands there twice", says(join(SAME, 2u, 2u, 3u, "src"), "not sorted"));

    const bool has_begun = unit_begin(&unit, CODE, 3u, &error);
    CLAIM("a rule without a file", has_begun && !take_files(0u, "a.o:\n") && says(error.why, "names no file"));
    CLAIM("a rule that begins with another file", !take_files(0u, "a.o: /momus/momus.h src/a.c\n") && says(error.why, "another file"));
    CLAIM("names are read once", take_files(0u, "a.o: src/a.c\n") && take_names(0u, "x" DEFINITION) && !take_names(0u, "x" DEFINITION));
}

// each line differs from a good one of nm in one place
void cases_wrong_lines(void)
{
    static const file_t CODE[1] = { { .path = "a.c" } };
    static const char *const WRONG[12] = {
        "x\n", "x T\n", "x T \n", "x T 0 1", "x\tT 0 1\n", "x TT 0 1\n", "x T\t0 1\n", "x T  0 1\n", "x T g 1\n", "x T 0 g\n", "x U 0\n", " T 0 1\n",
    };
    bool is_read = unit_begin(&unit, CODE, 1u, &error) && take_files(0u, "a.o: a.c\n");
    for (uint32_t i = 0u; i < 12u; ++i) {
        CLAIM("a line in which one place is wrong", is_read && !take_names(0u, WRONG[i]) && says(error.why, "another form"));
    }
    is_read = is_read && take_names(0u, "x T 0\ny T 10 \n");
    CLAIM("a name without a size, as assembly code may give it", is_read && unit.symbol_count == 2u);
}

static char long_text[UNIT_TEXT_BYTES + 64u];

static void repeat(const char *line, size_t times)
{
    const size_t length = strlen(line);
    for (size_t i = 0u; i < times; ++i) { (void)memcpy(&long_text[i * length], line, length + 1u); }
}

static bool begin_claims(void)
{
    static const file_t PAIR[2] = { { .path = "src/a.c" }, { .path = "src/a_claims.c" } };
    return unit_begin(&unit, PAIR, 2u, &error) && take_files(0u, "a.o: src/a.c\n") && take_files(1u, "a.o: src/a_claims.c\n");
}

static bool join_claims(size_t times)          // that many claims functions
{
    size_t count = 0u;
    repeat("claims_x" DEFINITION, times);
    return begin_claims() && take_names(0u, "x" DEFINITION) && take_names(1u, long_text) && unit_join(&unit, &SPEC, modules, 1u, &count, &error);
}

void cases_limits(void)
{
    static char paths[UNIT_FILES_MAX + 1u][16];
    static file_t files[UNIT_FILES_MAX + 1u];
    const char *const *names = modules[0].claims_names;
    const unit_spec_t last = { .folder = "1511", .bar = BAR_CRITICAL, .chip = NULL };
    size_t count = 0u;
    for (size_t i = 0u; i <= UNIT_FILES_MAX; ++i) {
        (void)snprintf(paths[i], sizeof paths[i], "%zu/a.c", 1000u + i);
        files[i].path = paths[i];
    }
    const bool is_read = unit_begin(&unit, files, UNIT_FILES_MAX, &error) && take_files(511u, "a.o: 1511/a.c\n") && take_names(511u, "x" DEFINITION);
    CLAIM("as many files as fit", is_read && unit_join(&unit, &last, modules, 1u, &count, &error) && modules[0].module.file_count == 1u);
    CLAIM("one file more", !unit_begin(&unit, files, UNIT_FILES_MAX + 1u, &error) && says(error.why, "more files"));
    CLAIM("as many claims functions as fit", join_claims(UNIT_NAMES_MAX) && names[UNIT_NAMES_MAX - 1u] != NULL && names[UNIT_NAMES_MAX] == NULL);
    CLAIM("one claims function more", !join_claims(UNIT_NAMES_MAX + 1u) && says(error.why, "more claims"));
    repeat("x" DEFINITION, UNIT_SYMBOLS_MAX);
    CLAIM("as many names as fit", begin_claims() && take_names(0u, long_text));
    CLAIM("one name more", !take_names(1u, "x" DEFINITION) && says(error.why, "more than fit"));
    repeat("x" DEFINITION, UNIT_SYMBOLS_MAX - 1u);
    CLAIM("as many names as fit are joined", begin_claims() && take_names(0u, long_text) && take_names(1u, "claims_x" DEFINITION) && unit_join(&unit, &SPEC, modules, 1u, &count, &error));
    repeat("x", UNIT_TEXT_BYTES - 1u);
    (void)strcpy(&long_text[UNIT_TEXT_BYTES - 1u], DEFINITION);
    CLAIM("as many letters as fit", begin_claims() && take_names(0u, long_text) && unit.text_count == UNIT_TEXT_BYTES);
    CLAIM("one letter more", !take_names(1u, "x" DEFINITION) && says(error.why, "more than fit"));
    CLAIM("a rule without room changes nothing behind the letters", !take_files(1u, "a.o: src/a_claims.c\n") && unit.text_count == UNIT_TEXT_BYTES);
    repeat("x", UNIT_TEXT_BYTES);
    (void)strcpy(&long_text[UNIT_TEXT_BYTES], DEFINITION);
    CLAIM("the zero behind a name needs room too", begin_claims() && !take_names(0u, long_text) && says(error.why, "more than fit"));
}
