/* main.c - entry point: database setup, admin creation, (later) the HTTP server. */
#include "db.h"
#include "handlers.h"
#include "auth.h"
#include "http.h"
#include "util.h"

#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <windows.h>
#define WAIT_FOR_SIGNAL() Sleep(200)
#else
#include <unistd.h>
#define WAIT_FOR_SIGNAL() pause()
#endif

#define DB_PATH "ticketd.db"

static volatile sig_atomic_t stop;
static void on_signal(int sig) { (void)sig; stop = 1; }

static int create_admin(sqlite3 *db, const char *name, const char *phone)
{
    char password[17];
    if (!valid_len(name, 1, 100) || !valid_phone(phone)) {
        fprintf(stderr, "admin name must be 1-100 chars and phone a 10-digit Indian mobile\n");
        return 1;
    }
    if (random_password(password, 16) || db_set_admin(db, name, phone, password)) {
        fprintf(stderr, "could not create admin (is the phone already used by a customer?)\n");
        return 1;
    }
    printf("Admin account ready.\n  phone:    %s\n  password: %s\n"
           "  (login also asks for the mock OTP; this password is shown only once)\n",
           phone, password);
    return 0;
}

int main(int argc, char **argv)
{
    setvbuf(stdout, NULL, _IOLBF, 0); /* the admin password must show at once, even when output is piped */
    const char *db_path = getenv("TICKETD_DB"); /* override, used by tests */
    sqlite3 *db = db_open(db_path ? db_path : DB_PATH, "sql/schema.sql");
    if (!db) return 1;

    if (argc >= 2 && strcmp(argv[1], "--create-admin") == 0) {
        if (argc != 4) {
            fprintf(stderr, "usage: %s --create-admin \"Name\" 9XXXXXXXXX\n", argv[0]);
            return 1;
        }
        return create_admin(db, argv[2], argv[3]);
    }

    if (db_seed_if_empty(db, "sql/seed.sql") == 1)
        printf("Loaded SAMPLE data (venues and shows are placeholders).\n");
    if (!db_has_admin(db)) {
        printf("First run: no admin yet, creating one.\n");
        if (create_admin(db, "Sample Admin", "9000000000")) return 1;
    }

    const char *port_env = getenv("PORT");
    unsigned port = port_env ? (unsigned)atoi(port_env) : 8080;
    api_init(db);
    struct MHD_Daemon *server = http_start(port);
    if (!server) { fprintf(stderr, "could not listen on port %u\n", port); return 1; }
    printf("ticketd listening on http://localhost:%u  (mock OTP is %s; Ctrl+C to stop)\n", port, MOCK_OTP);
    fflush(stdout);

    signal(SIGINT, on_signal);
    signal(SIGTERM, on_signal);
    while (!stop) WAIT_FOR_SIGNAL();

    http_stop(server);
    sqlite3_close(db);
    return 0;
}
