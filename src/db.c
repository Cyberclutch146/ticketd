/* db.c - SQLite storage and the booking rules. All SQL is parameterised. */
#include "db.h"

#include "util.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define NOW_IST "strftime('%Y-%m-%dT%H:%M','now','+330 minutes')"

static int run(sqlite3 *db, const char *sql)
{
    return sqlite3_exec(db, sql, NULL, NULL, NULL) == SQLITE_OK ? 0 : -1;
}

static char *read_file(const char *path)
{
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    rewind(f);
    char *buf = n >= 0 ? malloc((size_t)n + 1) : NULL;
    if (buf && fread(buf, 1, (size_t)n, f) == (size_t)n) buf[n] = '\0';
    else { free(buf); buf = NULL; }
    fclose(f);
    return buf;
}

static int run_file(sqlite3 *db, const char *path)
{
    char *sql = read_file(path);
    if (!sql) { fprintf(stderr, "cannot read %s\n", path); return -1; }
    char *err = NULL;
    int rc = sqlite3_exec(db, sql, NULL, NULL, &err);
    if (rc != SQLITE_OK) fprintf(stderr, "%s: %s\n", path, err ? err : "error");
    sqlite3_free(err);
    free(sql);
    return rc == SQLITE_OK ? 0 : -1;
}

static long long scalar(sqlite3 *db, const char *sql)
{
    sqlite3_stmt *s;
    long long v = -1;
    if (sqlite3_prepare_v2(db, sql, -1, &s, NULL) != SQLITE_OK) return -1;
    if (sqlite3_step(s) == SQLITE_ROW) v = sqlite3_column_int64(s, 0);
    sqlite3_finalize(s);
    return v;
}

sqlite3 *db_open(const char *path, const char *schema_path)
{
    sqlite3 *db;
    if (sqlite3_open(path, &db) != SQLITE_OK) { sqlite3_close(db); return NULL; }
    sqlite3_busy_timeout(db, 5000); /* wait for other writers instead of failing */
    if (run(db, "PRAGMA foreign_keys=ON") || run_file(db, schema_path)) {
        sqlite3_close(db);
        return NULL;
    }
    return db;
}

int db_seed_if_empty(sqlite3 *db, const char *seed_path)
{
    if (scalar(db, "SELECT (SELECT count(*) FROM shows) + (SELECT count(*) FROM venues)") != 0)
        return 0;
    return run_file(db, seed_path) == 0 ? 1 : -1;
}

int db_has_admin(sqlite3 *db)
{
    return scalar(db, "SELECT count(*) FROM users WHERE role='admin'") > 0;
}

int db_set_admin(sqlite3 *db, const char *name, const char *phone, const char *password)
{
    char hash[160];
    if (password_hash(password, hash, sizeof hash)) return -1;
    int rc = -1;
    sqlite3_stmt *s = NULL;
    const char *sql = db_has_admin(db)
        ? "UPDATE users SET name=?1, phone=?2, password_hash=?3 WHERE role='admin'"
        : "INSERT INTO users (name, phone, password_hash, role) VALUES (?1, ?2, ?3, 'admin')";
    if (sqlite3_prepare_v2(db, sql, -1, &s, NULL) == SQLITE_OK) {
        sqlite3_bind_text(s, 1, name, -1, SQLITE_STATIC);
        sqlite3_bind_text(s, 2, phone, -1, SQLITE_STATIC);
        sqlite3_bind_text(s, 3, hash, -1, SQLITE_STATIC);
        rc = sqlite3_step(s) == SQLITE_DONE ? 0 : -1;
    }
    sqlite3_finalize(s);
    return rc;
}

/* ---- bookings ---------------------------------------------------------- */

/* Runs a single-row-changing UPDATE with up to two integer params; true if a row changed. */
static int update_one(sqlite3 *db, const char *sql, long long a, long long b)
{
    sqlite3_stmt *s;
    int changed = 0;
    if (sqlite3_prepare_v2(db, sql, -1, &s, NULL) != SQLITE_OK) return -1;
    sqlite3_bind_int64(s, 1, a);
    if (sqlite3_bind_parameter_count(s) > 1) sqlite3_bind_int64(s, 2, b);
    if (sqlite3_step(s) != SQLITE_DONE) { sqlite3_finalize(s); return -1; }
    changed = sqlite3_changes(db);
    sqlite3_finalize(s);
    return changed;
}

/* Inserts the booking row, retrying if the random reference collides. */
static int insert_booking(sqlite3 *db, long long show_id, long long user_id, int qty,
                          long long total, const char *name, const char *phone,
                          const char *email, NewBooking *out)
{
    const char *sql =
        "INSERT INTO bookings (reference, user_id, show_id, quantity, total_paise,"
        " customer_name, customer_phone, customer_email) VALUES (?,?,?,?,?,?,?,?)";
    for (int attempt = 0; attempt < 5; attempt++) {
        sqlite3_stmt *s;
        if (random_reference(out->reference)) return -1;
        if (sqlite3_prepare_v2(db, sql, -1, &s, NULL) != SQLITE_OK) return -1;
        sqlite3_bind_text(s, 1, out->reference, -1, SQLITE_STATIC);
        if (user_id > 0) sqlite3_bind_int64(s, 2, user_id); else sqlite3_bind_null(s, 2);
        sqlite3_bind_int64(s, 3, show_id);
        sqlite3_bind_int(s, 4, qty);
        sqlite3_bind_int64(s, 5, total);
        sqlite3_bind_text(s, 6, name, -1, SQLITE_STATIC);
        sqlite3_bind_text(s, 7, phone, -1, SQLITE_STATIC);
        if (email && *email) sqlite3_bind_text(s, 8, email, -1, SQLITE_STATIC);
        else sqlite3_bind_null(s, 8);
        int rc = sqlite3_step(s);
        sqlite3_finalize(s);
        if (rc == SQLITE_DONE) { out->id = sqlite3_last_insert_rowid(db); return 0; }
        if (rc != SQLITE_CONSTRAINT) return -1;
    }
    return -1;
}

DbStatus db_book(sqlite3 *db, long long show_id, long long user_id, int quantity,
                 const char *name, const char *phone, const char *email, NewBooking *out)
{
    if (quantity < 1 || quantity > 10) return DB_INVALID;

    /* IMMEDIATE takes the write lock now, so the seat check and the update
     * below cannot interleave with another booking. */
    if (run(db, "BEGIN IMMEDIATE")) return DB_ERR;
    DbStatus st = DB_ERR;
    sqlite3_stmt *s = NULL;

    if (sqlite3_prepare_v2(db,
            "SELECT price_paise, status = 'published' AND booking_mode = 'native'"
            " AND starts_at >= " NOW_IST " FROM shows WHERE id = ?",
            -1, &s, NULL) != SQLITE_OK) goto done;
    sqlite3_bind_int64(s, 1, show_id);
    int rc = sqlite3_step(s);
    if (rc == SQLITE_DONE) { st = DB_NOT_FOUND; goto done; }
    if (rc != SQLITE_ROW) goto done;
    long long price = sqlite3_column_int64(s, 0);
    int bookable = sqlite3_column_int(s, 1);
    sqlite3_finalize(s);
    s = NULL;
    if (!bookable) { st = DB_NOT_BOOKABLE; goto done; }

    int changed = update_one(db,
        "UPDATE shows SET tickets_sold = tickets_sold + ?2 WHERE id = ?1"
        " AND tickets_sold + ?2 <= capacity", show_id, quantity);
    if (changed < 0) goto done;
    if (changed == 0) { st = DB_SOLD_OUT; goto done; }

    out->total_paise = price * quantity;
    if (insert_booking(db, show_id, user_id, quantity, out->total_paise, name, phone, email, out))
        goto done;
    st = DB_OK;

done:
    sqlite3_finalize(s);
    if (run(db, st == DB_OK ? "COMMIT" : "ROLLBACK") && st == DB_OK) st = DB_ERR;
    return st;
}

DbStatus db_cancel_booking(sqlite3 *db, long long booking_id, long long owner_user_id)
{
    if (run(db, "BEGIN IMMEDIATE")) return DB_ERR;
    DbStatus st = DB_ERR;
    sqlite3_stmt *s = NULL;

    if (sqlite3_prepare_v2(db,
            "SELECT show_id, quantity, booking_status, payment_status, user_id"
            " FROM bookings WHERE id = ?", -1, &s, NULL) != SQLITE_OK) goto done;
    sqlite3_bind_int64(s, 1, booking_id);
    int rc = sqlite3_step(s);
    if (rc == SQLITE_DONE) { st = DB_NOT_FOUND; goto done; }
    if (rc != SQLITE_ROW) goto done;
    long long show_id = sqlite3_column_int64(s, 0);
    int qty = sqlite3_column_int(s, 1);
    int active = strcmp((const char *)sqlite3_column_text(s, 2), "active") == 0;
    int unpaid = strcmp((const char *)sqlite3_column_text(s, 3), "unpaid") == 0;
    long long owner = sqlite3_column_int64(s, 4); /* NULL (guest) reads as 0 */
    sqlite3_finalize(s);
    s = NULL;

    if (owner_user_id > 0 && owner != owner_user_id) { st = DB_NOT_FOUND; goto done; }
    if (!active || (owner_user_id > 0 && !unpaid)) { st = DB_BAD_STATE; goto done; }

    if (update_one(db, "UPDATE bookings SET booking_status = 'cancelled' WHERE id = ?",
                   booking_id, 0) != 1) goto done;
    if (update_one(db, "UPDATE shows SET tickets_sold = tickets_sold - ?2 WHERE id = ?1",
                   show_id, qty) != 1) goto done;
    st = DB_OK;

done:
    sqlite3_finalize(s);
    if (run(db, st == DB_OK ? "COMMIT" : "ROLLBACK") && st == DB_OK) st = DB_ERR;
    return st;
}

/* One atomic UPDATE whose WHERE clause is the state check: no read-then-write gap. */
static DbStatus guarded_update(sqlite3 *db, const char *sql, long long id)
{
    int changed = update_one(db, sql, id, 0);
    if (changed < 0) return DB_ERR;
    return changed == 1 ? DB_OK : DB_BAD_STATE;
}

DbStatus db_mark_paid(sqlite3 *db, long long booking_id)
{
    DbStatus st = guarded_update(db,
        "UPDATE bookings SET payment_status = 'paid', paid_at = datetime('now')"
        " WHERE id = ? AND payment_status = 'unpaid' AND booking_status = 'active'", booking_id);
    if (st == DB_BAD_STATE &&
        update_one(db, "UPDATE bookings SET id = id WHERE id = ?", booking_id, 0) == 0)
        return DB_NOT_FOUND;
    return st;
}

DbStatus db_mark_refunded(sqlite3 *db, long long booking_id)
{
    DbStatus st = guarded_update(db,
        "UPDATE bookings SET payment_status = 'refunded' WHERE id = ? AND payment_status = 'paid'",
        booking_id);
    if (st == DB_BAD_STATE &&
        update_one(db, "UPDATE bookings SET id = id WHERE id = ?", booking_id, 0) == 0)
        return DB_NOT_FOUND;
    return st;
}
