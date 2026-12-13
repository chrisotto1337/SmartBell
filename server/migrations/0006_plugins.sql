-- SmartBell M7: signed plugins, approved per clock by a family admin

CREATE TABLE plugins (
  name           TEXT PRIMARY KEY,        -- folder name in plugins/, e.g. "nightlight"
  version        TEXT NOT NULL,
  arch           TEXT NOT NULL,           -- "xtensa" for the ESP32-S3
  api_version    INTEGER NOT NULL,
  title_de       TEXT NOT NULL,
  title_en       TEXT NOT NULL,
  description_de TEXT NOT NULL,
  description_en TEXT NOT NULL,
  url            TEXT NOT NULL,           -- https, GitHub release file
  sha256         TEXT NOT NULL,
  signature      TEXT NOT NULL,           -- ECDSA P-256, r || s as hex
  size           INTEGER NOT NULL,
  published_at   INTEGER NOT NULL
);

CREATE TABLE device_plugins (
  device_id   TEXT NOT NULL REFERENCES devices(id) ON DELETE CASCADE,
  plugin_name TEXT NOT NULL REFERENCES plugins(name) ON DELETE CASCADE,
  approved_by TEXT REFERENCES members(id) ON DELETE SET NULL,
  approved_at INTEGER NOT NULL,
  PRIMARY KEY (device_id, plugin_name)
);

-- What the clock reports: safe mode and the state of each plugin (JSON).
ALTER TABLE devices ADD COLUMN plugin_status    TEXT;
ALTER TABLE devices ADD COLUMN plugin_status_at INTEGER;
