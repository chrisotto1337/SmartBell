-- Minutes per day a member may use the apps on their clocks, set by a family admin.
-- On the member, not on the clock: pairing a clock again must not lift the limit.
-- NULL: no limit.

ALTER TABLE members ADD COLUMN app_minutes INTEGER;
