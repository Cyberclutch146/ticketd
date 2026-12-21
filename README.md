# ticketd

Ticket booking for a small Kolkata theatre group. One C program serves a JSON API and the web pages on one port, with SQLite storage. College micro project: **payments are mocked, OTPs are mocked, and all seed data is sample data.**

## Quick start (Linux / WSL)

```
sudo apt install build-essential libmicrohttpd-dev libsqlite3-dev libssl-dev
make
make run          # http://localhost:8080
```

On the first run the server creates `ticketd.db`, loads the sample data, and prints the admin credentials **once**:

```
Loaded SAMPLE data (venues and shows are placeholders).
Admin account ready.
  phone:    9000000000
  password: <random, printed once>
```

Run from the project root: the server reads `sql/` and `web/` relative to the current directory.

## Dependencies

| Library | Why |
|---|---|
| libmicrohttpd | HTTP server. Small, widely packaged, handles request parsing, cookies and query strings, so the code stays about request handling. A hand-written server would add hundreds of lines of socket and parsing code to audit. |
| SQLite3 (with JSON functions, 3.38+) | Storage. API responses are built with SQLite's `json_object`, so all SQL is parameterised and text is escaped by SQLite. |
| OpenSSL libcrypto | PBKDF2-HMAC-SHA256 password hashing and secure random bytes. |

## Configuration

| Setting | Default |
|---|---|
| `PORT` env var | `8080` |
| `TICKETD_DB` env var | `ticketd.db` |
| Mock OTP (`src/auth.h`) | `123456`, for customers and admin. Printed to the console when requested. |

## Admin account

There is one admin and no public registration.

```
./ticketd --create-admin "Name" 9XXXXXXXXX
```

This prints a new random password. If an admin already exists, it is updated (use this to reset a lost password). Admin login needs the phone, the password **and** the OTP. Five failed admin logins lock login for 5 minutes.

## Walkthrough

**Customer**
1. Open `/`. Filter Plays / Events; browse without logging in.
2. Open a show. Native shows have a quantity selector (1 to 10, or seats left) and a Book button. External shows link to the partner site. Shows with booking mode "none" have no button.
3. Book: enter a mobile number, then the OTP (`123456`), then name and email. An **unpaid** booking is created and the confirmation page shows the reference (`TK-XXXXXXXX`).
4. `/my-bookings.html` lists your bookings and lets you cancel an active, unpaid one (seats return).
5. About, Contact and Refund pages are placeholder text marked as sample.

**Admin** (`/admin/`)
1. Log in with phone, password, OTP.
2. Dashboard: upcoming shows, total bookings, unpaid bookings, paid revenue.
3. Shows: create, edit, hide/publish, cancel. Capacity cannot go below tickets already sold.
4. Venues: create and edit.
5. Bookings: filter by show / payment / status, search by reference, name or phone. Mark paid (payment is mocked: this is the "paid on-site" step), mark refunded, or cancel (returns seats).

## API

JSON under `/api`. Success is `{"ok":true,"data":...}`, failure is `{"ok":false,"error":"..."}` with a proper status code. See `src/handlers.c` for the route table.

Public: `GET /api/shows?kind=&page=`, `GET /api/shows/:id`, `POST /api/auth/otp/request`, `/otp/verify`, `/admin/login`, `/logout`, `GET /api/auth/me`.
Customer: `POST /api/bookings`, `GET /api/me/bookings`, `POST /api/me/bookings/:id/cancel`.
Admin (every `/api/admin/*` path is admin-only, checked on the server before routing): shows, venues, bookings, `mark-paid`, `mark-refunded`, `cancel`, `stats`.

## How the important rules work

- **No overselling:** a booking runs in one `BEGIN IMMEDIATE` transaction. The seat update is `UPDATE shows SET tickets_sold = tickets_sold + ? WHERE id = ? AND tickets_sold + ? <= capacity`; zero rows changed means sold out. SQLite also has a `CHECK (tickets_sold <= capacity)`.
- **Sessions:** 32 random bytes, stored server-side, sent as an `HttpOnly; SameSite=Lax` cookie. State-changing requests with a body must be `application/json`.
- **Passwords:** PBKDF2-HMAC-SHA256, 100,000 iterations, per-user salt.
- **Frontend:** no framework or build step. All dynamic text uses `textContent`; there is no `innerHTML`. A strict Content-Security-Policy forbids inline scripts and styles. Pages are UTF-8 with `lang="bn"` on Bengali titles.
- **Times:** `starts_at` is Kolkata local time as text (`2026-12-31T18:30`); `created_at` / `paid_at` are UTC.
- **Money:** integer paise everywhere.

## Tests

```
make test       # database logic: capacity, races (forked processes), pay/refund/cancel seats, validation
make apitest    # HTTP: starts a throwaway server and checks the API with curl (customers blocked from admin routes, limits, flows)
```

Both need Linux (they use `fork`, `/tmp`, `curl`, `bash`).

## Windows and macOS

- **Windows:** easiest is WSL2 (Ubuntu) and the Linux steps above. Native: install MSYS2, then in the UCRT64 shell `pacman -S mingw-w64-ucrt-x86_64-{gcc,make,libmicrohttpd,sqlite3,openssl}`. The server code uses `pause()` and POSIX signals in `main.c`, so a native build needs those replaced (for example with `getchar()`). The tests need WSL.
- **macOS:** `brew install libmicrohttpd sqlite openssl pkg-config`, then `make CFLAGS="-I$(brew --prefix)/include -I$(brew --prefix openssl)/include" LDFLAGS="-L$(brew --prefix)/lib -L$(brew --prefix openssl)/lib"`. You may need to add `$(LDFLAGS)` to the link line in the Makefile.

Both non-Linux routes are untested.

## Known limits (deliberate shortcuts)

- Mock OTP is a fixed code; there is no OTP rate limit for customers.
- Request bodies must be flat JSON objects (`src/json.c`), max 16 KB.
- One server thread and one SQLite connection: fine for a small group, not for high traffic.
- No `Secure` cookie flag (plain HTTP on localhost): serve behind HTTPS and add it before real use.
- Cancelling a show does not cancel its bookings; the admin does that from the Bookings page.
- Price may be 0 (free events), which is looser than "positive".
- Seed prices, venues, titles, and the About / Contact / Refund text are placeholders.
