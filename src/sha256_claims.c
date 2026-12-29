// src/sha256_claims.c: published examples of SHA-256, and that a message in two pieces hashes as one
#include "momus.h"
#include "sha256.h"
#include <string.h>

void cases_sha256_vectors(void);
void claims_sha256_two_pieces(void);

#define MILLION 1000000u
#define PIECES_BYTES 66u    // one block of 64 bytes and two bytes of the next

static bool has_hash(const void *bytes, size_t count, const char *expected)
{
    sha256_t sum;
    sha256_start(&sum);
    sha256_add(&sum, bytes, count);
    char text[SHA256_TEXT];
    sha256_finish(&sum, text);
    return strcmp(text, expected) == 0;
}

void cases_sha256_vectors(void)
{
    // NIST CAVP shabytetestvectors.zip, SHA256ShortMsg.rsp, Len = 440
    static const uint8_t ONE_BLOCK[55] = {
        0x3eu, 0xbfu, 0xb0u, 0x6du, 0xb8u, 0xc3u, 0x8du, 0x5bu, 0xa0u, 0x37u, 0xf1u, 0x36u, 0x3eu, 0x11u, 0x85u, 0x50u,
        0xaau, 0xd9u, 0x46u, 0x06u, 0xe2u, 0x68u, 0x35u, 0xa0u, 0x1au, 0xf0u, 0x50u, 0x78u, 0x53u, 0x3cu, 0xc2u, 0x5fu,
        0x2fu, 0x39u, 0x57u, 0x3cu, 0x04u, 0xb6u, 0x32u, 0xf6u, 0x2fu, 0x68u, 0xc2u, 0x94u, 0xabu, 0x31u, 0xf2u, 0xa3u,
        0xe2u, 0xa1u, 0xa0u, 0xd8u, 0xc2u, 0xbeu, 0x51u,
    };
    CLAIM("55 bytes, the most that leave room for the length in their block, hash as published",
          has_hash(ONE_BLOCK, sizeof ONE_BLOCK, "6595a2ef537a69ba8583dfbf7f5bec0ab1f93ce4c8ee1916eff44a93af5749c4"));

    // NIST CAVP shabytetestvectors.zip, SHA256ShortMsg.rsp, Len = 504
    static const uint8_t FULL_BLOCK[63] = {
        0xe2u, 0xf7u, 0x6eu, 0x97u, 0x60u, 0x6au, 0x87u, 0x2eu, 0x31u, 0x74u, 0x39u, 0xf1u, 0xa0u, 0x3fu, 0xcdu, 0x92u,
        0xe6u, 0x32u, 0xe5u, 0xbdu, 0x4eu, 0x7cu, 0xbcu, 0x4eu, 0x97u, 0xf1u, 0xafu, 0xc1u, 0x9au, 0x16u, 0xfdu, 0xe9u,
        0x2du, 0x77u, 0xcbu, 0xe5u, 0x46u, 0x41u, 0x6bu, 0x51u, 0x64u, 0x0cu, 0xddu, 0xb9u, 0x2au, 0xf9u, 0x96u, 0x53u,
        0x4du, 0xfdu, 0x81u, 0xedu, 0xb1u, 0x7cu, 0x44u, 0x24u, 0xcfu, 0x1au, 0xc4u, 0xd7u, 0x5au, 0xceu, 0xebu,
    };
    CLAIM("63 bytes, after which the end mark fills the block to its last byte, hash as published",
          has_hash(FULL_BLOCK, sizeof FULL_BLOCK, "18041bd4665083001fba8c5411d2d748e8abbfdcdfd9218cb02b68a78e7d4c23"));

    // NIST example SHA256.pdf, two-block message
    static const char TWO_BLOCKS[] = "abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq";
    CLAIM("56 bytes, the fewest that need a block more for the length, hash as published",
          has_hash(TWO_BLOCKS, 56u, "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1"));

    // RFC 6234, section 8.5, SHA256 test 3
    static uint8_t letters[MILLION];
    (void)memset(letters, 'a', sizeof letters);
    CLAIM("a million letters a, added in one call, hash as published",
          has_hash(letters, sizeof letters, "cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0"));
}

void claims_sha256_two_pieces(void)
{
    uint8_t data[PIECES_BYTES];
    for (size_t i = 0u; i < PIECES_BYTES; ++i) { data[i] = any_byte(); }
    sha256_t whole;
    sha256_start(&whole);
    sha256_add(&whole, data, PIECES_BYTES);

    // behind the first byte, so that the second piece is longer than a block, and at the end of the block and one byte to each side
    const size_t cuts[4] = { 1u, 63u, 64u, 65u };
    for (size_t i = 0u; i < 4u; ++i) {
        const size_t cut = cuts[i];
        sha256_t pieces;
        sha256_start(&pieces);
        sha256_add(&pieces, data, cut);
        sha256_add(&pieces, NULL, 0u);
        sha256_add(&pieces, &data[cut], PIECES_BYTES - cut);
        CLAIM("two pieces count the bytes as one does", pieces.byte_count == whole.byte_count);
        CLAIM("two pieces give the hash words that one gives", memcmp(pieces.words, whole.words, sizeof whole.words) == 0);
        CLAIM("two pieces leave the bytes waiting that one leaves", memcmp(pieces.block, whole.block, PIECES_BYTES % 64u) == 0);
    }
}
