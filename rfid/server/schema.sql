PRAGMA foreign_keys = ON;

CREATE TABLE students (
  student_id TEXT PRIMARY KEY,          -- NIM, max 16 chars (it is written on the card)
  full_name   TEXT NOT NULL,
  birth_place TEXT,
  birth_date  TEXT,
  gender      TEXT,
  address     TEXT,
  email       TEXT,
  phone       TEXT,
  major       TEXT,
  intake_year INTEGER,
  biodata     TEXT,                     -- free text: hobbies, organisations, notes
  card_uid   TEXT UNIQUE                -- set by issue_card.py, e.g. A1B2C3D4
);

CREATE TABLE classes (
  id       INTEGER PRIMARY KEY,
  name     TEXT NOT NULL,
  lecturer TEXT,
  schedule TEXT
);

-- which of the 3 classes each student takes (any combination)
CREATE TABLE enrollments (
  student_id TEXT    NOT NULL REFERENCES students(student_id) ON DELETE CASCADE,
  class_id   INTEGER NOT NULL REFERENCES classes(id)          ON DELETE CASCADE,
  PRIMARY KEY (student_id, class_id)
);

-- one row per class meeting; the admin starts/ends it from the website
CREATE TABLE sessions (
  id         INTEGER PRIMARY KEY,
  class_id   INTEGER NOT NULL REFERENCES classes(id),
  started_at TEXT NOT NULL,
  ended_at   TEXT
);

-- one row per student per session (first valid tap)
CREATE TABLE attendance (
  id         INTEGER PRIMARY KEY,
  session_id INTEGER NOT NULL REFERENCES sessions(id),
  student_id TEXT    NOT NULL REFERENCES students(student_id),
  tapped_at  TEXT    NOT NULL,
  UNIQUE (session_id, student_id)
);

-- every authenticated tap, including rejected ones
CREATE TABLE tap_log (
  id         INTEGER PRIMARY KEY,
  tapped_at  TEXT NOT NULL,
  student_id TEXT,
  card_uid   TEXT,
  device     TEXT,
  session_id INTEGER,
  result     TEXT NOT NULL              -- OK, DUP, NOSESS, NOENR, UNK, UID
);

-- replay protection: each ASCON nonce may be used once
CREATE TABLE seen_nonces (
  nonce   TEXT PRIMARY KEY,
  seen_at TEXT NOT NULL
);

CREATE TABLE users (
  username      TEXT PRIMARY KEY,
  password_hash TEXT NOT NULL,
  role          TEXT NOT NULL CHECK (role IN ('admin','student')),
  student_id    TEXT REFERENCES students(student_id)
);
