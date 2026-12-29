-- Time zone per clock, a name from sdk/timezones.js such as "Atlantic/Canary".
-- NULL: nobody chose one, the clock uses the zone it was built with (Europe/Berlin).

ALTER TABLE devices ADD COLUMN time_zone TEXT;
