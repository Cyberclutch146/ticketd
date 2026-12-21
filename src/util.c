/* util.c - validation, randomness and password hashing helpers. */
#include "util.h"

#ifdef _WIN32 /* Windows build: the OS crypto API (CNG), so no OpenSSL DLLs are needed */
#include <windows.h>
#include <bcrypt.h>
#else
#include <openssl/crypto.h>
#include <openssl/evp.h>
#include <openssl/rand.h>
#endif
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define PBKDF2_ITERATIONS 100000
#define SALT_BYTES 16
#define HASH_BYTES 32

int valid_len(const char *s, size_t min, size_t max)
{
    if (!s) return 0;
    size_t n = 0; /* count characters, not bytes: a Bengali letter is 3 bytes, and the DB CHECKs count characters */
    for (const unsigned char *p = (const unsigned char *)s; *p; p++)
        if ((*p & 0xC0) != 0x80) n++;
    return n >= min && n <= max;
}

int valid_phone(const char *s)
{
    if (!s || strlen(s) != 10 || s[0] < '6' || s[0] > '9') return 0;
    for (int i = 0; i < 10; i++)
        if (s[i] < '0' || s[i] > '9') return 0;
    return 1;
}

int valid_email(const char *s)
{
    if (!valid_len(s, 3, 120)) return 0;
    const char *at = strchr(s, '@');
    if (!at || at == s || strchr(at + 1, '@')) return 0;
    const char *dot = strrchr(at, '.');
    if (!dot || dot == at + 1 || dot[1] == '\0') return 0;
    for (const char *p = s; *p; p++)
        if ((unsigned char)*p <= ' ' || *p == '<' || *p == '>' || *p == '"') return 0;
    return 1;
}

static void to_hex(const unsigned char *in, size_t n, char *out)
{
    static const char digits[] = "0123456789abcdef";
    for (size_t i = 0; i < n; i++) {
        out[2 * i] = digits[in[i] >> 4];
        out[2 * i + 1] = digits[in[i] & 15];
    }
    out[2 * n] = '\0';
}

static int from_hex(const char *in, unsigned char *out, size_t n)
{
    for (size_t i = 0; i < n; i++) {
        unsigned v = 0;
        for (int k = 0; k < 2; k++) {
            char c = in[2 * i + k];
            unsigned d;
            if (c >= '0' && c <= '9') d = c - '0';
            else if (c >= 'a' && c <= 'f') d = c - 'a' + 10;
            else return -1;
            v = v * 16 + d;
        }
        out[i] = (unsigned char)v;
    }
    return 0;
}

/* Platform crypto: secure random bytes, PBKDF2-HMAC-SHA256, constant-time compare. Same hash format on both. */
#ifdef _WIN32
static int rand_bytes(unsigned char *b, size_t n)
{
    return BCryptGenRandom(NULL, b, (ULONG)n, BCRYPT_USE_SYSTEM_PREFERRED_RNG) == 0;
}
static int pbkdf2_sha256(const char *pw, const unsigned char *salt, size_t saltlen, int iterations, unsigned char *key, size_t keylen)
{
    BCRYPT_ALG_HANDLE h;
    if (BCryptOpenAlgorithmProvider(&h, BCRYPT_SHA256_ALGORITHM, NULL, BCRYPT_ALG_HANDLE_HMAC_FLAG) != 0) return 0;
    NTSTATUS st = BCryptDeriveKeyPBKDF2(h, (PUCHAR)pw, (ULONG)strlen(pw), (PUCHAR)salt, (ULONG)saltlen, (ULONGLONG)iterations, key, (ULONG)keylen, 0);
    BCryptCloseAlgorithmProvider(h, 0);
    return st == 0;
}
static int ct_equal(const unsigned char *a, const unsigned char *b, size_t n)
{
    unsigned char d = 0;
    for (size_t i = 0; i < n; i++) d |= a[i] ^ b[i];
    return d == 0;
}
#else
static int rand_bytes(unsigned char *b, size_t n) { return RAND_bytes(b, (int)n) == 1; }
static int pbkdf2_sha256(const char *pw, const unsigned char *salt, size_t saltlen, int iterations, unsigned char *key, size_t keylen)
{
    return PKCS5_PBKDF2_HMAC(pw, (int)strlen(pw), salt, (int)saltlen, iterations, EVP_sha256(), (int)keylen, key) == 1;
}
static int ct_equal(const unsigned char *a, const unsigned char *b, size_t n) { return CRYPTO_memcmp(a, b, n) == 0; }
#endif

int random_hex(char *out, size_t nbytes)
{
    unsigned char buf[64];
    if (nbytes > sizeof buf || !rand_bytes(buf, nbytes)) return -1;
    to_hex(buf, nbytes, out);
    return 0;
}

/* Picks from an alphabet without look-alike characters (no 0/O, 1/I). */
static int random_from(const char *alphabet, char *out, size_t len)
{
    size_t a = strlen(alphabet);
    unsigned char buf[64];
    if (len > sizeof buf || !rand_bytes(buf, len)) return -1;
    /* modulo bias is negligible for a 32/56 symbol alphabet and 8-bit input */
    for (size_t i = 0; i < len; i++) out[i] = alphabet[buf[i] % a];
    out[len] = '\0';
    return 0;
}

int random_reference(char *out)
{
    strcpy(out, "TK-");
    return random_from("ABCDEFGHJKLMNPQRSTUVWXYZ23456789", out + 3, 8);
}

int random_password(char *out, size_t len)
{
    return random_from("abcdefghjkmnpqrstuvwxyzABCDEFGHJKLMNPQRSTUVWXYZ23456789", out, len);
}

static int derive(const char *password, const unsigned char *salt, int iterations,
                  unsigned char *key)
{
    return pbkdf2_sha256(password, salt, SALT_BYTES, iterations, key, HASH_BYTES) ? 0 : -1;
}

int password_hash(const char *password, char *out, size_t outsz)
{
    unsigned char salt[SALT_BYTES], key[HASH_BYTES];
    char salt_hex[2 * SALT_BYTES + 1], key_hex[2 * HASH_BYTES + 1];
    if (!rand_bytes(salt, SALT_BYTES)) return -1;
    if (derive(password, salt, PBKDF2_ITERATIONS, key) != 0) return -1;
    to_hex(salt, SALT_BYTES, salt_hex);
    to_hex(key, HASH_BYTES, key_hex);
    int n = snprintf(out, outsz, "pbkdf2$%d$%s$%s", PBKDF2_ITERATIONS, salt_hex, key_hex);
    return (n > 0 && (size_t)n < outsz) ? 0 : -1;
}

int password_verify(const char *password, const char *stored)
{
    int iterations;
    char salt_hex[2 * SALT_BYTES + 1], key_hex[2 * HASH_BYTES + 1];
    unsigned char salt[SALT_BYTES], expected[HASH_BYTES], key[HASH_BYTES];
    if (!password || !stored) return 0;
    if (sscanf(stored, "pbkdf2$%d$%32[0-9a-f]$%64[0-9a-f]", &iterations, salt_hex, key_hex) != 3)
        return 0;
    if (iterations < 1000 || iterations > 10000000) return 0;
    if (strlen(salt_hex) != 2 * SALT_BYTES || strlen(key_hex) != 2 * HASH_BYTES) return 0;
    if (from_hex(salt_hex, salt, SALT_BYTES) || from_hex(key_hex, expected, HASH_BYTES)) return 0;
    if (derive(password, salt, iterations, key) != 0) return 0;
    return ct_equal(key, expected, HASH_BYTES);
}

char *read_file(const char *path, size_t *len)
{
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    rewind(f);
    char *buf = n >= 0 ? malloc((size_t)n + 1) : NULL;
    if (buf && fread(buf, 1, (size_t)n, f) == (size_t)n) {
        buf[n] = '\0';
        if (len) *len = (size_t)n;
    } else {
        free(buf);
        buf = NULL;
    }
    fclose(f);
    return buf;
}
