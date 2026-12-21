/* test_db.c - booking logic: capacity, races, payment and cancellation. Run: make test */
#include "db.h"
#include "util.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

#define TEST_DB "/tmp/ticketd_test.db"

static int failures, checks;

#define CHECK(cond)                                                              \
    do {                                                                         \
        checks++;                                                                \
        if (!(cond)) { failures++; printf("  FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond); } \
    } while (0)

static sqlite3 *open_db(void) { return db_open(TEST_DB, "sql/schema.sql"); }

static long long scalar(sqlite3 *db, const char *sql)
{
    sqlite3_stmt *s;
    long long v = -1;
    sqlite3_prepare_v2(db, sql, -1, &s, NULL);
    if (sqlite3_step(s) == SQLITE_ROW) v = sqlite3_column_int64(s, 0);
    sqlite3_finalize(s);
    return v;
}

static long long sold(sqlite3 *db, long long show_id)
{
    char sql[100];
    snprintf(sql, sizeof sql, "SELECT tickets_sold FROM shows WHERE id=%lld", show_id);
    return scalar(db, sql);
}

/* Fresh DB with one venue and one user (id 1). Returns the connection. */
static sqlite3 *fresh_db(void)
{
    remove(TEST_DB);
    sqlite3 *db = open_db();
    sqlite3_exec(db, "INSERT INTO venues (name,address) VALUES ('V','A');"
                     "INSERT INTO users (name,phone) VALUES ('Cust','9876543210');", 0, 0, 0);
    return db;
}

static long long add_show(sqlite3 *db, int capacity, const char *status, const char *mode)
{
    char sql[400];
    snprintf(sql, sizeof sql,
        "INSERT INTO shows (title,kind,venue_id,starts_at,duration_minutes,price_paise,capacity,"
        "status,booking_mode,external_url) VALUES ('T','play',1,'2099-01-01T18:00',90,25000,%d,"
        "'%s','%s',%s)", capacity, status, mode,
        strcmp(mode, "external") == 0 ? "'https://example.com'" : "NULL");
    sqlite3_exec(db, sql, 0, 0, 0);
    return sqlite3_last_insert_rowid(db);
}

static DbStatus book(sqlite3 *db, long long show, int qty, NewBooking *nb)
{
    return db_book(db, show, 1, qty, "Cust", "9876543210", NULL, nb);
}

static void test_utf8_length(void)
{
    puts("length limits count characters, not bytes");
    /* 60 Bengali letters = 180 bytes, within a 150-character limit */
    char bn[600] = "";
    for (int i = 0; i < 60; i++) strcat(bn, "\xe0\xa6\x95");
    CHECK(valid_len(bn, 1, 150));
    for (int i = 0; i < 100; i++) strcat(bn, "\xe0\xa6\x95");
    CHECK(!valid_len(bn, 1, 150)); /* 160 characters */
}

static void test_capacity(void)
{
    puts("capacity never exceeded");
    sqlite3 *db = fresh_db();
    long long show = add_show(db, 5, "published", "native");
    NewBooking nb;

    CHECK(book(db, show, 3, &nb) == DB_OK);
    CHECK(nb.total_paise == 75000);
    CHECK(book(db, show, 3, &nb) == DB_SOLD_OUT);   /* only 2 left */
    CHECK(sold(db, show) == 3);                     /* failed booking changed nothing */
    CHECK(book(db, show, 2, &nb) == DB_OK);
    CHECK(book(db, show, 1, &nb) == DB_SOLD_OUT);
    CHECK(sold(db, show) == 5);
    CHECK(book(db, show, 0, &nb) == DB_INVALID);
    CHECK(book(db, show, 11, &nb) == DB_INVALID);
    CHECK(book(db, 999, 1, &nb) == DB_NOT_FOUND);

    /* only published native upcoming shows can be booked */
    CHECK(book(db, add_show(db, 5, "hidden", "native"), 1, &nb) == DB_NOT_BOOKABLE);
    CHECK(book(db, add_show(db, 5, "cancelled", "native"), 1, &nb) == DB_NOT_BOOKABLE);
    CHECK(book(db, add_show(db, 5, "published", "external"), 1, &nb) == DB_NOT_BOOKABLE);
    CHECK(book(db, add_show(db, 5, "published", "none"), 1, &nb) == DB_NOT_BOOKABLE);
    sqlite3_exec(db, "UPDATE shows SET starts_at='2000-01-01T10:00' WHERE id=1", 0, 0, 0);
    CHECK(book(db, show, 1, &nb) == DB_NOT_BOOKABLE);
    sqlite3_close(db);
}

/* Forks n children; each runs fn(child_index) and exits with its return value. Sums them. */
static int fork_sum(int n, int (*fn)(int))
{
    for (int i = 0; i < n; i++)
        if (fork() == 0) _exit(fn(i));
    int total = 0, status;
    while (wait(&status) > 0) total += WEXITSTATUS(status);
    return total;
}

static long long race_show;

static int race_child(int i)
{
    (void)i;
    sqlite3 *db = open_db(); /* each process has its own connection */
    int wins = 0;
    for (int k = 0; k < 5; k++) {
        NewBooking nb;
        if (book(db, race_show, 1, &nb) == DB_OK) wins++;
    }
    sqlite3_close(db);
    return wins;
}

static void test_race_booking(void)
{
    puts("simultaneous bookings cannot oversell (8 processes x 5 attempts, 10 seats)");
    sqlite3 *db = fresh_db();
    race_show = add_show(db, 10, "published", "native");
    int wins = fork_sum(8, race_child);
    CHECK(wins == 10);
    CHECK(sold(db, race_show) == 10);
    CHECK(scalar(db, "SELECT count(*) FROM bookings") == 10);
    sqlite3_close(db);
}

static long long race_booking_id;

static int cancel_child(int i)
{
    (void)i;
    sqlite3 *db = open_db();
    int ok = db_cancel_booking(db, race_booking_id, 0) == DB_OK;
    sqlite3_close(db);
    return ok;
}

static void test_race_cancel(void)
{
    puts("double cancel under a race returns seats only once");
    sqlite3 *db = fresh_db();
    long long show = add_show(db, 10, "published", "native");
    NewBooking a, b;
    book(db, show, 4, &a);
    book(db, show, 3, &b);
    race_booking_id = a.id;
    CHECK(fork_sum(6, cancel_child) == 1);
    CHECK(sold(db, show) == 3);
    sqlite3_close(db);
}

static void test_payment_and_cancel(void)
{
    puts("mark-paid, refund and cancel keep seats correct");
    sqlite3 *db = fresh_db();
    long long show = add_show(db, 10, "published", "native");
    NewBooking a, b, c;
    book(db, show, 2, &a);
    book(db, show, 3, &b);
    book(db, show, 1, &c);
    CHECK(sold(db, show) == 6);

    CHECK(db_mark_paid(db, a.id) == DB_OK);
    CHECK(sold(db, show) == 6);                          /* paying doesn't move seats */
    CHECK(db_mark_paid(db, a.id) == DB_BAD_STATE);       /* already paid */
    CHECK(db_mark_paid(db, 999) == DB_NOT_FOUND);
    CHECK(db_mark_refunded(db, b.id) == DB_BAD_STATE);   /* only paid can be refunded */
    CHECK(db_mark_refunded(db, a.id) == DB_OK);
    CHECK(db_mark_refunded(db, a.id) == DB_BAD_STATE);

    /* customer rules: own + unpaid + active only */
    CHECK(db_cancel_booking(db, b.id, 2) == DB_NOT_FOUND);   /* someone else's */
    CHECK(db_mark_paid(db, c.id) == DB_OK);
    CHECK(db_cancel_booking(db, c.id, 1) == DB_BAD_STATE);   /* paid: customer can't */
    CHECK(sold(db, show) == 6);
    CHECK(db_cancel_booking(db, b.id, 1) == DB_OK);          /* unpaid, own */
    CHECK(sold(db, show) == 3);
    CHECK(db_cancel_booking(db, b.id, 1) == DB_BAD_STATE);   /* already cancelled */
    CHECK(db_mark_paid(db, b.id) == DB_BAD_STATE);           /* can't pay a cancelled booking */

    /* admin can cancel a paid booking, seats return */
    CHECK(db_cancel_booking(db, c.id, 0) == DB_OK);
    CHECK(sold(db, show) == 2);
    CHECK(db_cancel_booking(db, 999, 0) == DB_NOT_FOUND);
    sqlite3_close(db);
}

static void test_util(void)
{
    puts("validation and password hashing");
    CHECK(valid_phone("9876543210") && !valid_phone("5876543210") && !valid_phone("987654321"));
    CHECK(!valid_phone("98765x3210") && !valid_phone(NULL));
    CHECK(valid_email("a@b.co") && !valid_email("a@b") && !valid_email("a b@c.com"));
    CHECK(!valid_email("@b.com") && !valid_email("a@@b.com"));

    char hash[160], ref[16];
    CHECK(password_hash("s3cret", hash, sizeof hash) == 0);
    CHECK(password_verify("s3cret", hash) && !password_verify("wrong", hash));
    CHECK(!password_verify("s3cret", "plaintext") && strstr(hash, "s3cret") == NULL);
    CHECK(random_reference(ref) == 0 && strlen(ref) == 11 && strncmp(ref, "TK-", 3) == 0);
}

int main(void)
{
    test_util();
    test_utf8_length();
    test_capacity();
    test_race_booking();
    test_race_cancel();
    test_payment_and_cancel();
    remove(TEST_DB);
    printf("\n%d checks, %d failed\n", checks, failures);
    return failures ? 1 : 0;
}
