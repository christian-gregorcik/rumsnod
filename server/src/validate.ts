export const EVENT_TYPES = ["door_open", "door_close", "motion", "occupied", "vacant", "temperature"] as const;
export type EventType = (typeof EVENT_TYPES)[number];

export interface NodeEvent {
  seq: number;
  t: number;
  type: EventType;
  v: number;
}

export interface Batch {
  node: string;
  fw: string;
  boot: number;
  now: number;
  dropped: number;
  events: NodeEvent[];
}

export class ValidationError extends Error {}

export const NODE_ID = /^[a-z0-9-]{1,32}$/;
const FW = /^[a-z0-9.-]{1,32}$/;
const MAX_EVENTS = 256;
const UINT32_MAX = 2 ** 32 - 1;

const isUint32 = (x: unknown): x is number => Number.isInteger(x) && (x as number) >= 0 && (x as number) <= UINT32_MAX;

function fail(msg: string): never {
  throw new ValidationError(msg);
}

/** Checks a batch from a node. Anything odd is rejected rather than stored. */
export function parseBatch(body: unknown): Batch {
  if (typeof body !== "object" || body === null || Array.isArray(body)) fail("body must be a JSON object");
  const b = body as Record<string, unknown>;

  if (typeof b.node !== "string" || !NODE_ID.test(b.node)) fail("invalid node id");
  if (typeof b.fw !== "string" || !FW.test(b.fw)) fail("invalid firmware version");
  if (!isUint32(b.boot) || b.boot === 0) fail("invalid boot counter");
  if (!isUint32(b.now)) fail("invalid now");
  if (!isUint32(b.dropped)) fail("invalid dropped");
  if (!Array.isArray(b.events) || b.events.length > MAX_EVENTS) fail(`events must be an array of at most ${MAX_EVENTS}`);

  const now = b.now;
  const seen = new Set<number>();
  const events = b.events.map((raw, i): NodeEvent => {
    if (typeof raw !== "object" || raw === null) fail(`events[${i}] must be an object`);
    const e = raw as Record<string, unknown>;
    if (!isUint32(e.seq) || e.seq === 0) fail(`events[${i}].seq invalid`);
    if (seen.has(e.seq)) fail(`events[${i}].seq repeated`);
    seen.add(e.seq);
    if (!isUint32(e.t) || e.t > now) fail(`events[${i}].t invalid`);
    if (!EVENT_TYPES.includes(e.type as EventType)) fail(`events[${i}].type unknown`);
    if (!Number.isInteger(e.v) || (e.v as number) < -32768 || (e.v as number) > 32767) fail(`events[${i}].v invalid`);
    if (e.type === "temperature" && ((e.v as number) < -400 || (e.v as number) > 850)) {
      fail(`events[${i}] temperature out of range`);
    }
    return { seq: e.seq, t: e.t, type: e.type as EventType, v: e.v as number };
  });

  return { node: b.node, fw: b.fw, boot: b.boot, now, dropped: b.dropped, events };
}
