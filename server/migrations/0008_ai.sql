-- SmartBell M9: talking to Claude, set up per member by a family admin

CREATE TABLE ai_profiles (
  member_id       TEXT PRIMARY KEY REFERENCES members(id) ON DELETE CASCADE,
  enabled         INTEGER NOT NULL DEFAULT 0,
  age_group       TEXT NOT NULL DEFAULT 'child',   -- child (6-9), kid (10-12), teen (13-17), adult
  daily_questions INTEGER NOT NULL DEFAULT 15,
  quiet_from      TEXT NOT NULL DEFAULT '19:30',   -- no talking between these, device local time
  quiet_to        TEXT NOT NULL DEFAULT '07:00',
  notes           TEXT NOT NULL DEFAULT '',        -- what Claude should know, written by the parent
  updated_by      TEXT REFERENCES members(id) ON DELETE SET NULL,
  updated_at      INTEGER NOT NULL
);

-- Conversations, readable by the family admin. Kept 30 days.
CREATE TABLE ai_messages (
  id         TEXT PRIMARY KEY,
  member_id  TEXT NOT NULL REFERENCES members(id) ON DELETE CASCADE,
  device_id  TEXT REFERENCES devices(id) ON DELETE SET NULL,
  role       TEXT NOT NULL,             -- user | assistant
  text       TEXT NOT NULL,
  flagged    INTEGER NOT NULL DEFAULT 0, -- the safety check stopped something
  created_at INTEGER NOT NULL
);
CREATE INDEX ai_messages_member ON ai_messages (member_id, created_at);
