-- ticketd schema. Timestamps: starts_at is Kolkata local time (YYYY-MM-DDTHH:MM);
-- created_at / paid_at / session times are UTC (YYYY-MM-DD HH:MM:SS).

CREATE TABLE IF NOT EXISTS venues (
  id      INTEGER PRIMARY KEY,
  name    TEXT NOT NULL CHECK (length(name) BETWEEN 1 AND 100),
  address TEXT NOT NULL CHECK (length(address) BETWEEN 1 AND 300)
);

CREATE TABLE IF NOT EXISTS shows (
  id               INTEGER PRIMARY KEY,
  title            TEXT NOT NULL CHECK (length(title) BETWEEN 1 AND 150),
  title_bn         TEXT CHECK (title_bn IS NULL OR length(title_bn) <= 150),
  kind             TEXT NOT NULL CHECK (kind IN ('play','event')),
  venue_id         INTEGER NOT NULL REFERENCES venues(id),
  starts_at        TEXT NOT NULL,
  duration_minutes INTEGER NOT NULL CHECK (duration_minutes > 0),
  price_paise      INTEGER NOT NULL CHECK (price_paise >= 0),
  capacity         INTEGER NOT NULL CHECK (capacity > 0),
  tickets_sold     INTEGER NOT NULL DEFAULT 0,
  description      TEXT NOT NULL DEFAULT '' CHECK (length(description) <= 2000),
  status           TEXT NOT NULL DEFAULT 'published'
                   CHECK (status IN ('published','hidden','cancelled')),
  booking_mode     TEXT NOT NULL DEFAULT 'native'
                   CHECK (booking_mode IN ('native','external','none')),
  external_url     TEXT CHECK (external_url IS NULL OR length(external_url) <= 500),
  CHECK (tickets_sold >= 0 AND tickets_sold <= capacity),
  CHECK (booking_mode <> 'external' OR external_url IS NOT NULL)
);
CREATE INDEX IF NOT EXISTS idx_shows_starts ON shows(starts_at);

CREATE TABLE IF NOT EXISTS users (
  id            INTEGER PRIMARY KEY,
  name          TEXT NOT NULL,
  phone         TEXT NOT NULL UNIQUE,
  email         TEXT,
  password_hash TEXT,
  role          TEXT NOT NULL DEFAULT 'customer' CHECK (role IN ('customer','admin')),
  created_at    TEXT NOT NULL DEFAULT (datetime('now'))
);

CREATE TABLE IF NOT EXISTS bookings (
  id             INTEGER PRIMARY KEY,
  reference      TEXT NOT NULL UNIQUE,
  user_id        INTEGER REFERENCES users(id),
  show_id        INTEGER NOT NULL REFERENCES shows(id),
  quantity       INTEGER NOT NULL CHECK (quantity BETWEEN 1 AND 10),
  total_paise    INTEGER NOT NULL CHECK (total_paise >= 0),
  payment_status TEXT NOT NULL DEFAULT 'unpaid'
                 CHECK (payment_status IN ('unpaid','paid','refunded')),
  booking_status TEXT NOT NULL DEFAULT 'active'
                 CHECK (booking_status IN ('active','cancelled')),
  customer_name  TEXT NOT NULL,
  customer_phone TEXT NOT NULL,
  customer_email TEXT,
  created_at     TEXT NOT NULL DEFAULT (datetime('now')),
  paid_at        TEXT
);
CREATE INDEX IF NOT EXISTS idx_bookings_user ON bookings(user_id);
CREATE INDEX IF NOT EXISTS idx_bookings_show ON bookings(show_id);

-- Server-side sessions: random token, sent to the browser as an HttpOnly cookie.
CREATE TABLE IF NOT EXISTS sessions (
  token      TEXT PRIMARY KEY,
  user_id    INTEGER NOT NULL REFERENCES users(id),
  expires_at TEXT NOT NULL
);
