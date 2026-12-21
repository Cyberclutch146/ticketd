# How ticketd works

The diagrams below are [Mermaid](https://mermaid.js.org/) and render automatically on GitHub.

**Contents:** [The big idea (USP)](#1-the-big-idea-never-oversell-a-seat) · [The booking algorithm](#2-the-booking-algorithm) · [Two people, one seat](#3-two-people-one-seat) · [System overview](#4-system-overview) · [What happens to every request](#5-what-happens-to-every-request) · [Life of a booking](#6-life-of-a-booking) · [Logging in](#7-logging-in) · [Where to find it in the code](#8-where-to-find-it-in-the-code)

---

## 1. The big idea: never oversell a seat

A small theatre has a few dozen seats and a rush of people booking at once (a Friday evening, a link shared in a group). The classic bug in ticket systems is this:

> Two people both see "1 seat left", both click Book, and both get a ticket.

That happens when the program **reads** the seat count, **decides** there is room, and then **writes** the booking as separate steps: another booking can slip in between the read and the write.

**ticketd's approach:** the check and the update are *one single database command*, run inside a transaction that holds the write lock:

```sql
UPDATE shows
   SET tickets_sold = tickets_sold + :qty
 WHERE id = :show
   AND tickets_sold + :qty <= capacity;
```

If that command changes **1 row**, the seats were reserved. If it changes **0 rows**, there was not enough room, so nothing was sold. There is no gap between "check" and "update" for anyone to slip into.

What makes this special for a project this small:

| Property | How it is achieved |
|---|---|
| **No overselling, ever** | One conditional `UPDATE` inside `BEGIN IMMEDIATE` (the write lock is taken first). |
| **A second safety net** | The database itself has `CHECK (tickets_sold <= capacity)`, so even a coding mistake cannot store an impossible number. |
| **All-or-nothing** | The seat update and the booking record are saved together (`COMMIT`) or not at all (`ROLLBACK`). No "seats taken but no booking". |
| **Seats always come back** | Cancelling returns the seats in the same transaction that marks the booking cancelled. |
| **Proven by a race test** | `make test` forks 8 processes that all try to book the last seats at the same time and checks the total never exceeds capacity (and 6 racing to cancel one booking: only one wins). |
| **Tiny and portable** | One C program (about 2 MB on Windows) with SQLite inside: no database server, no installer. |

---

## 2. The booking algorithm

This is `db_book()` in `src/db.c`.

```mermaid
flowchart TD
    A([Customer clicks Confirm booking]) --> B{Quantity between 1 and 10?}
    B -- No --> X1[/Reject: invalid/]
    B -- Yes --> C[BEGIN IMMEDIATE<br/>take the write lock]
    C --> D{Show exists?}
    D -- No --> X2[/ROLLBACK: not found/]
    D -- Yes --> E{Published, bookable here,<br/>and not already started?}
    E -- No --> X3[/ROLLBACK: not bookable/]
    E -- Yes --> F["UPDATE shows<br/>SET tickets_sold = tickets_sold + qty<br/>WHERE tickets_sold + qty &lt;= capacity"]
    F --> G{Rows changed?}
    G -- "0 rows: not enough seats" --> X4[/ROLLBACK: sold out/]
    G -- "1 row: seats reserved" --> H[Insert the booking<br/>unpaid, active, random TK- reference<br/>total = price x qty]
    H --> I{Insert worked?}
    I -- No --> X5[/ROLLBACK: error/]
    I -- Yes --> J[COMMIT]
    J --> K([Customer gets the ticket reference])

    style C fill:#f5e6e8,stroke:#8f1d2c
    style F fill:#f5e6e8,stroke:#8f1d2c
    style J fill:#e3f1e6,stroke:#2f6b3f
    style X1 fill:#eee,stroke:#999
    style X2 fill:#eee,stroke:#999
    style X3 fill:#eee,stroke:#999
    style X4 fill:#eee,stroke:#999
    style X5 fill:#eee,stroke:#999
```

Every grey box is a safe exit: nothing is saved, no seat is taken.

---

## 3. Two people, one seat

Only one seat is left (`tickets_sold = 49`, `capacity = 50`). Asha and Ravi click Book in the same instant.

```mermaid
sequenceDiagram
    participant A as Asha
    participant R as Ravi
    participant DB as SQLite (one writer at a time)

    A->>DB: BEGIN IMMEDIATE (gets the write lock)
    R->>DB: BEGIN IMMEDIATE (has to wait)
    A->>DB: UPDATE ... WHERE tickets_sold + 1 <= capacity
    DB-->>A: 1 row changed (49 becomes 50)
    A->>DB: INSERT booking, then COMMIT
    DB-->>A: Ticket TK-... issued
    Note over DB: Lock released
    DB-->>R: Lock granted
    R->>DB: UPDATE ... WHERE tickets_sold + 1 <= capacity
    DB-->>R: 0 rows changed (50 + 1 is more than 50)
    R->>DB: ROLLBACK
    DB-->>R: "Sold out"
```

Exactly one of them gets the seat, whichever reached the database first. The other is told "sold out" immediately. Nobody gets a ticket that does not exist.

---

## 4. System overview

```mermaid
flowchart LR
    subgraph Browser
        P["Pages: HTML, CSS and plain JavaScript<br/>(web/)"]
    end

    subgraph ticketd["ticketd (one C program, one port)"]
        H["HTTP layer<br/>libmicrohttpd<br/>src/http.c"]
        S["Static files<br/>pages, styles, fonts"]
        R["Router and access checks<br/>src/handlers.c"]
        AU["Sessions and logins<br/>src/auth.c"]
        D["Booking rules<br/>src/db.c"]
    end

    DB[("SQLite file<br/>ticketd.db")]

    P -- "page request" --> H
    H -- "/ and /show.html ..." --> S
    P -- "JSON requests /api/..." --> H
    H --> R
    R --> AU
    R --> D
    AU --> DB
    D --> DB
```

- **One program, one port.** The same process serves the web pages and the JSON API on port 8080.
- **No framework in the browser.** Each page has its own small script that calls the API and draws the result. All text is added as plain text, never as HTML, so a customer cannot inject markup.
- **One thread, one database connection.** Requests are handled one at a time, which is also why the booking rule above is simple to reason about. That is fine for a small group, not for high traffic.

---

## 5. What happens to every request

This is `api_dispatch()` in `src/handlers.c`. The order matters: the admin check comes **before** the route lookup, so a new admin route can never be left open by accident.

```mermaid
flowchart TD
    A([Request to /api/...]) --> B[Read the session cookie<br/>look up who is logged in]
    B --> C{Path starts with /api/admin/ ?}
    C -- Yes --> D[Access needed = Admin]
    C -- No --> E[Find the matching route in the route table]
    E --> F[Access needed = that route's rule:<br/>Public, Customer or Admin]
    D --> G
    F --> G{Needs login<br/>and not logged in?}
    G -- Yes --> R401[/401 Please log in/]
    G -- No --> H{Wrong role?<br/>customer on admin route,<br/>or admin on customer route}
    H -- Yes --> R403[/403 No access/]
    H -- No --> I{Route found?}
    I -- No --> R404[/404 Not found/]
    I -- Yes --> J{Has a body that is<br/>not application/json?}
    J -- Yes --> R415[/415 Rejected: cross-site form defence/]
    J -- No --> K[Run the handler<br/>validate input, call the database]
    K --> L([JSON reply: ok true with data,<br/>or ok false with an error])

    style R401 fill:#eee,stroke:#999
    style R403 fill:#eee,stroke:#999
    style R404 fill:#eee,stroke:#999
    style R415 fill:#eee,stroke:#999
```

Other protections that apply around this:

- Request bodies are limited to 16 KB (larger gets `413`).
- All SQL uses bound parameters; the JSON replies are built by SQLite itself, so text is escaped by the database.
- A strict Content-Security-Policy forbids inline scripts and styles.
- Sessions are 32 random bytes kept on the server and sent as an `HttpOnly` cookie.

---

## 6. Life of a booking

A booking has **two independent statuses**: whether it is still on (`active` or `cancelled`) and whether the money has been received (`unpaid`, `paid` or `refunded`).

```mermaid
stateDiagram-v2
    [*] --> Unpaid_Active : Customer books (seats reserved)

    Unpaid_Active --> Cancelled : Customer or admin cancels (seats returned)
    Unpaid_Active --> Paid_Active : Admin clicks Mark paid (cash at the door)

    Paid_Active --> Refunded_Active : Admin clicks Mark refunded
    Paid_Active --> Cancelled : Admin cancels (seats returned)
    Refunded_Active --> Cancelled : Admin cancels (seats returned)

    Cancelled --> [*]

    note right of Unpaid_Active
        Customers can cancel only
        while the booking is unpaid.
    end note
```

| Action | Who | Allowed when | Effect on seats |
|---|---|---|---|
| Book | Customer | Show is published, bookable here, in the future, enough seats | Seats are taken |
| Cancel | Customer | Own booking, still active and unpaid | Seats come back |
| Cancel | Admin | Booking is active | Seats come back |
| Mark paid | Admin | Active and unpaid | No change |
| Mark refunded | Admin | Paid | No change (cancel it too if the seats should go back on sale) |

Each of these runs as one transaction, so a failure part-way leaves nothing half-done.

---

## 7. Logging in

There are no passwords for customers: a mobile number plus a one-time code (OTP). In this demo the OTP is always `123456` and no SMS is sent. The admin needs a password (a fixed demo value, `demo1234`) **and** the OTP.

```mermaid
flowchart TD
    subgraph Customer
        C1([Enter mobile number]) --> C2[POST /api/auth/otp/request]
        C2 --> C3[Enter the OTP]
        C3 --> C4{OTP correct?}
        C4 -- No --> C5[/Try again/]
        C4 -- Yes --> C6[Find or create the customer account<br/>create a server-side session]
        C6 --> C7([Cookie set: logged in for 7 days])
    end

    subgraph Admin
        A1([Phone + password + OTP]) --> A2{Locked out?}
        A2 -- Yes --> A3[/429 Wait 5 minutes/]
        A2 -- No --> A4{Password verifies<br/>PBKDF2, 100,000 rounds<br/>AND OTP correct?}
        A4 -- No --> A5[Count a failed attempt<br/>5 failures lock login for 5 minutes]
        A4 -- Yes --> A6[Create an admin session]
        A6 --> A7([Cookie set: admin access])
    end
```

The database never stores the password itself. Only a salted PBKDF2-HMAC-SHA256 hash is kept, in the form `pbkdf2$rounds$salt$hash`. The same hash works on Linux (OpenSSL) and Windows (the built-in Windows crypto), so a database can move between the two.

---

## 8. Where to find it in the code

| Topic | File | Function or table |
|---|---|---|
| Booking algorithm | `src/db.c` | `db_book()` |
| Cancel, mark paid, mark refunded | `src/db.c` | `db_cancel_booking()`, `db_mark_paid()`, `db_mark_refunded()` |
| Seat limit safety net | `sql/schema.sql` | `CHECK (tickets_sold <= capacity)` on `shows` |
| Route table and access rules | `src/handlers.c` | `routes[]`, `api_dispatch()` |
| Logins, sessions, lockout | `src/auth.c` | session create/lookup, `auth_admin_check()` |
| Password hashing and randomness | `src/util.c` | `password_hash()`, `password_verify()` |
| HTTP server and static files | `src/http.c` | request handler, CSP header |
| Race and seat-accounting tests | `tests/test_db.c` | forked processes booking at once |
| End-to-end HTTP tests | `tests/api_test.sh` | customers blocked from admin routes, limits, flows |

See also the main [README](../README.md) for setup and the [user guide](../windows/USER%20GUIDE.txt) for non-technical users.
