// Runs only when DATABASE_URL points at a database with db/schema.sql loaded.
import assert from "node:assert/strict";
import { after, test } from "node:test";
import pg from "pg";
import { generateNodeKey } from "../src/auth.js";
import { PgStore } from "../src/store.js";
import type { Batch } from "../src/validate.js";

const url = process.env.DATABASE_URL;
const pool = url ? new pg.Pool({ connectionString: url }) : null;
after(async () => {
  await pool?.end();
});

test("PgStore stores, dedupes, dates events and reports room status", { skip: !url && "no DATABASE_URL" }, async () => {
  const store = new PgStore(pool!);
  await pool!.query("TRUNCATE event, node CASCADE");
  await pool!.query("INSERT INTO node (id, room, key_hash) VALUES ('rum-412', '412', $1)", [generateNodeKey("rum-412").hash]);
  assert.match((await store.keyHash("rum-412")) ?? "", /^[0-9a-f]{64}$/);
  assert.equal(await store.keyHash("rum-999"), null);

  const at = new Date("2026-12-16T12:00:00Z");
  const batch: Batch = {
    node: "rum-412",
    fw: "0.2.0",
    boot: 1,
    now: 100,
    dropped: 2,
    events: [
      { seq: 1, t: 10, type: "door_close", v: 0 },
      { seq: 2, t: 40, type: "motion", v: 0 },
      { seq: 3, t: 40, type: "occupied", v: 0 },
      { seq: 4, t: 90, type: "temperature", v: 215 },
    ],
  };
  assert.equal(await store.save(batch, at), 4);
  assert.equal(await store.save(batch, at), 0, "resend");

  // After a reboot seq starts at 1 again; it must not be mistaken for a resend.
  const later = new Date("2026-12-16T12:20:00Z");
  assert.equal(await store.save({ ...batch, boot: 2, now: 5, dropped: 0, events: [{ seq: 1, t: 5, type: "vacant", v: 0 }] }, later), 1);

  const { rows } = await pool!.query("SELECT occurred_at FROM event WHERE boot = 1 AND seq = 1");
  assert.equal(rows[0].occurred_at.toISOString(), "2026-12-16T11:58:30.000Z"); // 90 s before arrival

  const [room] = await store.rooms();
  assert.equal(room.status, "vacant");
  assert.equal(room.temperature_c, 21.5);
  const { rows: n } = await pool!.query("SELECT dropped_total, fw FROM node");
  assert.equal(Number(n[0].dropped_total), 2);
});
