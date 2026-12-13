-- SmartBell M4: script apps

CREATE TABLE apps (
  id              TEXT PRIMARY KEY,
  member_id       TEXT NOT NULL REFERENCES members(id) ON DELETE CASCADE,   -- author
  family_id       TEXT NOT NULL REFERENCES families(id) ON DELETE CASCADE,
  name            TEXT NOT NULL,
  description     TEXT NOT NULL DEFAULT '',
  code            TEXT NOT NULL,              -- the latest draft (Lua)
  visibility      TEXT NOT NULL CHECK (visibility IN ('private', 'family', 'public')),
  -- A parent approves an app before it runs on a clock. Clocks run the
  -- approved copy; later edits wait for the next approval.
  family_status   TEXT NOT NULL CHECK (family_status IN ('pending', 'approved')),
  approved_name   TEXT,
  approved_code   TEXT,
  approved_at     INTEGER,
  -- Other families get the copy the maintainer approved.
  review          TEXT NOT NULL DEFAULT 'none' CHECK (review IN ('none', 'pending', 'approved', 'rejected')),
  public_name     TEXT,
  public_code     TEXT,
  reviewed_at     INTEGER,
  created_at      INTEGER NOT NULL,
  updated_at      INTEGER NOT NULL
);
CREATE INDEX apps_member ON apps (member_id);
CREATE INDEX apps_family ON apps (family_id);

CREATE TABLE device_apps (
  device_id TEXT NOT NULL REFERENCES devices(id) ON DELETE CASCADE,
  app_id    TEXT NOT NULL REFERENCES apps(id) ON DELETE CASCADE,
  position  INTEGER NOT NULL,
  PRIMARY KEY (device_id, app_id)
);
CREATE INDEX device_apps_app ON device_apps (app_id);
