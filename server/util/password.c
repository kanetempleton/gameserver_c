/*  password.c
    SHA-256, HMAC-SHA256 and PBKDF2-HMAC-SHA256, plus the hash string format
    used for player passwords. SHA-256 follows FIPS 180-4.
*/

#include "password.h"
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define PBKDF2_ITERATIONS 60000
#define SALT_BYTES 16
#define HASH_BYTES 32
#define HASH_PREFIX "$pbkdf2-sha256$"

/* ---------------------------------------------------------------- SHA-256 */

typedef struct {
    uint32_t state[8];
    uint64_t length;      /* total bytes hashed */
    uint8_t block[64];
    size_t used;          /* bytes currently in block */
} Sha256;

static const uint32_t K[64] = {
    0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5,
    0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
    0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
    0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
    0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
    0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
    0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
    0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2
};

#define ROTR(x, n) (((x) >> (n)) | ((x) << (32 - (n))))

static void sha256_compress(Sha256* s, const uint8_t* p) {
    uint32_t w[64], a, b, c, d, e, f, g, h;
    for (int i = 0; i < 16; i++)
        w[i] = (uint32_t)p[i * 4] << 24 | (uint32_t)p[i * 4 + 1] << 16 | (uint32_t)p[i * 4 + 2] << 8 | p[i * 4 + 3];
    for (int i = 16; i < 64; i++) {
        uint32_t s0 = ROTR(w[i - 15], 7) ^ ROTR(w[i - 15], 18) ^ (w[i - 15] >> 3);
        uint32_t s1 = ROTR(w[i - 2], 17) ^ ROTR(w[i - 2], 19) ^ (w[i - 2] >> 10);
        w[i] = w[i - 16] + s0 + w[i - 7] + s1;
    }
    a = s->state[0]; b = s->state[1]; c = s->state[2]; d = s->state[3];
    e = s->state[4]; f = s->state[5]; g = s->state[6]; h = s->state[7];
    for (int i = 0; i < 64; i++) {
        uint32_t t1 = h + (ROTR(e, 6) ^ ROTR(e, 11) ^ ROTR(e, 25)) + ((e & f) ^ (~e & g)) + K[i] + w[i];
        uint32_t t2 = (ROTR(a, 2) ^ ROTR(a, 13) ^ ROTR(a, 22)) + ((a & b) ^ (a & c) ^ (b & c));
        h = g; g = f; f = e; e = d + t1;
        d = c; c = b; b = a; a = t1 + t2;
    }
    s->state[0] += a; s->state[1] += b; s->state[2] += c; s->state[3] += d;
    s->state[4] += e; s->state[5] += f; s->state[6] += g; s->state[7] += h;
}

static void sha256_init(Sha256* s) {
    static const uint32_t init[8] = {
        0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19
    };
    memcpy(s->state, init, sizeof(init));
    s->length = 0;
    s->used = 0;
}

static void sha256_update(Sha256* s, const uint8_t* data, size_t len) {
    s->length += len;
    while (len > 0) {
        size_t take = 64 - s->used;
        if (take > len) take = len;
        memcpy(s->block + s->used, data, take);
        s->used += take;
        data += take;
        len -= take;
        if (s->used == 64) {
            sha256_compress(s, s->block);
            s->used = 0;
        }
    }
}

static void sha256_final(Sha256* s, uint8_t out[32]) {
    uint64_t bits = s->length * 8;
    uint8_t pad = 0x80;
    sha256_update(s, &pad, 1);
    pad = 0;
    while (s->used != 56)
        sha256_update(s, &pad, 1);
    uint8_t len[8];
    for (int i = 0; i < 8; i++)
        len[i] = (uint8_t)(bits >> (56 - 8 * i));
    sha256_update(s, len, 8);
    for (int i = 0; i < 8; i++) {
        out[i * 4] = (uint8_t)(s->state[i] >> 24);
        out[i * 4 + 1] = (uint8_t)(s->state[i] >> 16);
        out[i * 4 + 2] = (uint8_t)(s->state[i] >> 8);
        out[i * 4 + 3] = (uint8_t)(s->state[i]);
    }
}

/* ------------------------------------------------------------ HMAC/PBKDF2 */

/* Pre-hashed HMAC key pads, so PBKDF2 doesn't redo them every iteration. */
typedef struct {
    Sha256 inner, outer;
} HmacKey;

static void hmac_key(HmacKey* hk, const uint8_t* key, size_t keylen) {
    uint8_t k[64] = {0}, ipad[64], opad[64];
    if (keylen > 64) {
        Sha256 t;
        sha256_init(&t);
        sha256_update(&t, key, keylen);
        sha256_final(&t, k);
    } else {
        memcpy(k, key, keylen);
    }
    for (int i = 0; i < 64; i++) {
        ipad[i] = k[i] ^ 0x36;
        opad[i] = k[i] ^ 0x5c;
    }
    sha256_init(&hk->inner);
    sha256_update(&hk->inner, ipad, 64);
    sha256_init(&hk->outer);
    sha256_update(&hk->outer, opad, 64);
}

static void hmac(const HmacKey* hk, const uint8_t* msg, size_t len, uint8_t out[32]) {
    Sha256 s = hk->inner;
    uint8_t inner[32];
    sha256_update(&s, msg, len);
    sha256_final(&s, inner);
    s = hk->outer;
    sha256_update(&s, inner, 32);
    sha256_final(&s, out);
}

/* PBKDF2-HMAC-SHA256 producing exactly one 32-byte block. */
static void pbkdf2(const char* password, const uint8_t* salt, size_t saltlen, int iterations, uint8_t out[32]) {
    HmacKey hk;
    uint8_t buf[SALT_BYTES + 4], u[32];
    hmac_key(&hk, (const uint8_t*)password, strlen(password));
    memcpy(buf, salt, saltlen);
    buf[saltlen] = 0; buf[saltlen + 1] = 0; buf[saltlen + 2] = 0; buf[saltlen + 3] = 1;
    hmac(&hk, buf, saltlen + 4, u);
    memcpy(out, u, 32);
    for (int i = 1; i < iterations; i++) {
        hmac(&hk, u, 32, u);
        for (int j = 0; j < 32; j++)
            out[j] ^= u[j];
    }
}

/* ---------------------------------------------------------------- helpers */

static void to_hex(const uint8_t* in, size_t len, char* out) {
    static const char digits[] = "0123456789abcdef";
    for (size_t i = 0; i < len; i++) {
        out[i * 2] = digits[in[i] >> 4];
        out[i * 2 + 1] = digits[in[i] & 15];
    }
    out[len * 2] = '\0';
}

static int from_hex(const char* in, uint8_t* out, size_t len) {
    for (size_t i = 0; i < len; i++) {
        unsigned int byte;
        if (sscanf(in + i * 2, "%2x", &byte) != 1)
            return -1;
        out[i] = (uint8_t)byte;
    }
    return 0;
}

static int random_bytes(uint8_t* out, size_t len) {
    FILE* f = fopen("/dev/urandom", "rb");
    if (f == NULL)
        return -1;
    size_t got = fread(out, 1, len, f);
    fclose(f);
    return got == len ? 0 : -1;
}

/* ------------------------------------------------------------------ public */

int password_is_hash(const char* stored) {
    return strncmp(stored, HASH_PREFIX, strlen(HASH_PREFIX)) == 0;
}

int password_hash(const char* password, char* out) {
    uint8_t salt[SALT_BYTES], hash[HASH_BYTES];
    char salthex[SALT_BYTES * 2 + 1], hashhex[HASH_BYTES * 2 + 1];
    if (random_bytes(salt, SALT_BYTES) != 0)
        return -1;
    pbkdf2(password, salt, SALT_BYTES, PBKDF2_ITERATIONS, hash);
    to_hex(salt, SALT_BYTES, salthex);
    to_hex(hash, HASH_BYTES, hashhex);
    snprintf(out, PASSWORD_HASH_MAX, "%s%d$%s$%s", HASH_PREFIX, PBKDF2_ITERATIONS, salthex, hashhex);
    return 0;
}

int password_verify(const char* password, const char* stored) {
    if (!password_is_hash(stored))
        return 0;
    const char* p = stored + strlen(HASH_PREFIX);
    char* end;
    long iterations = strtol(p, &end, 10);
    if (*end != '$' || iterations < 1 || iterations > 10000000)
        return 0;
    const char* salthex = end + 1;
    const char* dollar = strchr(salthex, '$');
    if (dollar == NULL || dollar - salthex != SALT_BYTES * 2)
        return 0;
    const char* hashhex = dollar + 1;
    if (strlen(hashhex) < HASH_BYTES * 2)
        return 0;

    uint8_t salt[SALT_BYTES], expected[HASH_BYTES], actual[HASH_BYTES];
    if (from_hex(salthex, salt, SALT_BYTES) != 0 || from_hex(hashhex, expected, HASH_BYTES) != 0)
        return 0;
    pbkdf2(password, salt, SALT_BYTES, (int)iterations, actual);

    /* constant-time compare */
    uint8_t diff = 0;
    for (int i = 0; i < HASH_BYTES; i++)
        diff |= actual[i] ^ expected[i];
    return diff == 0;
}
