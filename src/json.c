/* json.c - flat JSON object parser (see json.h for the limits). */
#include "json.h"

#include <stdlib.h>
#include <string.h>

static const char *ws(const char *p)
{
    while (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r') p++;
    return p;
}

static int hex4(const char *p, unsigned *out)
{
    unsigned v = 0;
    for (int i = 0; i < 4; i++) {
        char c = p[i];
        unsigned d;
        if (c >= '0' && c <= '9') d = c - '0';
        else if (c >= 'a' && c <= 'f') d = c - 'a' + 10;
        else if (c >= 'A' && c <= 'F') d = c - 'A' + 10;
        else return 0;
        v = v * 16 + d;
    }
    *out = v;
    return 1;
}

static int utf8_put(char *w, unsigned cp)
{
    if (cp < 0x80) { w[0] = (char)cp; return 1; }
    if (cp < 0x800) { w[0] = (char)(0xC0 | cp >> 6); w[1] = (char)(0x80 | (cp & 63)); return 2; }
    if (cp < 0x10000) {
        w[0] = (char)(0xE0 | cp >> 12); w[1] = (char)(0x80 | ((cp >> 6) & 63));
        w[2] = (char)(0x80 | (cp & 63)); return 3;
    }
    w[0] = (char)(0xF0 | cp >> 18); w[1] = (char)(0x80 | ((cp >> 12) & 63));
    w[2] = (char)(0x80 | ((cp >> 6) & 63)); w[3] = (char)(0x80 | (cp & 63));
    return 4;
}

/* Parses a JSON string at *pp into a new malloc'd UTF-8 buffer. Decoded text is never
 * longer than the source, so strlen(source) bounds the buffer. */
static int parse_string(const char **pp, char **out)
{
    const char *p = *pp;
    if (*p != '"') return -1;
    p++;
    char *buf = malloc(strlen(p) + 1), *w = buf;
    if (!buf) return -1;
    while (*p && *p != '"') {
        unsigned char c = (unsigned char)*p++;
        if (c < 0x20) goto fail;
        if (c != '\\') { *w++ = (char)c; continue; }
        c = (unsigned char)*p++;
        switch (c) {
        case '"': case '\\': case '/': *w++ = (char)c; break;
        case 'b': *w++ = '\b'; break;
        case 'f': *w++ = '\f'; break;
        case 'n': *w++ = '\n'; break;
        case 'r': *w++ = '\r'; break;
        case 't': *w++ = '\t'; break;
        case 'u': {
            unsigned cp, lo;
            if (!hex4(p, &cp)) goto fail;
            p += 4;
            if (cp >= 0xD800 && cp < 0xDC00) {          /* high surrogate: needs a low one */
                if (p[0] != '\\' || p[1] != 'u' || !hex4(p + 2, &lo) || lo < 0xDC00 || lo > 0xDFFF)
                    goto fail;
                p += 6;
                cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
            } else if ((cp >= 0xDC00 && cp < 0xE000) || cp == 0) {
                goto fail;
            }
            w += utf8_put(w, cp);
            break;
        }
        default: goto fail;
        }
    }
    if (*p != '"') goto fail;
    *w = '\0';
    *pp = p + 1;
    *out = buf;
    return 0;
fail:
    free(buf);
    return -1;
}

static int parse_value(const char **pp, JsonField *f)
{
    const char *p = *pp;
    if (*p == '"') {
        f->kind = 1;
        if (parse_string(&p, &f->str)) return -1;
    } else if (*p == '-' || (*p >= '0' && *p <= '9')) {
        const char *q = p + (*p == '-');
        while (*q >= '0' && *q <= '9') q++;
        if (q == p || q - p > 15 || (*p == '-' && q == p + 1)) return -1;
        f->kind = 2;
        f->num = strtoll(p, NULL, 10);
        p = q;
        if (*p == '.' || *p == 'e' || *p == 'E') return -1; /* fractions unsupported */
    } else if (strncmp(p, "true", 4) == 0) { p += 4; f->kind = 0; }
    else if (strncmp(p, "false", 5) == 0) { p += 5; f->kind = 0; }
    else if (strncmp(p, "null", 4) == 0) { p += 4; f->kind = 0; }
    else return -1;
    *pp = p;
    return 0;
}

int json_parse(JsonObj *o, const char *text)
{
    memset(o, 0, sizeof *o);
    const char *p = ws(text);
    if (*p++ != '{') return -1;
    p = ws(p);
    if (*p == '}') return *ws(p + 1) == '\0' ? 0 : -1;
    for (;;) {
        if (o->n >= JSON_MAX_FIELDS) return -1;
        JsonField *f = &o->f[o->n];
        char *key = NULL;
        p = ws(p);
        if (parse_string(&p, &key)) return -1;
        int too_long = strlen(key) >= sizeof f->key;
        if (!too_long) strcpy(f->key, key);
        free(key);
        if (too_long) return -1;
        o->n++; /* counted before the value so json_free releases a partial string */
        p = ws(p);
        if (*p++ != ':') return -1;
        p = ws(p);
        if (parse_value(&p, f)) return -1;
        p = ws(p);
        if (*p == ',') { p++; continue; }
        if (*p == '}') return *ws(p + 1) == '\0' ? 0 : -1;
        return -1;
    }
}

void json_free(JsonObj *o)
{
    for (int i = 0; i < o->n; i++) free(o->f[i].str);
    o->n = 0;
}

static const JsonField *find(const JsonObj *o, const char *key)
{
    for (int i = 0; i < o->n; i++)
        if (strcmp(o->f[i].key, key) == 0) return &o->f[i];
    return NULL;
}

const char *json_str(const JsonObj *o, const char *key)
{
    const JsonField *f = find(o, key);
    return f && f->kind == 1 ? f->str : NULL;
}

int json_int(const JsonObj *o, const char *key, long long *out)
{
    const JsonField *f = find(o, key);
    if (!f || f->kind != 2) return 0;
    *out = f->num;
    return 1;
}
