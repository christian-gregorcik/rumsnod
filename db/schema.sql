-- Schema för rumsnodernas händelser (PostgreSQL 14+).
CREATE TABLE IF NOT EXISTS node (
    id          text PRIMARY KEY CHECK (id ~ '^[a-z0-9-]{1,32}$'),
    room        text,
    fw          text,
    last_seen   timestamptz,
    dropped_total bigint NOT NULL DEFAULT 0
);

CREATE TYPE event_type AS ENUM ('door_open','door_close','motion','occupied','vacant','temperature');

CREATE TABLE IF NOT EXISTS event (
    node_id     text NOT NULL REFERENCES node(id),
    seq         bigint NOT NULL,
    type        event_type NOT NULL,
    value       smallint NOT NULL DEFAULT 0,
    uptime_s    bigint NOT NULL,
    received_at timestamptz NOT NULL DEFAULT now(),
    PRIMARY KEY (node_id, seq)  -- omsända batchar avdubblas här
);
CREATE INDEX IF NOT EXISTS event_type_time ON event (type, received_at DESC);

-- Senaste beläggning per rum, för receptionens vy.
CREATE OR REPLACE VIEW room_status AS
SELECT DISTINCT ON (n.id)
       n.id AS node_id, n.room, e.type AS status, e.received_at AS since, n.last_seen
FROM node n
LEFT JOIN event e ON e.node_id = n.id AND e.type IN ('occupied','vacant')
ORDER BY n.id, e.received_at DESC NULLS LAST, e.seq DESC;
