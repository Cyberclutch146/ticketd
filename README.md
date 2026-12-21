# ticketd

Ticket booking for a small Kolkata theatre group. One C program serves both the JSON API and the web pages on a single port, with SQLite storage.

> College micro project. **Payments are mocked, the OTP is mocked (always `123456`), and all seed data is sample data.**

**Contents:** [Get it running](#1-get-it-running) · [Using the site](#2-using-the-site-customers) · [Running the box office](#3-running-the-box-office-admin) · [Configuration](#4-configuration) · [Tests](#5-tests) · [How it works](#6-how-it-works) · [Project layout](#7-project-layout) · [Troubleshooting](#8-troubleshooting) · [Known limits](#9-known-limits)

---

## 1. Get it running

### Linux, or Windows with WSL2 (Ubuntu) — recommended

```bash
sudo apt install build-essential libmicrohttpd-dev libsqlite3-dev libssl-dev
cd ticketd
make          # builds ./ticketd
make run      # starts the server on http://localhost:8080
```

Open **http://localhost:8080** in your browser. On Windows with WSL2 this works from the Windows browser too.

Run everything **from the project folder**: the server reads `sql/` and `web/` relative to where you start it.

### First run: write down the admin password

The first time the server starts, it creates `ticketd.db`, loads the sample shows, creates the admin, and prints the password **once**:

```
Loaded SAMPLE data (venues and shows are placeholders).
Admin account ready.
  phone:    9000000000
  password: <random, shown only this once>
```

Lost it? Reset it any time (the server must not need to be stopped):

```bash
./ticketd --create-admin "Your Name" 9XXXXXXXXX
```

This prints a new random password. If an admin already exists, they are updated.

### Stop and restart

`Ctrl+C` stops the server. `make run` starts it again with the same database, so nothing is lost. To start completely fresh, stop the server and delete `ticketd.db`.

---

## 2. Using the site (customers)

1. **Browse shows** on the home page. The next show is shown large at the top; the rest are listed below as ticket rows with their date. Use **All / Plays / Events** to filter. No login is needed to browse.
2. **Open a show** to see its venue, time, price and seats left.
   - *Native* shows have a **− / +** ticket stepper (1 to 10, or fewer if seats are low) and a **Book** button. On phones the booking bar stays pinned to the bottom of the screen.
   - *External* shows link out to a partner ticketing site.
   - Shows with no booking option have no button.
3. **Book:**
   1. Enter a 10-digit Indian mobile number (starts with 6–9).
   2. Enter the OTP. In this demo it is always **`123456`** (no SMS is sent; it is also printed in the server console).
   3. Enter your name and email, then **Confirm booking**.
4. **Your ticket.** The confirmation page shows your booking reference (`TK-XXXXXXXX`). No payment is taken online: you pay at the theatre, and the box office marks your booking paid.
5. **My bookings** (`/my-bookings.html`) lists all your bookings. You can cancel one that is still *active* and *unpaid*; the seats go back on sale.
6. **Dark mode:** the **Dark** button in the header switches the theme and remembers your choice. The site is light by default.

About, Contact and Refund pages are placeholder text marked as sample.

---

## 3. Running the box office (admin)

Open **http://localhost:8080/admin/**.

**Log in** with the admin phone, the admin password, and the OTP (`123456`). Five wrong admin logins lock the login for 5 minutes. Customer accounts cannot reach admin pages or admin API routes.

| Page | What you do there |
|---|---|
| **Dashboard** | See upcoming shows, total bookings, unpaid bookings and paid revenue. |
| **Shows** | Create and edit shows (Bengali and English title, venue, date and time, price, capacity, booking mode). Hide or publish a show. Cancel a show. Capacity can never be set below the tickets already sold. |
| **Venues** | Add and edit venues. |
| **Bookings** | Filter by show, payment status and booking status. Search by reference, name or phone. **Mark paid** when someone pays at the door, **Mark refunded**, or **Cancel** (returns the seats). |

**Booking modes** for a show:

- **native** — booked on this site.
- **external** — shows a link to a partner site (you provide the URL).
- **none** — information only, no button.

**Typical day:** customers book online → at the door, find the booking by reference or phone on the Bookings page → **Mark paid**.

Note: cancelling a *show* does not cancel its bookings. Cancel or refund those from the Bookings page.

---

## 4. Configuration

| Setting | Default | Notes |
|---|---|---|
| `PORT` | `8080` | e.g. `PORT=9000 ./ticketd` |
| `TICKETD_DB` | `ticketd.db` | Path to the SQLite file. |
| Mock OTP | `123456` | Set in `src/auth.h`. Used for customers and admin. |

---

## 5. Tests

```bash
make test       # database logic: capacity, races (forked processes), pay / refund / cancel seat accounting, validation
make apitest    # HTTP: starts a throwaway server and checks the API with curl (customers blocked from admin, limits, full flows)
```

Both need Linux or WSL (they use `fork`, `/tmp`, `curl` and `bash`). `make test` currently runs 47 checks and `make apitest` runs 116; all should pass.

Other make targets: `make` (build), `make run`, `make clean`.

---

## 6. How it works

**Stack:** C11, libmicrohttpd (HTTP), SQLite3 with its JSON functions (storage), OpenSSL libcrypto (password hashing and random bytes). The frontend is plain HTML, CSS and JavaScript with no framework and no build step.

| Library | Why |
|---|---|
| libmicrohttpd | Small, widely packaged, handles request parsing and cookies, so the code stays about the booking rules instead of sockets. |
| SQLite3 (3.38+) | Responses are built with SQLite's `json_object`, so all SQL is parameterised and text is escaped by SQLite. |
| OpenSSL libcrypto | PBKDF2-HMAC-SHA256 and secure random bytes. |

**Rules that matter**

- **No overselling.** A booking runs in one `BEGIN IMMEDIATE` transaction. The seat update only succeeds if `tickets_sold + qty <= capacity`; zero rows changed means sold out. A database `CHECK` constraint backs this up.
- **Sessions.** 32 random bytes, stored server-side, sent as an `HttpOnly; SameSite=Lax` cookie. Requests with a body must be `application/json`.
- **Passwords.** PBKDF2-HMAC-SHA256, 100,000 iterations, per-user salt.
- **Admin routes.** Every `/api/admin/*` path is checked for admin *before* routing: 401 if anonymous, 403 if not admin.
- **Frontend safety.** All dynamic text uses `textContent`; there is no `innerHTML`. A strict Content-Security-Policy forbids inline scripts and styles.
- **Time and money.** `starts_at` is Kolkata local time as text; `created_at` / `paid_at` are UTC. Money is integer paise.

**API** (JSON under `/api`; success is `{"ok":true,"data":...}`, failure is `{"ok":false,"error":"..."}`; the route table is in `src/handlers.c`)

- Public: `GET /api/shows?kind=&page=`, `GET /api/shows/:id`, `POST /api/auth/otp/request`, `/otp/verify`, `/admin/login`, `/logout`, `GET /api/auth/me`
- Customer: `POST /api/bookings`, `GET /api/me/bookings`, `POST /api/me/bookings/:id/cancel`
- Admin: shows, venues, bookings, `mark-paid`, `mark-refunded`, `cancel`, `stats`

**Design.** The look is a printed playbill: warm paper, one curtain-red accent, Newsreader for English headings and Noto Serif Bengali for Bengali titles, and a ticket-stub edge on show rows and the confirmation. Fonts are self-hosted in `web/fonts/` (the Bengali font is about 190 KB, cached for a year after the first visit). All styles live in `web/css/style.css`.

---

## 7. Project layout

```
Makefile            build, run, test targets
sql/                schema.sql, seed.sql (sample data)
src/                C source: main, http, handlers (routes), auth, db, json, util
tests/              test_db.c (database logic), api_test.sh (HTTP checks)
web/                static site served by the program
  css/style.css       the whole design
  fonts/              self-hosted fonts
  js/                 shared helpers (app.js) and one script per page; js/admin/ for the admin pages
  admin/              admin pages
  *.html              customer pages
```

---

## 8. Troubleshooting

| Problem | Fix |
|---|---|
| `make` says a header is missing | Install the dependencies from section 1. |
| Page loads but is unstyled or blank | You started the server from the wrong folder. `cd` into `ticketd` and run it again. |
| "Address already in use" | Another program is on port 8080. Use `PORT=9000 make run`, or stop the old server. |
| Forgot the admin password | `./ticketd --create-admin "Name" 9XXXXXXXXX` prints a new one. |
| Admin login locked | Wait 5 minutes. |
| Want to reset all data | Stop the server, delete `ticketd.db`, start again (you get a new admin password). |
| Bengali titles look like a plain sans font | The 190 KB font is still loading. Reload once; it is cached afterwards. |
| Browser shows old styles | Hard-reload (Ctrl+Shift+R). |

---

## 9. Known limits

Deliberate shortcuts for a college project:

- The OTP is a fixed code, with no OTP rate limit for customers.
- Request bodies must be flat JSON objects, max 16 KB.
- One server thread and one SQLite connection: fine for a small group, not for high traffic.
- No `Secure` cookie flag (plain HTTP on localhost). Serve behind HTTPS and add it before real use.
- A price of 0 is allowed (free events).
- Seed venues, shows, prices and the About / Contact / Refund text are placeholders.
- **Windows-native and macOS builds are untested.** Use WSL2 on Windows. Native Windows would need the `pause()` and POSIX-signal code in `src/main.c` replaced; on macOS try `brew install libmicrohttpd sqlite openssl pkg-config` and pass the Homebrew include and library paths to `make`.
