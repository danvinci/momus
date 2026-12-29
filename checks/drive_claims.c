// drive_claims.c: what must hold for the reader in drive.h, whatever the program around the claims has said
#include "drive.h"
#include "momus.h"

#define TEXT_MAX 80u
#define DAMAGE_KINDS 4u

void cases_report(void);
void claims_tally(void);
void claims_random_tally(void);
void claims_any_code(void);

static char said[TEXT_MAX + 1u];         // what the program is made to say, with a zero behind it
static size_t said_count;                // how many bytes, without that zero
static findings_t noted;                 // what the reader has noted
static check_state_t compiler_state;     // what read_compiler is made to answer

// these two stand in for read.c, which has claims of its own
void read_note(findings_t *findings, const char *path, size_t path_count, uint32_t line, const char *words, size_t word_count)
{
    if (findings->count == FINDINGS_MAX) { return; }
    finding_t *finding = &findings->list[findings->count];
    ++findings->count;
    finding->line = line;
    const size_t path_kept = path_count < FINDING_PATH ? path_count : FINDING_PATH - 1u;
    const size_t word_kept = word_count < FINDING_WORDS ? word_count : FINDING_WORDS - 1u;
    (void)memcpy(finding->path, path, path_kept);
    (void)memcpy(finding->words, words, word_kept);
    finding->path[path_kept] = '\0';
    finding->words[word_kept] = '\0';
}

check_state_t read_compiler(const ended_t *ended, findings_t *findings)
{
    (void)ended;
    (void)findings;
    return compiler_state;
}

static const char *const CASES_NAMES[] = { "c", NULL };
static const char *const CLAIMS_NAMES[] = { "a", "b", NULL };

static void fill_module(module_t *module)
{
    *module = (module_t){ .bar = BAR_CRITICAL, .code = "x.c", .claims = "x_claims.c", .claims_names = CLAIMS_NAMES, .cases_names = CASES_NAMES };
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
    const char text[2] = { (char)('0' + digit), '\0' };
    put(text);
    return said_count - 1u;
}

static check_state_t read_said(drive_t drive, int code)
{
    module_t module;
    const ended_t ended = { .has_exited = true, .code = code, .said = said, .said_count = said_count };
    fill_module(&module);
    noted.count = 0u;
    return drive_read_end(&module, drive, &ended, &noted);
}

// the tally as drive.c writes it, then perhaps one byte changed, the end cut off, or one byte more
void claims_tally(void)
{
    uint32_t digits[5];                          // the rounds, the claims of c, a and b, and how many were broken
    size_t places[5];
    for (uint32_t i = 0u; i < 5u; ++i) { digits[i] = any_below(3u); }
    said_count = 0u;
    put("checked claims in ");
    places[0] = put_digit(digits[0]);
    put(" rounds\nc ");
    places[1] = put_digit(digits[1]);
    put("\na ");
    places[2] = put_digit(digits[2]);
    put("\nb ");
    places[3] = put_digit(digits[3]);
    put("\n");
    places[4] = put_digit(digits[4]);
    put(" broken\n");

    const uint32_t kind = any_below(DAMAGE_KINDS);
    const uint32_t place = any_below((uint32_t)said_count);
    const char byte = (char)any_byte();
    bool is_tally = true;
    if (kind == 1u && said[place] != byte) {
        is_tally = false;
        for (uint32_t i = 0u; i < 5u; ++i) {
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
    compiler_state = CHECK_FOUND;
    const check_state_t state = read_said(DRIVE_DRAWN, 0);
    const bool has_all = digits[0] > 0u && digits[1] > 0u && digits[2] > 0u && digits[3] > 0u;
    const bool is_idle = digits[1] == 0u || digits[2] == 0u || digits[3] == 0u;
    CLAIM("a program passes when it ends with a whole tally of claims that all hold, and only then", (state == CHECK_PASSED) == (is_tally && has_all && digits[4] == 0u));
    CLAIM("code 0 is a pass or no answer", state == CHECK_PASSED || state == CHECK_NO_ANSWER);
    CLAIM("a function that has checked nothing is named", !is_tally || (noted.count == 1u) == is_idle);
}

void claims_random_tally(void)
{
    static const char *const ROUNDS[4] = { "0", "399999", "400000", "400001" };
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
    CLAIM("random input never passes as a test, which has cases too", read_said(DRIVE_DRAWN, 0) != CHECK_PASSED);
}

void claims_any_code(void)
{
    const int code = (int)any_below(256u);
    said_count = 0u;
    put("checked claims in 5 rounds\nc 1\na 1\nb 1\n0 broken\n");
    compiler_state = any_bool() ? CHECK_FOUND : CHECK_NO_ANSWER;
    const check_state_t state = read_said(DRIVE_DRAWN, code);
    CLAIM("no code but 0 is a pass, whatever the tally says", state != CHECK_PASSED || code == 0);
    CLAIM("a fault needs code 1 and a line that names it", (state == CHECK_FOUND) == (code == 1 && compiler_state == CHECK_FOUND));
}

// parts of what clang 22.1.8 has printed
void cases_report(void)
{
    static const char OVERFLOW[] = "x.c:14:45: runtime error: signed integer overflow\n    #0 0x5541 in x /project/src/x.c:14:45\nvalues 1 to 2: 5 7\n";
    static const char COPY[] = "    #0 0x50 in __asan_memcpy (/out/m+0x50)\n    #1 0x55 in x /project/x.c:13:29\nSUMMARY: AddressSanitizer: stack-buffer-overflow (/out/m+0x5) in y\n";
    module_t module;
    fill_module(&module);
    compiler_state = CHECK_NO_ANSWER;

    ended_t ended = { .has_exited = true, .code = 1, .said = OVERFLOW, .said_count = sizeof OVERFLOW - 1u };
    noted.count = 0u;
    CLAIM("a report of undefined behaviour is a fault", drive_read_end(&module, DRIVE_DRAWN, &ended, &noted) == CHECK_FOUND);
    CLAIM("its place is the innermost one in the project", strcmp(noted.list[0].path, "src/x.c") == 0 && noted.list[0].line == 14u);
    CLAIM("its words are the tool's", strcmp(noted.list[0].words, "signed integer overflow") == 0);
    CLAIM("the drawn values follow it", noted.count == 2u && strcmp(noted.list[1].words, "values 1 to 2: 5 7") == 0);

    ended = (ended_t){ .has_exited = true, .code = 1, .said = COPY, .said_count = sizeof COPY - 1u };
    noted.count = 0u;
    CLAIM("a report about memory is a fault", drive_read_end(&module, DRIVE_DRAWN, &ended, &noted) == CHECK_FOUND);
    CLAIM("a place in the C library is passed over", strcmp(noted.list[0].path, "x.c") == 0 && noted.list[0].line == 13u);
    CLAIM("addresses are left out", strcmp(noted.list[0].words, "stack-buffer-overflow") == 0);
}
