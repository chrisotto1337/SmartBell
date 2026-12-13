-- Wi-Fi profiles: the list the clock reports (names only), and profiles from the
-- app on their way to the clock. Passwords are encrypted with TOKEN_KEY.

ALTER TABLE devices ADD COLUMN wifi    TEXT;    -- JSON {"profiles":[names],"active":name|null}, as the clock reported it
ALTER TABLE devices ADD COLUMN wifi_at INTEGER;

CREATE TABLE wifi_profiles (
  device_id  TEXT    NOT NULL REFERENCES devices(id) ON DELETE CASCADE,
  ssid       TEXT    NOT NULL,
  action     TEXT    NOT NULL CHECK (action IN ('add', 'remove')),
  password   TEXT,             -- AES-GCM with TOKEN_KEY, only for 'add'
  sent_at    INTEGER,          -- when it went to the clock, NULL while waiting
  created_at INTEGER NOT NULL,
  PRIMARY KEY (device_id, ssid)
);
