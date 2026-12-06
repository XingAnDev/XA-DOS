#include "xa_sha256.h"
#include <assert.h>
#include <stdint.h>
#include <stdio.h>

static void expect_hex(const uint8_t digest[32], const char *expected) {
    static const char hex[] = "0123456789abcdef";
    char actual[65];
    for (size_t i = 0; i < 32u; ++i) {
        actual[i * 2u] = hex[digest[i] >> 4];
        actual[i * 2u + 1u] = hex[digest[i] & 15u];
    }
    actual[64] = '\0';
    for (size_t i = 0; i < 65u; ++i) assert(actual[i] == expected[i]);
}

int main(void) {
    uint8_t digest[32];
    xa_sha256_compute(NULL, 0u, digest);
    expect_hex(digest, "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
    xa_sha256_compute("abc", 3u, digest);
    expect_hex(digest, "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
    xa_sha256_compute("123456789", 9u, digest);
    expect_hex(digest, "15e2b0d3c33891ebb0f1ef609ec419420c20e320ce94c65fbc8c3312448eb225");
    puts("SHA-256 known-answer tests: PASS");
    return 0;
}
