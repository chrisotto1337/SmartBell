-- SmartBell M3: skins

CREATE TABLE skins (
  id           TEXT PRIMARY KEY,
  member_id    TEXT NOT NULL REFERENCES members(id) ON DELETE CASCADE,  -- author
  family_id    TEXT NOT NULL REFERENCES families(id) ON DELETE CASCADE,
  name         TEXT NOT NULL,
  theme        TEXT NOT NULL,             -- JSON, see sdk/skin.js
  visibility   TEXT NOT NULL CHECK (visibility IN ('private', 'family', 'public')),
  review       TEXT NOT NULL DEFAULT 'none' CHECK (review IN ('none', 'pending', 'approved', 'rejected')),
  -- What other families see: a copy made when the maintainer approved it.
  -- Later edits need a new approval before they reach other families.
  public_name  TEXT,
  public_theme TEXT,
  reviewed_at  INTEGER,
  created_at   INTEGER NOT NULL,
  updated_at   INTEGER NOT NULL
);
CREATE INDEX skins_member ON skins (member_id);
CREATE INDEX skins_family ON skins (family_id);
CREATE INDEX skins_review ON skins (review);

ALTER TABLE devices ADD COLUMN skin_id TEXT REFERENCES skins(id) ON DELETE SET NULL;
CREATE INDEX devices_skin ON devices (skin_id);
