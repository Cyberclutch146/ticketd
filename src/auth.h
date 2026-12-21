/* auth.h - mock OTP, server-side sessions and admin login throttling. */
#ifndef AUTH_H
#define AUTH_H

#include <sqlite3.h>

#define MOCK_OTP "123456" /* mock: every OTP is this code, printed to the console on request */
#define DEMO_ADMIN_PHONE "9000000000"
#define DEMO_ADMIN_PASSWORD "demo1234" /* demo: fixed and public, never use on a reachable server */
#define SESSION_COOKIE "session"
#define SESSION_DAYS 7

typedef struct {
    long long id;
    int is_admin;
} AuthUser;

int auth_otp_ok(const char *otp);
/* Resolves a session token to its user. Returns 1 if valid and unexpired. */
int auth_lookup(sqlite3 *db, const char *token, AuthUser *out);
/* Creates a session; token_out holds 64 hex chars + NUL. Returns 0 on success. */
int auth_new_session(sqlite3 *db, long long user_id, char token_out[65]);
void auth_end_session(sqlite3 *db, const char *token);

/* Finds the user with this phone, creating a customer if none exists. 0 on failure.
 * *is_admin is set if the phone belongs to the admin. */
long long auth_customer_for_phone(sqlite3 *db, const char *phone, int *is_admin);
/* Returns the admin's user id if phone and password match, else 0. */
long long auth_admin_check(sqlite3 *db, const char *phone, const char *password);

/* Admin brute-force guard: 5 failures lock admin login for 5 minutes. */
int auth_admin_locked(void);
void auth_admin_failed(void);
void auth_admin_succeeded(void);

#endif
