/* handlers.h - the JSON API: routing, access control and request handling. */
#ifndef HANDLERS_H
#define HANDLERS_H

#include <sqlite3.h>
#include <stddef.h>

#define MAX_BODY_BYTES 16384 /* request bodies larger than this are rejected with 413 */
#define MAX_ARGS 8

typedef struct {
    const char *method;
    const char *url;          /* path only, no query string */
    const char *token;        /* session cookie value, or NULL */
    const char *content_type; /* may be NULL */
    const char *body;         /* NUL-terminated, "" when empty */
    size_t body_len;
    struct { char key[24]; char val[128]; } args[MAX_ARGS]; /* decoded query string */
    int nargs;
} Request;

typedef struct {
    int status;
    char *body;       /* malloc'd JSON, freed by the caller */
    char cookie[200]; /* Set-Cookie value, or "" */
} Reply;

void api_init(sqlite3 *db);
/* Fills rp for any /api/... request. Never returns without a status and body. */
void api_dispatch(const Request *rq, Reply *rp);

#endif
