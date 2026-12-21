/* db.h - SQLite storage and the booking rules (capacity, payment, cancellation). */
#ifndef DB_H
#define DB_H

#include <sqlite3.h>

/* Current Kolkata time in the same text format as shows.starts_at. */
#define SQL_NOW_IST "strftime('%Y-%m-%dT%H:%M','now','+330 minutes')"

typedef enum {
    DB_OK = 0,
    DB_ERR,          /* internal / SQLite failure */
    DB_INVALID,      /* bad argument (e.g. quantity out of range) */
    DB_NOT_FOUND,    /* no such show / booking (or not yours) */
    DB_NOT_BOOKABLE, /* show is hidden, cancelled, past, or not native */
    DB_SOLD_OUT,     /* not enough seats left */
    DB_BAD_STATE     /* action not allowed in the booking's current state */
} DbStatus;

typedef struct {
    long long id;
    char reference[16];
    long long total_paise;
} NewBooking;

/* Opens (creating if needed) the database and applies schema_path. NULL on failure. */
sqlite3 *db_open(const char *path, const char *schema_path);
/* Loads seed_path if the shows and venues tables are empty. Returns 1 if seeded, 0 if not, -1 on error. */
int db_seed_if_empty(sqlite3 *db, const char *seed_path);

/* Creates the single admin, or updates it if one exists. Returns 0 on success. */
int db_set_admin(sqlite3 *db, const char *name, const char *phone, const char *password);
/* 1 if an admin user exists. */
int db_has_admin(sqlite3 *db);

/* Books seats in one transaction. user_id 0 means guest. email may be NULL. */
DbStatus db_book(sqlite3 *db, long long show_id, long long user_id, int quantity,
                 const char *name, const char *phone, const char *email, NewBooking *out);
/* Cancels an active booking and returns its seats. owner_user_id > 0 is the customer path
 * (must own it and it must be unpaid); 0 is the admin path (any active booking). */
DbStatus db_cancel_booking(sqlite3 *db, long long booking_id, long long owner_user_id);
DbStatus db_mark_paid(sqlite3 *db, long long booking_id);
DbStatus db_mark_refunded(sqlite3 *db, long long booking_id);

/* Parameterised query helpers. `types` has one char per ?N parameter:
 *   'i' integer (pass long long), 'I' integer where <= 0 binds NULL, 's' text (NULL binds NULL).
 * db_json returns malloc'd text of column 0 of the first row (NULL if none); caller frees.
 * db_int returns column 0 as an integer, or -1 if no row. db_exec returns rows changed, or -1. */
char *db_json(sqlite3 *db, const char *sql, const char *types, ...);
long long db_int(sqlite3 *db, const char *sql, const char *types, ...);
int db_exec(sqlite3 *db, const char *sql, const char *types, ...);

#endif
