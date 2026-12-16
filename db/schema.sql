-- Rumsnod schema for PostgreSQL 14+. Safe to run more than once.

CREATE TABLE IF NOT EXISTS node (
    id            text PRIMARY KEY CHECK (id ~ '^[a-z0-9-]{1,32}$'),
    room          text,
    key_hash      text NOT NULL CHECK (length(key_hash) = 64),
    active        boolean NOT NULL DEFAULT true,
    fw            text,
    last_seen     timestamptz,
    dropped_total bigint NOT NULL DEFAULT 0
);

DO $$ BEGIN
    CREATE TYPE event_type AS ENUM ('door_open', 'door_close', 'motion', 'occupied', 'vacant', 'temperature');
EXCEPTION WHEN duplicate_object THEN NULL;
END $$;

CREATE TABLE IF NOT EXISTS event (
    node_id     text NOT NULL REFERENCES node (id) ON DELETE CASCADE,
    boot        bigint NOT NULL,
    seq         bigint NOT NULL,
    type        event_type NOT NULL,
    value       smallint NOT NULL DEFAULT 0,
    occurred_at timestamptz NOT NULL,
    received_at timestamptz NOT NULL DEFAULT now(),
    -- The node numbers events from 1 on every boot, so the boot counter is part of the key.
    -- A resent batch hits this key and is ignored.
    PRIMARY KEY (node_id, boot, seq)
);

CREATE INDEX IF NOT EXISTS event_node_type_time ON event (node_id, type, occurred_at DESC);

-- Latest occupancy and temperature per room, for the front desk.
CREATE OR REPLACE VIEW room_status AS
SELECT n.id AS node_id,
       n.room,
       occ.type::text AS status,
       occ.occurred_at AS since,
       round(temp.value / 10.0, 1) AS temperature_c,
       n.last_seen
FROM node n
LEFT JOIN LATERAL (
    SELECT type, occurred_at FROM event
    WHERE node_id = n.id AND type IN ('occupied', 'vacant')
    ORDER BY occurred_at DESC, boot DESC, seq DESC LIMIT 1
) occ ON true
LEFT JOIN LATERAL (
    SELECT value FROM event
    WHERE node_id = n.id AND type = 'temperature'
    ORDER BY occurred_at DESC, boot DESC, seq DESC LIMIT 1
) temp ON true
WHERE n.active;
