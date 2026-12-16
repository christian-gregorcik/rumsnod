import assert from "node:assert/strict";
import { after, before, test } from "node:test";
import type { AddressInfo } from "node:net";
import { createServer } from "../src/app.js";
import type { Store } from "../src/store.js";
import { parseBatch, type Batch } from "../src/validate.js";

class MemoryStore implements Store {
  seen = new Set<string>();
  fail = false;
  async save(b: Batch) {
    if (this.fail) throw new Error("db nere");
    let n = 0;
    for (const e of b.events) if (!this.seen.has(`${b.node}:${e.seq}`)) { this.seen.add(`${b.node}:${e.seq}`); n++; }
    return n;
  }
}

const store = new MemoryStore();
const server = createServer(store);
let base = "";
before(() => new Promise<void>((r) => server.listen(0, () => { base = `http://127.0.0.1:${(server.address() as AddressInfo).port}`; r(); })));
after(() => new Promise<void>((r) => server.close(() => r())));

// Exakt den JSON som firmware-testet test_payload_exact_json låser fast.
const FROM_FIRMWARE =
  '{"node":"rum-412","fw":"0.1.0","dropped":3,"events":[{"seq":1,"t":12,"type":"door_open","v":0},{"seq":2,"t":13,"type":"temperature","v":215}]}';

const post = (body: string) => fetch(`${base}/ingest`, { method: "POST", body, headers: { "content-type": "application/json" } });

test("accepterar firmwarens format och avdubblar omsändning", async () => {
  let r = await post(FROM_FIRMWARE);
  assert.equal(r.status, 200);
  assert.deepEqual(await r.json(), { received: 2, inserted: 2 });
  r = await post(FROM_FIRMWARE);
  assert.deepEqual(await r.json(), { received: 2, inserted: 0 });
});

test("400 på ogiltig data, med begripligt fel", async () => {
  const r = await post('{"node":"RUM 1","fw":"x","dropped":0,"events":[]}');
  assert.equal(r.status, 400);
  assert.match((await r.json()).error, /node-id/);
  assert.equal((await post("inte json")).status, 400);
});

test("503 när databasen är nere så att noden behåller batchen", async () => {
  store.fail = true;
  assert.equal((await post(FROM_FIRMWARE)).status, 503);
  store.fail = false;
});

test("413 på för stor kropp", async () => {
  assert.equal((await post("x".repeat(70 * 1024))).status, 413);
});

test("parseBatch stoppar orimliga värden", () => {
  const base = { node: "rum-1", fw: "0.1.0", dropped: 0 };
  assert.throws(() => parseBatch({ ...base, events: [{ seq: 0, t: 1, type: "motion", v: 0 }] }), /seq/);
  assert.throws(() => parseBatch({ ...base, events: [{ seq: 1, t: 1, type: "fire", v: 0 }] }), /type/);
  assert.throws(() => parseBatch({ ...base, events: [{ seq: 1, t: 1, type: "temperature", v: 2000 }] }), /temperatur/);
  assert.throws(() => parseBatch({ ...base, dropped: -1, events: [] }), /dropped/);
});
