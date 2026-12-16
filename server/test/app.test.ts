import assert from "node:assert/strict";
import { after, beforeEach, describe, test } from "node:test";
import { createApp } from "../src/app.js";
import { FROM_FIRMWARE, listen, MemoryStore } from "./helpers.js";

const ADMIN = "a".repeat(40);
let clock = Date.parse("2026-12-16T12:00:00Z");
const store = new MemoryStore();
const nodeKey = store.addNode("rum-412");
const otherKey = store.addNode("rum-413");
const server = createApp({ store, adminToken: ADMIN, now: () => clock });
const base = await listen(server);
after(() => server.close());

beforeEach(() => {
  clock += 60_000; // refill the rate limiters between tests
});

function post(body: string, key: string | null = nodeKey, type = "application/json") {
  const headers: Record<string, string> = { "content-type": type };
  if (key) headers.authorization = `Bearer ${key}`;
  return fetch(`${base}/ingest`, { method: "POST", body, headers });
}

describe("POST /ingest", () => {
  test("accepts the firmware format and ignores a resend", async () => {
    let r = await post(FROM_FIRMWARE);
    assert.equal(r.status, 200);
    assert.deepEqual(await r.json(), { received: 2, inserted: 2 });
    r = await post(FROM_FIRMWARE);
    assert.deepEqual(await r.json(), { received: 2, inserted: 0 });
    assert.equal(store.dropped.get("rum-412"), 3, "a resend must not count lost events twice");
  });

  test("dates events from the node's uptime", async () => {
    await post(FROM_FIRMWARE.replace('"boot":7', '"boot":8'));
    const ev = store.events.get("rum-412:8:1");
    assert.equal(ev?.occurredAt.getTime(), clock - 3000); // now=15, t=12
  });

  test("same seq after a reboot is a new event", async () => {
    const r = await post(FROM_FIRMWARE.replace('"boot":7', '"boot":9'));
    assert.deepEqual(await r.json(), { received: 2, inserted: 2 });
  });

  test("401 without a key, with a wrong key, or for an unknown node", async () => {
    assert.equal((await post(FROM_FIRMWARE, null)).status, 401);
    assert.equal((await post(FROM_FIRMWARE, nodeKey.slice(0, -2) + "xx")).status, 401);
    assert.equal((await post(FROM_FIRMWARE, "rum-999.aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa")).status, 401);
  });

  test("403 when a node posts as another node", async () => {
    assert.equal((await post(FROM_FIRMWARE, otherKey)).status, 403);
  });

  test("415 for the wrong content type", async () => {
    assert.equal((await post(FROM_FIRMWARE, nodeKey, "text/plain")).status, 415);
  });

  test("400 with a readable reason for bad data", async () => {
    const r = await post('{"node":"rum-412","fw":"0.2.0","boot":1,"now":5,"dropped":0,"events":[{"seq":1,"t":9,"type":"motion","v":0}]}');
    assert.equal(r.status, 400);
    assert.match((await r.json()).error, /t invalid/);
    assert.equal((await post("not json")).status, 400);
  });

  test("413 for an oversized body", async () => {
    assert.equal((await post("x".repeat(70 * 1024))).status, 413);
  });

  test("503 when the database fails, so the node keeps the batch", async () => {
    store.failNext = true;
    assert.equal((await post(FROM_FIRMWARE)).status, 503);
  });

  test("429 when a node posts too often", async () => {
    const statuses = [];
    for (let i = 0; i < 12; i++) statuses.push((await post(FROM_FIRMWARE)).status);
    assert.ok(statuses.includes(429));
  });

  test("429 after repeated failed keys from one address", async () => {
    const statuses = [];
    for (let i = 0; i < 25; i++) statuses.push((await post(FROM_FIRMWARE, "rum-412.wrongwrongwrongwrongwrong")).status);
    assert.equal(statuses.at(-1), 429);
  });
});

describe("GET /rooms", () => {
  test("requires the admin token", async () => {
    assert.equal((await fetch(`${base}/rooms`)).status, 401);
    assert.equal((await fetch(`${base}/rooms`, { headers: { authorization: `Bearer ${nodeKey}` } })).status, 401);
    const r = await fetch(`${base}/rooms`, { headers: { authorization: `Bearer ${ADMIN}` } });
    assert.equal(r.status, 200);
    assert.equal((await r.json()).rooms.length, 2);
  });
});

test("unknown routes are 404 and responses are not cached", async () => {
  const r = await fetch(`${base}/nope`);
  assert.equal(r.status, 404);
  assert.equal(r.headers.get("cache-control"), "no-store");
});
