/* util.c - validation, randomness and password hashing helpers. */
#include "util.h"

#include <openssl/crypto.h>
#include <openssl/evp.h>
#include <openssl/rand.h>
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

int random_hex(char *out, size_t nbytes)
{
    unsigned char buf[64];
    if (nbytes > sizeof buf || RAND_bytes(buf, (int)nbytes) != 1) return -1;
    to_hex(buf, nbytes, out);
    return 0;
}

/* Picks from an alphabet without look-alike characters (no 0/O, 1/I). */
static int random_from(const char *alphabet, char *out, size_t len)
{
    size_t a = strlen(alphabet);
    unsigned char buf[64];
    if (len > sizeof buf || RAND_bytes(buf, (int)len) != 1) return -1;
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
    return PKCS5_PBKDF2_HMAC(password, (int)strlen(password), salt, SALT_BYTES, iterations,
                             EVP_sha256(), HASH_BYTES, key) == 1 ? 0 : -1;
}

int password_hash(const char *password, char *out, size_t outsz)
{
    unsigned char salt[SALT_BYTES], key[HASH_BYTES];
    char salt_hex[2 * SALT_BYTES + 1], key_hex[2 * HASH_BYTES + 1];
    if (RAND_bytes(salt, SALT_BYTES) != 1) return -1;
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
    return CRYPTO_memcmp(key, expected, HASH_BYTES) == 0;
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
