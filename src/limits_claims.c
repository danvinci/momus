// limits_claims.c: a file with one wrong line gives no limit at all, and a share never lets more steps run than it can hold
//
// claims_file builds a file from drawn limits, with at most one fault in it, and knows what has to come out
// claims_bytes takes any text, and claims_share any limits and any machine; the cases hold limits.conf itself and wrong lines with their places
#include "limits.h"
#include "momus.h"
#include <string.h>

#define LINES 5u                               // machine and the four kinds
#define FILE_ROOM 300u
#define BYTES 24u                              // of any text

void claims_file(void);
void claims_bytes(void);
void claims_share(void);
void claims_of(void);
void cases_file(void);
void cases_wrong_lines(void);
void cases_machines(void);

typedef enum {
    FAULT_NONE = 0,
    FAULT_WORD,                                // no kind has this name
    FAULT_ZERO,                                // one of the limits is 0
    FAULT_SIGN,                                // a limit has the sign of another one
    FAULT_FEWER,                               // the last limit is not there
    FAULT_MORE,                                // a word stands behind the last limit
    FAULT_TWICE,                               // the line stands there once more, right behind itself
    FAULT_MISSING,                             // the line is not there
} fault_t;

static char file[FILE_ROOM];                   // the text that is built
static size_t file_size;

static void add(const char *text)
{
    const size_t length = strlen(text);
    (void)memcpy(&file[file_size], text, length + 1u);
    file_size += length;
}

static void add_number(uint32_t number)        // below 1000
{
    const char digits[4] = { (char)('0' + (char)(number / 100u)), (char)('0' + (char)(number / 10u % 10u)), (char)('0' + (char)(number % 10u)), '\0' };
    add(digits);
}

static bool is_zero(const limits_t *limits)
{
    bool is_all_zero = limits->machine_percent == 0u;
    for (uint32_t kind = 0u; kind < KINDS_END; ++kind) {
        const limit_t *limit = &limits->kinds[kind];
        is_all_zero = is_all_zero && limit->memory_bytes == 0u && limit->processes == 0u && limit->seconds == 0u;
    }
    return is_all_zero;
}

// adds the line of one kind, or of machine for 0, with that fault; returns the limit that stands in it
static limit_t add_line(uint32_t kind, fault_t fault, uint32_t *percent)
{
    static const char *const NAMES[LINES] = { "machine", "compilers", "analyzers", "tests", "provers" };
    const uint32_t zeroed = fault == FAULT_ZERO ? any_below(3u) : 3u;            // which of the limits is 0
    const uint32_t memory = zeroed == 0u ? 0u : any_below(999u) + 1u;
    const uint32_t processes = zeroed == 1u ? 0u : any_below(999u) + 1u;
    const uint32_t seconds = zeroed == 2u ? 0u : any_below(999u) + 1u;
    const uint32_t share = fault == FAULT_ZERO ? 0u : any_below(100u) + 1u;
    const bool is_giga = any_bool();
    add(any_bool() ? " " : "");
    add(NAMES[kind]);
    add(fault == FAULT_WORD ? "x " : " \t");
    if (kind == 0u) {
        *percent = share;
        if (fault != FAULT_FEWER) { add_number(share); }
        add(fault == FAULT_SIGN ? "s" : "%");
    } else {
        add_number(memory);
        add(is_giga ? "G " : "M ");
        add_number(processes);
        if (fault != FAULT_FEWER) {
            add(" ");
            add_number(seconds);
            add(fault == FAULT_SIGN ? "M" : "s");
        }
    }
    add(fault == FAULT_MORE ? " 1" : "");
    add(any_bool() ? " # 0M 0" : "");
    add("\n");
    return (limit_t){ .memory_bytes = (uint64_t)memory << (is_giga ? 30u : 20u), .processes = processes, .seconds = seconds };
}

void claims_file(void)
{
    limits_t wanted = { .machine_percent = 0u };
    limits_t limits;
    limits_error_t error;
    const uint32_t first = any_below(LINES);                           // the lines may stand in any order; this turns it round
    const uint32_t faulty = any_below(LINES);
    const uint32_t any_fault = any_below(8u);
    const fault_t fault = (fault_t)any_fault;
    size_t fault_line = 0u;
    size_t lines = 0u;
    (void)memset(file, 0, sizeof file);
    file_size = 0u;
    for (uint32_t i = 0u; i < LINES; ++i) {
        const uint32_t kind = (first + i) % LINES;
        const fault_t here = i == faulty ? fault : FAULT_NONE;
        if (any_below(4u) == 0u) {
            add("# a comment\n");
            ++lines;
        }
        if (here == FAULT_MISSING) { continue; }
        wanted.kinds[kind] = add_line(kind, here == FAULT_TWICE ? FAULT_NONE : here, &wanted.machine_percent);
        ++lines;
        if (here == FAULT_TWICE) {
            (void)add_line(kind, FAULT_NONE, &wanted.machine_percent);
            ++lines;
        }
        if (here != FAULT_NONE) { fault_line = lines; }
    }
    const size_t wanted_line = fault == FAULT_MISSING ? lines : fault_line;
    const bool is_read = limits_read(file, file_size, &limits, &error);
    const uint32_t any = any_below(KINDS_END - 1u) + 1u;
    const limit_t *limit = &limits.kinds[any];
    CLAIM("a file is read when it has no fault, and only then", is_read == (fault == FAULT_NONE));
    CLAIM("a fault is told with its line", error.line == wanted_line);
    CLAIM("a fault is told in words, and only a fault is", (error.message == NULL) == is_read);
    if (is_read) {
        const limit_t *right = &wanted.kinds[any];
        CLAIM("the share is the one in the file", limits.machine_percent == wanted.machine_percent);
        CLAIM("each kind has the limits of its own line", limit->memory_bytes == right->memory_bytes && limit->processes == right->processes && limit->seconds == right->seconds);
    } else {
        CLAIM("a file with one fault gives no limit at all", is_zero(&limits));
    }
}

void claims_bytes(void)
{
    static const char SIGNS[16] = { 'm', 't', '0', '1', '9', '%', 's', 'M', 'G', ' ', '\t', '\n', '#', '\0', '\r', '-' };
    char text[BYTES];
    limits_t limits;
    limits_error_t error;
    const uint32_t size = any_below(BYTES + 1u);
    uint32_t lines = 1u;
    for (uint32_t i = 0u; i < BYTES; ++i) { text[i] = SIGNS[any_below(16u)]; }
    for (uint32_t i = 0u; i < size; ++i) { lines += text[i] == '\n' ? 1u : 0u; }
    const bool is_read = limits_read(text, size, &limits, &error);
    CLAIM("a text too short for five lines is never read", !is_read && error.message != NULL);
    CLAIM("whatever the text, a refusal names one of its lines", error.line <= lines && (error.line > 0u || size == 0u));
    CLAIM("whatever the text, a refusal leaves no limit", is_zero(&limits));
}

void claims_share(void)
{
    limits_t limits = { .machine_percent = any_below(101u) };
    uint64_t largest = 0u;
    uint64_t most = 0u;
    for (uint32_t kind = 1u; kind < KINDS_END; ++kind) {
        const uint32_t mebibytes = any_below(4096u) + 1u;
        const uint32_t processes = any_below(64u) + 1u;
        const uint64_t memory_bytes = (uint64_t)mebibytes << 20;
        limits.kinds[kind] = (limit_t){ .memory_bytes = memory_bytes, .processes = processes, .seconds = 1u };
        largest = memory_bytes > largest ? memory_bytes : largest;
        most = processes > most ? processes : most;
    }
    const uint64_t memory_bytes = (uint64_t)any_u32() << any_below(8u);
    const uint32_t processors = any_below(300u);
    share_t share = { .steps = 0u };
    const bool has_room = limits_share(&limits, memory_bytes, processors, &share);
    const uint64_t memory_most = memory_bytes / 100u * limits.machine_percent;
    const bool is_large_enough = memory_most >= 2u * largest && processors > 0u && limits.machine_percent > 0u;
    CLAIM("a machine is refused when its share cannot hold Momus and one step, and only then", has_room == is_large_enough);
    if (has_room) {
        const uint64_t steps = share.steps;
        CLAIM("at least one step may run", steps >= 1u);
        CLAIM("all steps at their limit leave the memory of one more to Momus", (steps + 1u) * largest <= share.memory_bytes);
        CLAIM("all steps at their limit leave Momus its two processes", steps * most + 2u == share.processes);
        CLAIM("a run takes no more memory than its share", share.memory_bytes == memory_most);
        CLAIM("a run takes no more of the processors than its share", share.processor_percent == (uint64_t)processors * limits.machine_percent);
        CLAIM("no more steps run than there are whole processors in the share, but one always may", steps == 1u || steps * 100u <= share.processor_percent);
        CLAIM("one more step would lack memory or a processor", (steps + 2u) * largest > share.memory_bytes || (steps + 1u) * 100u > share.processor_percent);
    }
}

void claims_of(void)
{
    static limits_t limits;
    const uint32_t bits = any_bool() ? any_below(8u) : any_u32();
    const kind_t kind = (kind_t)bits;
    const limit_t *limit = limits_of(&limits, kind);
    const bool is_kind = bits >= 1u && bits < KINDS_END;
    CLAIM("each kind has its own limit, and nothing else has one", is_kind ? limit == &limits.kinds[bits] : limit == NULL);
}

static const char CONF[] = "# what a whole run may take of the machine\n"
                           "machine     50%\n"
                           "compilers   512M  16  10s\n"
                           "analyzers   512M  16  20s\n"
                           "tests       256M  16  10s\n"
                           "provers     1G    16  60s\n";

static bool is_limit(const limits_t *limits, kind_t kind, uint64_t memory_bytes, uint32_t processes, uint32_t seconds)
{
    const limit_t *limit = limits_of(limits, kind);
    return limit != NULL && limit->memory_bytes == memory_bytes && limit->processes == processes && limit->seconds == seconds;
}

void cases_file(void)
{
    limits_t limits;
    limits_error_t error;
    CLAIM("the first limits.conf is read", limits_read(CONF, sizeof CONF - 1u, &limits, &error) && error.line == 0u);
    CLAIM("half of the machine", limits.machine_percent == 50u);
    CLAIM("compilers", is_limit(&limits, KIND_COMPILERS, 536870912u, 16u, 10u));
    CLAIM("analyzers", is_limit(&limits, KIND_ANALYZERS, 536870912u, 16u, 20u));
    CLAIM("tests", is_limit(&limits, KIND_TESTS, 268435456u, 16u, 10u));
    CLAIM("provers", is_limit(&limits, KIND_PROVERS, 1073741824u, 16u, 60u));
    CLAIM("the last line needs no end", limits_read(CONF, sizeof CONF - 2u, &limits, &error) && is_limit(&limits, KIND_PROVERS, 1073741824u, 16u, 60u));
}

// the line that is refused when this line stands in front of the good file, or 0
static size_t refuse(const char *line)
{
    limits_t limits;
    limits_error_t error;
    file_size = 0u;
    add("\n");
    add(line);
    add("\n");
    add(CONF);
    const bool is_read = limits_read(file, file_size, &limits, &error);
    return is_read ? 0u : error.line;
}

void cases_wrong_lines(void)
{
    limits_t limits;
    limits_error_t error;
    CLAIM("an empty file misses its machine", !limits_read("", 0u, &limits, &error) && error.line == 0u && strstr(error.message, "machine") != NULL);
    CLAIM("an empty line is no fault", refuse("") == 0u);
    CLAIM("neither is a comment behind blanks", refuse("  \t# tests 0") == 0u);
    CLAIM("an unknown word", refuse("prover 1G 16 60s") == 2u);
    CLAIM("a kind that begins like another", refuse("test 1G 16 60s") == 2u);
    CLAIM("a name in capitals", refuse("Tests 1G 16 60s") == 2u);
    CLAIM("a second line for one kind is refused where it stands", refuse("tests 256M 16 10s") == 7u);
    CLAIM("a share of nothing", refuse("machine 0%") == 2u);
    CLAIM("a share above the machine", refuse("machine 101%") == 2u);
    CLAIM("a share without its sign", refuse("machine 50") == 2u);
    CLAIM("a share with a word too many", refuse("machine 50% 2") == 2u);
    CLAIM("no memory", refuse("tests 0M 16 10s") == 2u);
    CLAIM("no processes", refuse("tests 256M 0 10s") == 2u);
    CLAIM("no time", refuse("tests 256M 16 0s") == 2u);
    CLAIM("memory without its unit", refuse("tests 256 16 10s") == 2u);
    CLAIM("memory with nothing but its unit", refuse("tests M 16 10s") == 2u);
    CLAIM("a small unit", refuse("tests 256m 16 10s") == 2u);
    CLAIM("a limit below zero", refuse("tests -256M 16 10s") == 2u);
    CLAIM("a letter in a number", refuse("tests 256M 1x6 10s") == 2u);
    CLAIM("a number with a point",refuse("tests 1.5G 16 10s") == 2u);
    CLAIM("no limit at all", refuse("tests max 16 10s") == 2u);
    CLAIM("a number that is too large", refuse("tests 1000001M 16 10s") == 2u);
    CLAIM("a number that would wrap around", refuse("tests 4294967297M 16 10s") == 2u);
    CLAIM("the end of a line from Windows", refuse("tests 256M 16 10s\r") == 2u);
}

static uint32_t count_steps(uint64_t gibibytes, uint32_t processors)
{
    limits_t limits;
    limits_error_t error;
    share_t share;
    const bool is_read = limits_read(CONF, sizeof CONF - 1u, &limits, &error);
    return is_read && limits_share(&limits, gibibytes << 30, processors, &share) ? share.steps : 0u;
}

void cases_machines(void)
{
    CLAIM("62 GB and 20 processors run 10 steps", count_steps(62u, 20u) == 10u);
    CLAIM("16 GB and 8 processors run 4", count_steps(16u, 8u) == 4u);
    CLAIM("8 GB and 16 processors lack memory for more than 2", count_steps(8u, 16u) == 2u);
    CLAIM("one processor still runs a step", count_steps(8u, 1u) == 1u);
    CLAIM("half of 2 GB cannot hold a prover beside Momus", count_steps(2u, 4u) == 0u);
    CLAIM("without processors nothing runs", count_steps(62u, 0u) == 0u);
}
