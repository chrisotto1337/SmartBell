-- SmartBell M1: families, members, passkeys, invitations, sessions

CREATE TABLE families (
  id         TEXT PRIMARY KEY,
  name       TEXT NOT NULL,
  created_at INTEGER NOT NULL
);

CREATE TABLE members (
  id            TEXT PRIMARY KEY,
  family_id     TEXT NOT NULL REFERENCES families(id) ON DELETE CASCADE,
  nickname      TEXT NOT NULL,
  role          TEXT NOT NULL CHECK (role IN ('admin', 'member')),
  is_maintainer INTEGER NOT NULL DEFAULT 0,
  locale        TEXT,
  created_at    INTEGER NOT NULL
);

-- Nicknames are public handles, unique across all families.
CREATE UNIQUE INDEX members_nickname ON members (nickname COLLATE NOCASE);
CREATE INDEX members_family ON members (family_id);

CREATE TABLE passkeys (
  id           TEXT PRIMARY KEY,           -- credential id, base64url
  member_id    TEXT NOT NULL REFERENCES members(id) ON DELETE CASCADE,
  public_key   TEXT NOT NULL,              -- base64url
  counter      INTEGER NOT NULL,
  transports   TEXT,                       -- JSON array
  device_type  TEXT,
  backed_up    INTEGER NOT NULL DEFAULT 0,
  label        TEXT,
  created_at   INTEGER NOT NULL,
  last_used_at INTEGER
);
CREATE INDEX passkeys_member ON passkeys (member_id);

CREATE TABLE invitations (
  id         TEXT PRIMARY KEY,
  token_hash TEXT NOT NULL UNIQUE,
  member_id  TEXT NOT NULL REFERENCES members(id) ON DELETE CASCADE,
  created_by TEXT REFERENCES members(id) ON DELETE SET NULL,
  created_at INTEGER NOT NULL,
  expires_at INTEGER NOT NULL,
  used_at    INTEGER
);
CREATE INDEX invitations_member ON invitations (member_id);

CREATE TABLE sessions (
  id           TEXT PRIMARY KEY,           -- sha-256 of the session token
  member_id    TEXT NOT NULL REFERENCES members(id) ON DELETE CASCADE,
  created_at   INTEGER NOT NULL,
  expires_at   INTEGER NOT NULL,
  last_seen_at INTEGER NOT NULL,
  user_agent   TEXT
);
CREATE INDEX sessions_member ON sessions (member_id);

CREATE TABLE auth_challenges (
  id            TEXT PRIMARY KEY,
  challenge     TEXT NOT NULL,
  purpose       TEXT NOT NULL CHECK (purpose IN ('register', 'login')),
  invitation_id TEXT,
  expires_at    INTEGER NOT NULL
);
