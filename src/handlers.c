/* handlers.c - the JSON API: routing, access control and request handling.
 * Output JSON is built by SQLite (json_object / json_group_array), so every query is
 * parameterised and text is escaped by SQLite, not by hand. */
#include "handlers.h"

#include "auth.h"
#include "db.h"
#include "json.h"
#include "util.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#define PAGE_SIZE_SHOWS 9
#define PAGE_SIZE_BOOKINGS 20

static sqlite3 *g_db;

void api_init(sqlite3 *db) { g_db = db; }

/* ---- SQL fragments ------------------------------------------------------ */

#define SHOW_FIELDS                                                                      \
    "'id',s.id,'title',s.title,'title_bn',s.title_bn,'kind',s.kind,'venue_id',s.venue_id," \
    "'venue',v.name,'venue_address',v.address,'starts_at',s.starts_at,"                  \
    "'duration_minutes',s.duration_minutes,'price_paise',s.price_paise,"                 \
    "'capacity',s.capacity,'tickets_sold',s.tickets_sold,"                               \
    "'seats_left',s.capacity-s.tickets_sold,'status',s.status,"                          \
    "'booking_mode',s.booking_mode,'external_url',s.external_url,"                       \
    "'bookable',(s.status='published' AND s.booking_mode='native' AND s.starts_at>="     \
    SQL_NOW_IST " AND s.tickets_sold<s.capacity)"

#define SHOW_ONE                                                                         \
    "SELECT json_object(" SHOW_FIELDS ",'description',s.description)"                    \
    " FROM shows s JOIN venues v ON v.id=s.venue_id WHERE s.id=?1"

#define BOOKING_FIELDS                                                                   \
    "'id',b.id,'reference',b.reference,'show_id',b.show_id,'show_title',s.title,"        \
    "'show_title_bn',s.title_bn,'starts_at',s.starts_at,'venue',v.name,"                 \
    "'quantity',b.quantity,'total_paise',b.total_paise,"                                 \
    "'payment_status',b.payment_status,'booking_status',b.booking_status,"               \
    "'customer_name',b.customer_name,'customer_phone',b.customer_phone,"                 \
    "'customer_email',b.customer_email,'created_at',b.created_at,'paid_at',b.paid_at"

#define BOOKING_FROM                                                                     \
    " FROM bookings b JOIN shows s ON s.id=b.show_id JOIN venues v ON v.id=s.venue_id "

/* ---- reply helpers ------------------------------------------------------ */

static void set_body(Reply *rp, int status, const char *a, const char *b, const char *c)
{
    size_t n = strlen(a) + strlen(b) + strlen(c) + 1;
    rp->body = malloc(n);
    if (!rp->body) { rp->status = 500; return; }
    snprintf(rp->body, n, "%s%s%s", a, b, c);
    rp->status = status;
}

/* Error messages are fixed ASCII literals without quotes, so no escaping is needed. */
static void fail(Reply *rp, int status, const char *msg)
{
    set_body(rp, status, "{\"ok\":false,\"error\":\"", msg, "\"}");
}

/* Sends {"ok":true,"data":<data>}; takes ownership of data. NULL data is an internal error. */
static void send_data(Reply *rp, int status, char *data)
{
    if (!data) { fail(rp, 500, "Server error"); return; }
    set_body(rp, status, "{\"ok\":true,\"data\":", data, "}");
    free(data);
}

static void send_literal(Reply *rp, int status, const char *data)
{
    set_body(rp, status, "{\"ok\":true,\"data\":", data, "}");
}

/* Parses the request body; on failure writes the 400 reply and returns 0. */
static int body_json(const Request *rq, Reply *rp, JsonObj *o)
{
    if (json_parse(o, rq->body)) {
        json_free(o);
        fail(rp, 400, "Request body must be a flat JSON object");
        return 0;
    }
    return 1;
}

static const char *arg(const Request *rq, const char *key)
{
    for (int i = 0; i < rq->nargs; i++)
        if (strcmp(rq->args[i].key, key) == 0 && rq->args[i].val[0]) return rq->args[i].val;
    return NULL;
}

static long long arg_int(const Request *rq, const char *key, long long dflt)
{
    const char *v = arg(rq, key);
    if (!v) return dflt;
    char *end;
    long long n = strtoll(v, &end, 10);
    return (*end || n < 0 || n > 1000000000) ? dflt : n;
}

static int one_of(const char *s, ...)
{
    va_list ap;
    va_start(ap, s);
    for (const char *c; (c = va_arg(ap, const char *)) != NULL;)
        if (s && strcmp(s, c) == 0) { va_end(ap); return 1; }
    va_end(ap);
    return 0;
}

/* ---- auth handlers ------------------------------------------------------ */

typedef struct { const Request *rq; Reply *rp; const AuthUser *u; long long id; } Ctx;

static char *me_json(long long user_id)
{
    return db_json(g_db, "SELECT json_object('id',id,'name',name,'phone',phone,'email',email,"
                         "'role',role) FROM users WHERE id=?1", "i", user_id);
}

static void start_session(Reply *rp, long long user_id)
{
    char token[65];
    if (auth_new_session(g_db, user_id, token)) { fail(rp, 500, "Server error"); return; }
    snprintf(rp->cookie, sizeof rp->cookie, "%s=%s; Path=/; HttpOnly; SameSite=Lax; Max-Age=%d",
             SESSION_COOKIE, token, SESSION_DAYS * 86400);
    send_data(rp, 200, me_json(user_id));
}

static void h_otp_request(Ctx *c)
{
    JsonObj o;
    if (!body_json(c->rq, c->rp, &o)) return;
    const char *phone = json_str(&o, "phone");
    if (!valid_phone(phone)) {
        fail(c->rp, 400, "Enter a valid 10-digit mobile number");
    } else {
        printf("[mock OTP] code for %s is %s\n", phone, MOCK_OTP); /* stands in for an SMS */
        fflush(stdout);
        send_literal(c->rp, 200, "{\"sent\":true}");
    }
    json_free(&o);
}

static void h_otp_verify(Ctx *c)
{
    JsonObj o;
    if (!body_json(c->rq, c->rp, &o)) return;
    const char *phone = json_str(&o, "phone");
    int is_admin = 0;
    if (!valid_phone(phone)) fail(c->rp, 400, "Enter a valid 10-digit mobile number");
    else if (!auth_otp_ok(json_str(&o, "otp"))) fail(c->rp, 401, "Incorrect OTP");
    else {
        long long id = auth_customer_for_phone(g_db, phone, &is_admin);
        if (!id) fail(c->rp, 500, "Server error");
        else if (is_admin) fail(c->rp, 403, "This number belongs to an admin. Use the admin login");
        else start_session(c->rp, id);
    }
    json_free(&o);
}

static void h_admin_login(Ctx *c)
{
    JsonObj o;
    if (!body_json(c->rq, c->rp, &o)) return;
    const char *phone = json_str(&o, "phone"), *password = json_str(&o, "password");
    if (auth_admin_locked()) {
        fail(c->rp, 429, "Too many failed attempts. Try again in a few minutes");
    } else if (!valid_phone(phone) || !valid_len(password, 1, 200)) {
        fail(c->rp, 400, "Phone, password and OTP are required");
    } else {
        long long id = auth_admin_check(g_db, phone, password);
        if (id && auth_otp_ok(json_str(&o, "otp"))) {
            auth_admin_succeeded();
            start_session(c->rp, id);
        } else {
            auth_admin_failed();
            fail(c->rp, 401, "Invalid credentials");
        }
    }
    json_free(&o);
}

static void h_logout(Ctx *c)
{
    auth_end_session(g_db, c->rq->token);
    snprintf(c->rp->cookie, sizeof c->rp->cookie,
             "%s=; Path=/; HttpOnly; SameSite=Lax; Max-Age=0", SESSION_COOKIE);
    send_literal(c->rp, 200, "{}");
}

static void h_me(Ctx *c)
{
    if (!c->u->id) send_literal(c->rp, 200, "null");
    else send_data(c->rp, 200, me_json(c->u->id));
}

/* ---- public shows ------------------------------------------------------- */

static void h_shows_list(Ctx *c)
{
    const char *kind = arg(c->rq, "kind");
    if (kind && !one_of(kind, "play", "event", NULL)) { fail(c->rp, 400, "kind must be play or event"); return; }
    long long page = arg_int(c->rq, "page", 1);
    if (page < 1) page = 1;
    send_data(c->rp, 200, db_json(g_db,
        "WITH f AS (SELECT s.* FROM shows s WHERE s.status='published' AND s.starts_at>="
        SQL_NOW_IST " AND (?1 IS NULL OR s.kind=?1))"
        "SELECT json_object('total',(SELECT count(*) FROM f),'page',?3,'page_size',?2,"
        "'shows',json((SELECT json_group_array(json(j)) FROM (SELECT json_object(" SHOW_FIELDS ") j"
        " FROM f s JOIN venues v ON v.id=s.venue_id ORDER BY s.starts_at,s.id LIMIT ?2 OFFSET ?4))))",
        "siii", kind, (long long)PAGE_SIZE_SHOWS, page, (page - 1) * PAGE_SIZE_SHOWS));
}

static void h_show_get(Ctx *c)
{
    char *j = db_json(g_db, SHOW_ONE " AND s.status IN ('published','cancelled')", "i", c->id);
    if (!j) fail(c->rp, 404, "Show not found");
    else send_data(c->rp, 200, j);
}

/* ---- customer bookings -------------------------------------------------- */

static char *booking_json(long long id)
{
    return db_json(g_db, "SELECT json_object(" BOOKING_FIELDS ")" BOOKING_FROM "WHERE b.id=?1", "i", id);
}

static void h_book(Ctx *c)
{
    JsonObj o;
    if (!body_json(c->rq, c->rp, &o)) return;
    long long show_id, qty;
    const char *name = json_str(&o, "name"), *email = json_str(&o, "email");
    if (!json_int(&o, "show_id", &show_id) || show_id < 1) fail(c->rp, 400, "show_id must be a positive integer");
    else if (!json_int(&o, "quantity", &qty) || qty < 1 || qty > 10) fail(c->rp, 400, "Quantity must be 1 to 10");
    else if (!valid_len(name, 1, 100)) fail(c->rp, 400, "Name must be 1 to 100 characters");
    else if (!valid_email(email)) fail(c->rp, 400, "Enter a valid email address");
    else {
        char *phone = db_json(g_db, "SELECT phone FROM users WHERE id=?1", "i", c->u->id);
        NewBooking nb;
        DbStatus st = phone ? db_book(g_db, show_id, c->u->id, (int)qty, name, phone, email, &nb) : DB_ERR;
        free(phone);
        switch (st) {
        case DB_OK:
            db_exec(g_db, "UPDATE users SET name=?1, email=?2 WHERE id=?3", "ssi", name, email, c->u->id);
            send_data(c->rp, 201, booking_json(nb.id));
            break;
        case DB_NOT_FOUND: fail(c->rp, 404, "Show not found"); break;
        case DB_NOT_BOOKABLE: fail(c->rp, 409, "This show cannot be booked online"); break;
        case DB_SOLD_OUT: fail(c->rp, 409, "Not enough seats left"); break;
        case DB_INVALID: fail(c->rp, 400, "Invalid booking"); break;
        default: fail(c->rp, 500, "Server error");
        }
    }
    json_free(&o);
}

static void h_my_bookings(Ctx *c)
{
    send_data(c->rp, 200, db_json(g_db,
        "SELECT json_group_array(json(j)) FROM (SELECT json_object(" BOOKING_FIELDS ") j"
        BOOKING_FROM "WHERE b.user_id=?1 ORDER BY b.id DESC LIMIT 200)", "i", c->u->id));
}

static void booking_action(Ctx *c, DbStatus st, const char *bad_state_msg)
{
    switch (st) {
    case DB_OK: send_data(c->rp, 200, booking_json(c->id)); break;
    case DB_NOT_FOUND: fail(c->rp, 404, "Booking not found"); break;
    case DB_BAD_STATE: fail(c->rp, 409, bad_state_msg); break;
    default: fail(c->rp, 500, "Server error");
    }
}

static void h_my_cancel(Ctx *c)
{
    booking_action(c, db_cancel_booking(g_db, c->id, c->u->id),
                   "Only active, unpaid bookings can be cancelled");
}

/* ---- admin: shows and venues -------------------------------------------- */

typedef struct {
    const char *title, *title_bn, *kind, *starts_at, *description, *status, *mode, *url;
    long long venue_id, duration, price, capacity;
} ShowIn;

static int valid_starts_at(const char *s)
{
    if (!s || strlen(s) != 16) return 0;
    for (int i = 0; i < 16; i++) {
        char ch = s[i];
        int want_digit = !(i == 4 || i == 7 || i == 10 || i == 13);
        if (want_digit ? (ch < '0' || ch > '9') : ch != (i == 10 ? 'T' : i == 13 ? ':' : '-')) return 0;
    }
    /* round-trips through SQLite only if it is a real calendar date and time */
    return db_int(g_db, "SELECT strftime('%Y-%m-%dT%H:%M',?1)=?1", "s", s) == 1;
}

/* Returns an error message, or NULL when the body is a valid show. */
static const char *parse_show(const JsonObj *o, ShowIn *in)
{
    memset(in, 0, sizeof *in);
    in->title = json_str(o, "title");
    in->title_bn = json_str(o, "title_bn");
    in->kind = json_str(o, "kind");
    in->starts_at = json_str(o, "starts_at");
    in->description = json_str(o, "description");
    in->status = json_str(o, "status");
    in->mode = json_str(o, "booking_mode");
    in->url = json_str(o, "external_url");
    if (!in->description) in->description = "";
    if (in->title_bn && !*in->title_bn) in->title_bn = NULL;

    if (!valid_len(in->title, 1, 150)) return "Title must be 1 to 150 characters";
    if (in->title_bn && !valid_len(in->title_bn, 1, 150)) return "Bengali title must be at most 150 characters";
    if (!one_of(in->kind, "play", "event", NULL)) return "kind must be play or event";
    if (!one_of(in->status, "published", "hidden", "cancelled", NULL)) return "Invalid status";
    if (!one_of(in->mode, "native", "external", "none", NULL)) return "Invalid booking_mode";
    if (!valid_len(in->description, 0, 2000)) return "Description must be at most 2000 characters";
    if (!json_int(o, "venue_id", &in->venue_id) || in->venue_id < 1) return "venue_id must be a positive integer";
    if (db_int(g_db, "SELECT id FROM venues WHERE id=?1", "i", in->venue_id) < 0) return "Unknown venue";
    if (!valid_starts_at(in->starts_at)) return "starts_at must look like 2026-12-31T18:30";
    if (!json_int(o, "duration_minutes", &in->duration) || in->duration < 1 || in->duration > 1440)
        return "Duration must be 1 to 1440 minutes";
    /* free shows are allowed, so price may be 0 */
    if (!json_int(o, "price_paise", &in->price) || in->price < 0 || in->price > 10000000)
        return "Price must be a whole number of paise, 0 to 10000000";
    if (!json_int(o, "capacity", &in->capacity) || in->capacity < 1 || in->capacity > 100000)
        return "Capacity must be 1 to 100000";
    if (strcmp(in->mode, "external") == 0) {
        if (!valid_len(in->url, 8, 500) ||
            (strncmp(in->url, "https://", 8) != 0 && strncmp(in->url, "http://", 7) != 0))
            return "External shows need an http(s) external_url";
    } else {
        in->url = NULL;
    }
    return NULL;
}

static void h_admin_shows_list(Ctx *c)
{
    send_data(c->rp, 200, db_json(g_db,
        "SELECT json_group_array(json(j)) FROM (SELECT json_object(" SHOW_FIELDS
        ",'description',s.description) j FROM shows s JOIN venues v ON v.id=s.venue_id"
        " ORDER BY s.starts_at DESC, s.id DESC LIMIT 500)", ""));
}

#define SHOW_COLUMNS "title,title_bn,kind,venue_id,starts_at,duration_minutes,price_paise," \
                     "capacity,description,status,booking_mode,external_url"

static void h_admin_show_save(Ctx *c)
{
    int creating = c->id == 0;
    JsonObj o;
    ShowIn in;
    if (!body_json(c->rq, c->rp, &o)) return;
    const char *err = parse_show(&o, &in);
    long long sold = creating ? 0 : db_int(g_db, "SELECT tickets_sold FROM shows WHERE id=?1", "i", c->id);
    if (err) fail(c->rp, 400, err);
    else if (sold < 0) fail(c->rp, 404, "Show not found");
    else if (in.capacity < sold) fail(c->rp, 409, "Capacity cannot be lower than tickets already sold");
    else {
        const char *types = "sssisiiissss"; /* ?1..?12 in SHOW_COLUMNS order */
        int n = creating
            ? db_exec(g_db, "INSERT INTO shows (" SHOW_COLUMNS ") VALUES (?1,?2,?3,?4,?5,?6,?7,?8,?9,?10,?11,?12)",
                      types, in.title, in.title_bn, in.kind, in.venue_id, in.starts_at, in.duration,
                      in.price, in.capacity, in.description, in.status, in.mode, in.url)
            : db_exec(g_db, "UPDATE shows SET title=?1,title_bn=?2,kind=?3,venue_id=?4,starts_at=?5,"
                            "duration_minutes=?6,price_paise=?7,capacity=?8,description=?9,status=?10,"
                            "booking_mode=?11,external_url=?12 WHERE id=?13",
                      "sssisiiissssi", in.title, in.title_bn, in.kind, in.venue_id, in.starts_at,
                      in.duration, in.price, in.capacity, in.description, in.status, in.mode, in.url, c->id);
        long long id = creating ? sqlite3_last_insert_rowid(g_db) : c->id;
        if (n < 0) fail(c->rp, 400, "Could not save show");
        else send_data(c->rp, creating ? 201 : 200, db_json(g_db, SHOW_ONE, "i", id));
    }
    json_free(&o);
}

static void h_admin_venues_list(Ctx *c)
{
    send_data(c->rp, 200, db_json(g_db,
        "SELECT json_group_array(json(j)) FROM (SELECT json_object('id',id,'name',name,'address',address) j"
        " FROM venues ORDER BY name)", ""));
}

static void h_admin_venue_save(Ctx *c)
{
    int creating = c->id == 0;
    JsonObj o;
    if (!body_json(c->rq, c->rp, &o)) return;
    const char *name = json_str(&o, "name"), *address = json_str(&o, "address");
    if (!valid_len(name, 1, 100)) fail(c->rp, 400, "Name must be 1 to 100 characters");
    else if (!valid_len(address, 1, 300)) fail(c->rp, 400, "Address must be 1 to 300 characters");
    else if (!creating && db_int(g_db, "SELECT id FROM venues WHERE id=?1", "i", c->id) < 0)
        fail(c->rp, 404, "Venue not found");
    else {
        int n = creating
            ? db_exec(g_db, "INSERT INTO venues (name, address) VALUES (?1, ?2)", "ss", name, address)
            : db_exec(g_db, "UPDATE venues SET name=?1, address=?2 WHERE id=?3", "ssi", name, address, c->id);
        long long id = creating ? sqlite3_last_insert_rowid(g_db) : c->id;
        if (n < 0) fail(c->rp, 500, "Server error");
        else send_data(c->rp, creating ? 201 : 200, db_json(g_db,
                 "SELECT json_object('id',id,'name',name,'address',address) FROM venues WHERE id=?1", "i", id));
    }
    json_free(&o);
}

/* ---- admin: bookings and stats ------------------------------------------ */

/* "%" + q with LIKE wildcards escaped, for use with ESCAPE '\'. */
static void like_pattern(const char *q, char *out, size_t outsz)
{
    size_t w = 0;
    out[w++] = '%';
    for (; *q && w + 3 < outsz; q++) {
        if (*q == '%' || *q == '_' || *q == '\\') out[w++] = '\\';
        out[w++] = *q;
    }
    out[w++] = '%';
    out[w] = '\0';
}

static void h_admin_bookings_list(Ctx *c)
{
    const char *pay = arg(c->rq, "payment_status"), *state = arg(c->rq, "booking_status");
    const char *q = arg(c->rq, "q");
    if (pay && !one_of(pay, "unpaid", "paid", "refunded", NULL)) { fail(c->rp, 400, "Invalid payment_status"); return; }
    if (state && !one_of(state, "active", "cancelled", NULL)) { fail(c->rp, 400, "Invalid booking_status"); return; }
    char pattern[160];
    if (q) like_pattern(q, pattern, sizeof pattern);
    long long page = arg_int(c->rq, "page", 1);
    if (page < 1) page = 1;
    send_data(c->rp, 200, db_json(g_db,
        "WITH f AS (SELECT b.id FROM bookings b WHERE (?1 IS NULL OR b.show_id=?1)"
        " AND (?2 IS NULL OR b.payment_status=?2) AND (?3 IS NULL OR b.booking_status=?3)"
        " AND (?4 IS NULL OR b.reference LIKE ?4 ESCAPE '\\' OR b.customer_name LIKE ?4 ESCAPE '\\'"
        " OR b.customer_phone LIKE ?4 ESCAPE '\\'))"
        "SELECT json_object('total',(SELECT count(*) FROM f),'page',?6,'page_size',?5,"
        "'bookings',json((SELECT json_group_array(json(j)) FROM (SELECT json_object(" BOOKING_FIELDS ") j"
        BOOKING_FROM "WHERE b.id IN (SELECT id FROM f) ORDER BY b.id DESC LIMIT ?5 OFFSET ?7))))",
        "Isssiii", arg_int(c->rq, "show_id", 0), pay, state, q ? pattern : NULL,
        (long long)PAGE_SIZE_BOOKINGS, page, (page - 1) * PAGE_SIZE_BOOKINGS));
}

static void h_admin_mark_paid(Ctx *c)
{
    booking_action(c, db_mark_paid(g_db, c->id), "Only an active, unpaid booking can be marked paid");
}

static void h_admin_mark_refunded(Ctx *c)
{
    booking_action(c, db_mark_refunded(g_db, c->id), "Only a paid booking can be marked refunded");
}

static void h_admin_cancel(Ctx *c)
{
    booking_action(c, db_cancel_booking(g_db, c->id, 0), "This booking is already cancelled");
}

static void h_admin_stats(Ctx *c)
{
    send_data(c->rp, 200, db_json(g_db,
        "SELECT json_object("
        "'upcoming_shows',(SELECT count(*) FROM shows WHERE status='published' AND starts_at>=" SQL_NOW_IST "),"
        "'total_bookings',(SELECT count(*) FROM bookings),"
        "'unpaid_bookings',(SELECT count(*) FROM bookings WHERE payment_status='unpaid' AND booking_status='active'),"
        "'paid_revenue_paise',(SELECT COALESCE(sum(total_paise),0) FROM bookings WHERE payment_status='paid'),"
        "'upcoming',json((SELECT json_group_array(json(j)) FROM (SELECT json_object('id',id,'title',title,"
        "'title_bn',title_bn,'starts_at',starts_at,'tickets_sold',tickets_sold,'capacity',capacity,"
        "'status',status) j FROM shows WHERE status<>'cancelled' AND starts_at>=" SQL_NOW_IST
        " ORDER BY starts_at LIMIT 20))))", ""));
}

/* ---- routing and access control ------------------------------------------ */

typedef enum { ACCESS_PUBLIC, ACCESS_CUSTOMER, ACCESS_ADMIN } Access;

typedef struct {
    const char *method;
    const char *pattern; /* ":id" matches a number */
    Access access;
    void (*fn)(Ctx *);
} Route;

static const Route routes[] = {
    {"GET",  "/api/shows",                         ACCESS_PUBLIC,   h_shows_list},
    {"GET",  "/api/shows/:id",                     ACCESS_PUBLIC,   h_show_get},
    {"POST", "/api/auth/otp/request",              ACCESS_PUBLIC,   h_otp_request},
    {"POST", "/api/auth/otp/verify",               ACCESS_PUBLIC,   h_otp_verify},
    {"POST", "/api/auth/admin/login",              ACCESS_PUBLIC,   h_admin_login},
    {"POST", "/api/auth/logout",                   ACCESS_PUBLIC,   h_logout},
    {"GET",  "/api/auth/me",                       ACCESS_PUBLIC,   h_me},
    {"POST", "/api/bookings",                      ACCESS_CUSTOMER, h_book},
    {"GET",  "/api/me/bookings",                   ACCESS_CUSTOMER, h_my_bookings},
    {"POST", "/api/me/bookings/:id/cancel",        ACCESS_CUSTOMER, h_my_cancel},
    {"GET",  "/api/admin/shows",                   ACCESS_ADMIN,    h_admin_shows_list},
    {"POST", "/api/admin/shows",                   ACCESS_ADMIN,    h_admin_show_save},
    {"PUT",  "/api/admin/shows/:id",               ACCESS_ADMIN,    h_admin_show_save},
    {"GET",  "/api/admin/venues",                  ACCESS_ADMIN,    h_admin_venues_list},
    {"POST", "/api/admin/venues",                  ACCESS_ADMIN,    h_admin_venue_save},
    {"PUT",  "/api/admin/venues/:id",              ACCESS_ADMIN,    h_admin_venue_save},
    {"GET",  "/api/admin/bookings",                ACCESS_ADMIN,    h_admin_bookings_list},
    {"POST", "/api/admin/bookings/:id/mark-paid",  ACCESS_ADMIN,    h_admin_mark_paid},
    {"POST", "/api/admin/bookings/:id/mark-refunded", ACCESS_ADMIN, h_admin_mark_refunded},
    {"POST", "/api/admin/bookings/:id/cancel",     ACCESS_ADMIN,    h_admin_cancel},
    {"GET",  "/api/admin/stats",                   ACCESS_ADMIN,    h_admin_stats},
};

static int match(const char *pat, const char *url, long long *id)
{
    while (*pat) {
        if (strncmp(pat, ":id", 3) == 0) {
            long long v = 0;
            int digits = 0;
            for (; *url >= '0' && *url <= '9'; url++) {
                if (++digits > 15) return 0;
                v = v * 10 + (*url - '0');
            }
            if (!digits) return 0;
            *id = v;
            pat += 3;
        } else if (*pat++ != *url++) {
            return 0;
        }
    }
    return *url == '\0';
}

void api_dispatch(const Request *rq, Reply *rp)
{
    rp->status = 500;
    rp->body = NULL;
    rp->cookie[0] = '\0';

    AuthUser user = {0, 0};
    int logged_in = rq->token && auth_lookup(g_db, rq->token, &user);
    if (!logged_in) user.id = 0;

    /* Every path under /api/admin/ is admin-only, checked before routing, so a new admin
     * route can't be exposed by forgetting a flag in the table. */
    int admin_path = strncmp(rq->url, "/api/admin/", 11) == 0;

    const Route *route = NULL;
    long long id = 0;
    for (size_t i = 0; i < sizeof routes / sizeof routes[0] && !route; i++) {
        long long found = 0;
        if (strcmp(routes[i].method, rq->method) == 0 && match(routes[i].pattern, rq->url, &found)) {
            route = &routes[i];
            id = found;
        }
    }

    Access need = admin_path ? ACCESS_ADMIN : route ? route->access : ACCESS_PUBLIC;
    if (need != ACCESS_PUBLIC && !logged_in) { fail(rp, 401, "Please log in"); return; }
    if ((need == ACCESS_ADMIN && !user.is_admin) || (need == ACCESS_CUSTOMER && user.is_admin)) {
        fail(rp, 403, "You do not have access to this");
        return;
    }
    if (!route) { fail(rp, 404, "Not found"); return; }

    /* CSRF defence in depth: a cross-site form can't send application/json. */
    if (rq->body_len > 0 &&
        !(rq->content_type && strncasecmp(rq->content_type, "application/json", 16) == 0)) {
        fail(rp, 415, "Content-Type must be application/json");
        return;
    }

    Ctx c = {rq, rp, &user, id}; /* id is 0 for routes without :id (create calls) */
    route->fn(&c);
}
