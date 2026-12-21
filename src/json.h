/* json.h - tiny parser for flat JSON request bodies like {"a":"x","b":3}.
 * shortcut: no nested objects/arrays and no fractional numbers; every API body is flat.
 * Upgrade to a real JSON library if the API ever takes nested input. */
#ifndef JSON_H
#define JSON_H

#define JSON_MAX_FIELDS 16

typedef struct {
    char key[32];
    char *str;      /* set for string values */
    long long num;  /* set for integer values */
    int kind;       /* 0 = null/bool (treated as absent), 1 = string, 2 = integer */
} JsonField;

typedef struct {
    JsonField f[JSON_MAX_FIELDS];
    int n;
} JsonObj;

/* Parses text into o. Returns 0 on success, -1 on any syntax error. Always call json_free. */
int json_parse(JsonObj *o, const char *text);
void json_free(JsonObj *o);
/* String value, or NULL if the key is missing or not a string. */
const char *json_str(const JsonObj *o, const char *key);
/* 1 and *out set if the key holds an integer, else 0. */
int json_int(const JsonObj *o, const char *key, long long *out);

#endif
