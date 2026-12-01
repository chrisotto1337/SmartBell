-- SmartBell M8: Spotify per member, music per alarm

CREATE TABLE spotify_accounts (
  member_id    TEXT PRIMARY KEY REFERENCES members(id) ON DELETE CASCADE,
  spotify_id   TEXT NOT NULL,
  display_name TEXT NOT NULL,
  access_enc   TEXT NOT NULL,                -- AES-GCM with the TOKEN_KEY secret
  refresh_enc  TEXT NOT NULL,
  expires_at   INTEGER NOT NULL,
  linked_at    INTEGER NOT NULL,
  last_wake_at INTEGER,
  last_error   TEXT                          -- what went wrong at the last wake-up, if anything
);

-- One login attempt: Spotify sends the browser back with this state.
CREATE TABLE spotify_states (
  state_hash TEXT PRIMARY KEY,
  member_id  TEXT NOT NULL REFERENCES members(id) ON DELETE CASCADE,
  expires_at INTEGER NOT NULL
);

CREATE TABLE alarm_music (
  alarm_id    TEXT PRIMARY KEY REFERENCES alarms(id) ON DELETE CASCADE,
  uri         TEXT NOT NULL,                 -- spotify:playlist:…
  name        TEXT NOT NULL,
  device_id   TEXT,                          -- Spotify Connect device, NULL = the one that is active
  device_name TEXT NOT NULL DEFAULT '',
  volume      INTEGER NOT NULL DEFAULT 40
);
