/* util.h - validation, randomness and password hashing helpers. */
#ifndef UTIL_H
#define UTIL_H

#include <stddef.h>

/* Indian mobile: exactly 10 digits, first digit 6-9. */
int valid_phone(const char *s);
/* Basic email shape check (one '@', a dot in the domain, no spaces). */
int valid_email(const char *s);
/* 1 if s is non-NULL and strlen(s) is within [min, max]. */
int valid_len(const char *s, size_t min, size_t max);

/* Fill out with 2*nbytes lowercase hex chars plus NUL. Returns 0 on success. */
int random_hex(char *out, size_t nbytes);
/* Booking reference like "TK-7F3KQ9XA". out must hold 12 bytes. */
int random_reference(char *out);
/* Random alphanumeric password of the given length (out holds len+1). */
int random_password(char *out, size_t len);

/* PBKDF2-HMAC-SHA256. Stored format: pbkdf2$iterations$salthex$hashhex. */
int password_hash(const char *password, char *out, size_t outsz);
int password_verify(const char *password, const char *stored);

/* Reads a whole file into a NUL-terminated malloc'd buffer (NULL on failure). len may be NULL. */
char *read_file(const char *path, size_t *len);

#endif
