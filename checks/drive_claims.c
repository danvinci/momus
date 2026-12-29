// drive_claims.c: what must hold for the reader in drive.h, whatever the program around the claims has said, and for the list of files
#include "drive.h"
#include "momus.h"

#define TEXT_MAX 400u
#define DAMAGE_KINDS 4u

void cases_files(void);
void cases_link(void);
void cases_program(void);
void cases_report(void);
void claims_tally(void);
void claims_random_tally(void);
void claims_any_code(void);

static char said[TEXT_MAX + 1u];         // what the program is made to say, with a zero behind it
static size_t said_count;                // how many bytes, without that zero
static findings_t noted;                 // what the reader has noted

static const char *const CASES_NAMES[] = { "c", NULL };
static const char *const CLAIMS_NAMES[] = { "a", "b", NULL };
static const char *const OTHERS[] = { "y.c", "z.c", NULL };

static void fill_module(module_t *module)
{
    static const file_t FILES[4] = {
        { .path = "xy.h", .content = NULL, .size = 0u },
        { .path = "z.h", .content = NULL, .size = 0u },
        { .path = "x.c", .content = NULL, .size = 0u },
        { .path = "x.h", .content = NULL, .size = 0u },
    };
    *module = (module_t){
        .bar = BAR_CRITICAL,
        .chip = NULL,
        .files = FILES,
        .file_count = 4u,
        .code = "x.c",
        .claims = "x_claims.c",
        .others = OTHERS,
        .claims_names = CLAIMS_NAMES,
        .cases_names = CASES_NAMES,
    };
}

static void put(const char *text)
{
    for (size_t i = 0u; text[i] != '\0' && said_count < TEXT_MAX; ++i) {
        said[said_count] = text[i];
        ++said_count;
    }
    said[said_count] = '\0';
}

static size_t put_digit(uint32_t digit)          // its place
{
    const char text[2] = { (char)('0' + (int)digit), '\0' };
    put(text);
    return said_count - 1u;
}

static check_state_t read_said(drive_t drive, int code)
{
    module_t module;
    const ended_t ended = { .has_exited = true, .code = code, .said = said, .said_count = said_count };
    fill_module(&module);
    noted.count = 0u;
    noted.left_out = 0u;
    return drive_read_end(&module, drive, &ended, &noted);
}

// the tally as drive.c writes it, then perhaps one byte changed, the end cut off, or one byte more
void claims_tally(void)
{
    const bool is_enough = any_below(4u) > 0u;
    uint32_t digits[4];                          // the claims of c, a and b, and how many were broken
    size_t places[4];
    for (uint32_t i = 0u; i < 4u; ++i) { digits[i] = any_below(3u); }
    said_count = 0u;
    put(is_enough ? "checked claims in 5000 rounds\nc " : "checked claims in 4999 rounds\nc ");
    places[0] = put_digit(digits[0]);
    put("\na ");
    places[1] = put_digit(digits[1]);
    put("\nb ");
    places[2] = put_digit(digits[2]);
    put("\n");
    places[3] = put_digit(digits[3]);
    put(" broken\n");

    const uint32_t kind = any_below(DAMAGE_KINDS);
    const uint32_t place = 29u + any_below((uint32_t)said_count - 29u);        // behind the count of rounds
    const char byte = (char)any_byte();
    bool is_tally = true;
    if (kind == 1u && said[place] != byte) {
        is_tally = false;
        for (uint32_t i = 0u; i < 4u; ++i) {
            if (places[i] != place || byte < '0' || byte > '9') { continue; }
            is_tally = true;
            digits[i] = (uint32_t)(byte - '0');
        }
        said[place] = byte;
    }
    if (kind == 2u) {
        is_tally = false;
        said_count = place;
        said[place] = '\0';
    }
    if (kind == 3u) {
        is_tally = false;
        said[said_count] = byte;
        ++said_count;
        said[said_count] = '\0';
    }
    const check_state_t state = read_said(DRIVE_MEMORY, 0);
    const bool is_idle = digits[0] == 0u || digits[1] == 0u || digits[2] == 0u;
    const bool is_clean = is_tally && is_enough && !is_idle && digits[3] == 0u;
    CLAIM("a program passes when it ends with a whole tally of enough rounds and of claims that all hold, and only then", (state == CHECK_PASSED) == is_clean);
    CLAIM("code 0 is a pass or no answer", state == CHECK_PASSED || state == CHECK_NO_ANSWER);
    CLAIM("a function that has checked nothing is named", !is_tally || (noted.count == 1u) == is_idle);
}

void claims_random_tally(void)
{
    static const char *const ROUNDS[4] = { "0", "19999", "20000", "20001" };
    const uint32_t rounds = any_below(4u);
    const bool has_noise = any_bool();
    said_count = 0u;
    if (has_noise) { put("INFO: x\n"); }
    put("checked claims in ");
    put(ROUNDS[rounds]);
    put(" rounds\na 7\nb 12\n0 broken\n");
    const bool has_more = any_bool();
    if (has_more) { put("=="); }
    CLAIM("random input passes after all its runs, with nothing behind the tally", (read_said(DRIVE_RANDOM, 0) == CHECK_PASSED) == (rounds >= 2u && !has_more));
    CLAIM("random input never passes as a test, which has cases too", read_said(DRIVE_TEST, 0) != CHECK_PASSED);
}

void claims_any_code(void)
{
    const int code = (int)any_below(256u);
    const bool has_broken = any_bool();
    said_count = 0u;
    if (has_broken) { put("x_claims.c:7: error: it holds: a == b\n"); }
    put("checked claims in 100000 rounds\nc 1\na 1\nb 1\n0 broken\n");
    const check_state_t state = read_said(DRIVE_TEST, code);
    CLAIM("no code but 0 is a pass, and none after a broken claim", (state == CHECK_PASSED) == (code == 0 && !has_broken));
    CLAIM("a fault needs code 1 and a line that names it", (state == CHECK_FOUND) == (code == 1 && has_broken));
}

void cases_program(void)                 // a broken claim, and then a fault that ended the program
{
    said_count = 0u;
    put("x_claims.c:7: error: it holds: a == b\nx_claims.c:7: error: values 1 to 1: 9\n");
    put("x.c:14:45: runtime error: division by zero\n    #0 0x5541 in x /project/x.c:14:45\nvalues 1 to 2: 5 7\n");
    CLAIM("a broken claim stays a fault when another one ends the program", read_said(DRIVE_MEMORY, 1) == CHECK_FOUND && noted.count == 4u);
    CLAIM("the claim comes first, with its place", strcmp(noted.list[0].path, "x_claims.c") == 0 && noted.list[0].line == 7u);
    CLAIM("the claim keeps its words", strcmp(noted.list[0].words, "it holds: a == b") == 0);
    CLAIM("the values follow the claim", strcmp(noted.list[1].words, "values 1 to 1: 9") == 0);
    CLAIM("the fault follows the values", strcmp(noted.list[2].words, "division by zero") == 0 && noted.list[2].line == 14u);
}

// parts of what clang 22.1.8 has printed
void cases_report(void)
{
    said_count = 0u;
    put("x.c:14:45: runtime error: signed integer overflow\n    #0 0x5541 in x /project/src/x.c:14:45\nvalues 1 to 2: 5 7\n");
    CLAIM("a report of undefined behaviour is a fault", read_said(DRIVE_MEMORY, 1) == CHECK_FOUND);
    CLAIM("its place is the innermost one in the project", strcmp(noted.list[0].path, "src/x.c") == 0 && noted.list[0].line == 14u);
    CLAIM("its words are the tool's", strcmp(noted.list[0].words, "signed integer overflow") == 0);
    CLAIM("the drawn values follow it", noted.count == 2u && strcmp(noted.list[1].words, "values 1 to 2: 5 7") == 0);

    said_count = 0u;
    put("    #0 0x50 in __asan_memcpy (/out/m+0x50)\n    #1 0x54 in y /project/y.c\n    #2 0x55 in x /project/x.c:13:29\nSUMMARY: AddressSanitizer: stack-buffer-overflow (/out/m+0x5) in y\n");
    CLAIM("a report about memory is a fault", read_said(DRIVE_MEMORY, 1) == CHECK_FOUND);
    CLAIM("a place in the C library is passed over", strcmp(noted.list[0].path, "x.c") == 0 && noted.list[0].line == 13u);
    CLAIM("addresses are left out", strcmp(noted.list[0].words, "stack-buffer-overflow") == 0);

    said_count = 0u;
    put("SUMMARY: AddressSanitizer: 4 byte(s) leaked in 1 allocation(s).\n");
    CLAIM("a leak without a place is a fault too", read_said(DRIVE_MEMORY, 1) == CHECK_FOUND);
    CLAIM("its place stays empty", noted.list[0].path[0] == '\0' && noted.list[0].line == 0u);

    said_count = 0u;
    put("SUMMARY: AddressSanitizer: SEGV /src/x.c:3:1 in x\n");
    CLAIM("a crash is a fault", read_said(DRIVE_MEMORY, 1) == CHECK_FOUND);
    CLAIM("the place that the tool gives is left out", strcmp(noted.list[0].words, "SEGV") == 0);

    said_count = 0u;
    put("SUMMARY: AddressSanitizer: ");
    CLAIM("a report that breaks off is no answer", read_said(DRIVE_MEMORY, 1) == CHECK_NO_ANSWER && noted.count == 0u);
    said_count = 0u;
    put("checked claims in ");
    CLAIM("a tally without a count of rounds is no answer", read_said(DRIVE_MEMORY, 0) == CHECK_NO_ANSWER);
    put("5000 of");
    CLAIM("a tally that breaks off in its first line is no answer", read_said(DRIVE_MEMORY, 0) == CHECK_NO_ANSWER);
    said_count = 0u;
    CLAIM("silence is no answer", read_said(DRIVE_MEMORY, 0) == CHECK_NO_ANSWER && read_said(DRIVE_RANDOM, 0) == CHECK_NO_ANSWER);
}

static bool has_brought(const module_t *module, drive_t drive, const char *text)
{
    static step_t step;
    words_clear(&step.words);
    step.brought_count = 0u;
    drive_link(&step, module, drive);
    const size_t count = strlen(text);
    const char *last_object = words_at(&step.words, 4u);
    const bool has_objects = last_object != NULL && strcmp(last_object, "/before/3.o") == 0;
    return has_objects && !step.words.is_full && step.brought_count == count && memcmp(step.brought, text, count) == 0;
}

void cases_link(void)                    // a function that is not brought here never runs
{
#define NAMES "#define CLAIMS(X) X(a) X(b)\n"
#define DRIVE "#include \"/momus/drive.c\"\n"
    static const char *const NONE[] = { NULL };
    static char long_name[BROUGHT_BYTES];
    static const char *const LONG_NAMES[] = { long_name, NULL };
    static step_t step;
    module_t module;
    fill_module(&module);
    CLAIM("a test calls the cases and the claims with all its rounds", has_brought(&module, DRIVE_TEST, "#define CASES(X) X(c)\n" NAMES "#define ROUNDS 100000u\n" DRIVE));
    CLAIM("the memory checker calls the same with fewer rounds", has_brought(&module, DRIVE_MEMORY, "#define CASES(X) X(c)\n" NAMES "#define ROUNDS 5000u\n" DRIVE));
    CLAIM("random input calls the claims alone", has_brought(&module, DRIVE_RANDOM, "#define CASES(X)\n" NAMES "#define MOMUS_RANDOM\n" DRIVE));
    (void)memset(long_name, 'n', sizeof long_name - 1u);
    module.claims_names = LONG_NAMES;
    words_clear(&step.words);
    step.brought_count = 0u;
    drive_link(&step, &module, DRIVE_TEST);
    CLAIM("names without room start nothing", step.words.is_full);
    module.claims_names = NONE;
    module.cases_names = NONE;
    CLAIM("a module without a function to call has no work", !drive_has_work(&module, DRIVE_TEST));
}

void cases_files(void)                   // each object is named by the place of its file, so both sides have to count alike
{
    static const char *const NO_OTHERS[] = { NULL };
    module_t module;
    object_t object;
    fill_module(&module);
    CLAIM("the code comes first, then the others, then the claims", drive_count_files(&module) == 4u);
    CLAIM("the first file is the code", strcmp(drive_file(&module, 0u), "x.c") == 0);
    CLAIM("the second file is the first of the others", strcmp(drive_file(&module, 1u), "y.c") == 0);
    CLAIM("the last file holds the claims", strcmp(drive_file(&module, 3u), "x_claims.c") == 0);
    CLAIM("nothing stands behind the last file", drive_file(&module, 4u) == NULL);
    drive_name_object(&object, "/before/", 3u);
    CLAIM("an object is named by the place of its file", strcmp(object.path, "/before/3.o") == 0);
    const file_t *header = drive_find_header(&module);
    CLAIM("the header of the code has the name of the code", header != NULL && strcmp(header->path, "x.h") == 0);
    module.file_count = 3u;
    CLAIM("a header of another file does not count", drive_find_header(&module) == NULL);
    CLAIM("a module with claims has work", drive_has_work(&module, DRIVE_RANDOM));
    module.claims_names = NO_OTHERS;
    CLAIM("random input never runs the cases", !drive_has_work(&module, DRIVE_RANDOM) && drive_has_work(&module, DRIVE_TEST));
    module.others = NO_OTHERS;
    module.claims = NULL;
    CLAIM("a module without claims is its code alone", drive_count_files(&module) == 1u && !drive_has_work(&module, DRIVE_TEST));
}
