/* auth.c - mock OTP, server-side sessions and admin login throttling. */
#include "auth.h"

#include "db.h"
#include "util.h"

#include <stdlib.h>
#include <string.h>
#include <time.h>

int auth_otp_ok(const char *otp)
{
    return otp && strcmp(otp, MOCK_OTP) == 0;
}

int auth_lookup(sqlite3 *db, const char *token, AuthUser *out)
{
    if (!token || strlen(token) != 64) return 0;
    sqlite3_stmt *s;
    int found = 0;
    if (sqlite3_prepare_v2(db,
            "SELECT u.id, u.role = 'admin' FROM sessions t JOIN users u ON u.id = t.user_id"
            " WHERE t.token = ? AND t.expires_at > datetime('now')", -1, &s, NULL) != SQLITE_OK)
        return 0;
    sqlite3_bind_text(s, 1, token, -1, SQLITE_STATIC);
    if (sqlite3_step(s) == SQLITE_ROW) {
        out->id = sqlite3_column_int64(s, 0);
        out->is_admin = sqlite3_column_int(s, 1);
        found = 1;
    }
    sqlite3_finalize(s);
    return found;
}

int auth_new_session(sqlite3 *db, long long user_id, char token_out[65])
{
    db_exec(db, "DELETE FROM sessions WHERE expires_at <= datetime('now')", "");
    if (random_hex(token_out, 32)) return -1;
    return db_exec(db, "INSERT INTO sessions (token, user_id, expires_at)"
                       " VALUES (?1, ?2, datetime('now', '+' || ?3 || ' days'))",
                   "sii", token_out, user_id, (long long)SESSION_DAYS) == 1 ? 0 : -1;
}

void auth_end_session(sqlite3 *db, const char *token)
{
    if (token) db_exec(db, "DELETE FROM sessions WHERE token = ?1", "s", token);
}

long long auth_customer_for_phone(sqlite3 *db, const char *phone, int *is_admin)
{
    long long id = db_int(db, "SELECT id FROM users WHERE phone = ?1", "s", phone);
    if (id < 0) {
        if (db_exec(db, "INSERT INTO users (name, phone, role) VALUES ('Customer', ?1, 'customer')",
                    "s", phone) != 1)
            return 0;
        id = sqlite3_last_insert_rowid(db);
    }
    *is_admin = db_int(db, "SELECT role = 'admin' FROM users WHERE id = ?1", "i", id) == 1;
    return id;
}

long long auth_admin_check(sqlite3 *db, const char *phone, const char *password)
{
    sqlite3_stmt *s;
    long long id = 0;
    if (sqlite3_prepare_v2(db,
            "SELECT id, password_hash FROM users WHERE phone = ? AND role = 'admin'",
            -1, &s, NULL) != SQLITE_OK) return 0;
    sqlite3_bind_text(s, 1, phone, -1, SQLITE_STATIC);
    if (sqlite3_step(s) == SQLITE_ROW &&
        password_verify(password, (const char *)sqlite3_column_text(s, 1)))
        id = sqlite3_column_int64(s, 0);
    sqlite3_finalize(s);
    return id;
}

/* Single admin account, single server thread: plain statics are enough. */
static int admin_failures;
static time_t admin_locked_until;

int auth_admin_locked(void)
{
    return time(NULL) < admin_locked_until;
}

void auth_admin_failed(void)
{
    if (++admin_failures >= 5) {
        admin_locked_until = time(NULL) + 300;
        admin_failures = 0;
    }
}

void auth_admin_succeeded(void)
{
    admin_failures = 0;
}
