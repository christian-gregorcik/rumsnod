import assert from "node:assert/strict";
import { test } from "node:test";
import { parseBearer } from "../src/auth.js";
import { RateLimiter } from "../src/rateLimit.js";
import { parseBatch } from "../src/validate.js";

const base = { node: "rum-1", fw: "0.2.0", boot: 1, now: 100, dropped: 0 };
const ev = (over: object) => ({ ...base, events: [{ seq: 1, t: 1, type: "motion", v: 0, ...over }] });

test("parseBatch rejects bad values", () => {
  assert.throws(() => parseBatch(ev({ seq: 0 })), /seq/);
  assert.throws(() => parseBatch(ev({ type: "fire" })), /type/);
  assert.throws(() => parseBatch(ev({ type: "temperature", v: 2000 })), /temperature/);
  assert.throws(() => parseBatch(ev({ t: 101 })), /t invalid/);
  assert.throws(() => parseBatch({ ...base, dropped: -1, events: [] }), /dropped/);
  assert.throws(() => parseBatch({ ...base, boot: 0, events: [] }), /boot/);
  assert.throws(() => parseBatch({ ...base, node: "Rum 1", events: [] }), /node/);
  assert.throws(() => parseBatch([]), /object/);
  assert.throws(
    () => parseBatch({ ...base, events: [{ seq: 1, t: 1, type: "motion", v: 0 }, { seq: 1, t: 2, type: "motion", v: 0 }] }),
    /repeated/,
  );
});

test("parseBatch accepts a negative temperature", () => {
  assert.equal(parseBatch(ev({ type: "temperature", v: -55 })).events[0].v, -55);
});

test("parseBearer only accepts well-formed node keys", () => {
  assert.deepEqual(parseBearer("Bearer rum-1.abcdefghijklmnopqrstuvwxyz"), {
    nodeId: "rum-1",
    secret: "abcdefghijklmnopqrstuvwxyz",
  });
  assert.equal(parseBearer("Bearer rum-1.short"), null);
  assert.equal(parseBearer("Basic abc"), null);
  assert.equal(parseBearer("Bearer RUM.abcdefghijklmnopqrstuvwxyz"), null);
  assert.equal(parseBearer(undefined), null);
});

test("RateLimiter refills over time", () => {
  let t = 0;
  const rl = new RateLimiter(2, 1, () => t);
  assert.ok(rl.take("a") && rl.take("a"));
  assert.equal(rl.take("a"), false);
  t += 1000;
  assert.ok(rl.take("a"));
  assert.ok(rl.take("b"), "keys are independent");
});
