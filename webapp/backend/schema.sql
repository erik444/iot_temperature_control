-- schema.sql: tables of the home-iot-web database (SQLite).
-- The backend runs this file at each start. Each statement is safe to run again.

-- One row for each MQTT message. The retention job deletes rows after 7 days.
CREATE TABLE IF NOT EXISTS readings (
    ts            REAL NOT NULL,   -- Unix time in seconds, set when the message arrives
    node          TEXT NOT NULL,   -- first topic level, for example "esp32-sensor-node"
    temperature_c REAL NOT NULL
);
CREATE INDEX IF NOT EXISTS idx_readings_node_ts ON readings (node, ts);

-- One row for each node and minute. The retention job keeps these rows.
CREATE TABLE IF NOT EXISTS readings_1min (
    node   TEXT    NOT NULL,
    minute INTEGER NOT NULL,       -- Unix time of the start of the minute
    avg    REAL    NOT NULL,
    min    REAL    NOT NULL,
    max    REAL    NOT NULL,
    n      INTEGER NOT NULL,       -- number of raw readings in the minute
    PRIMARY KEY (node, minute)
);
