// Körs bara när DATABASE_URL pekar på en databas där db/schema.sql är inläst.
import assert from "node:assert/strict";
import { after, test } from "node:test";
import pg from "pg";
import { PgStore } from "../src/store.js";

const url = process.env.DATABASE_URL;
const pool = url ? new pg.Pool({ connectionString: url }) : null;
after(async () => { await pool?.end(); });

test("PgStore sparar, avdubblar och ger rumsstatus", { skip: !url && "ingen DATABASE_URL" }, async () => {
  const store = new PgStore(pool!);
  await pool!.query("TRUNCATE event, node CASCADE");
  const batch = {
    node: "rum-412", fw: "0.1.0", dropped: 2,
    events: [
      { seq: 1, t: 10, type: "door_close" as const, v: 0 },
      { seq: 2, t: 40, type: "motion" as const, v: 0 },
      { seq: 3, t: 40, type: "occupied" as const, v: 0 },
    ],
  };
  assert.equal(await store.save(batch), 3);
  assert.equal(await store.save(batch), 0); // omsändning
  await store.save({ ...batch, dropped: 0, events: [{ seq: 4, t: 900, type: "vacant", v: 0 }] });
  const { rows } = await pool!.query("SELECT status, (SELECT dropped_total FROM node) AS d FROM room_status WHERE node_id='rum-412'");
  assert.equal(rows[0].status, "vacant");
  assert.equal(Number(rows[0].d), 2); // omsändningen räknas inte två gånger
});
