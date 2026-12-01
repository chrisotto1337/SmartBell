-- SmartBell M6: night mode per clock, battery level reported by the clock

ALTER TABLE devices ADD COLUMN night_enabled    INTEGER NOT NULL DEFAULT 1;
ALTER TABLE devices ADD COLUMN night_from       TEXT    NOT NULL DEFAULT '19:30'; -- "HH:MM", device local time
ALTER TABLE devices ADD COLUMN night_to         TEXT    NOT NULL DEFAULT '06:30';
ALTER TABLE devices ADD COLUMN night_brightness INTEGER NOT NULL DEFAULT 15;      -- percent, 5..100
ALTER TABLE devices ADD COLUMN battery          INTEGER;                          -- percent, NULL without battery
ALTER TABLE devices ADD COLUMN charging         INTEGER;
ALTER TABLE devices ADD COLUMN battery_at       INTEGER;
