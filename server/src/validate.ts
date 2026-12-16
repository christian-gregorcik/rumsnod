export const EVENT_TYPES = ["door_open", "door_close", "motion", "occupied", "vacant", "temperature"] as const;
export type EventType = (typeof EVENT_TYPES)[number];

export interface NodeEvent { seq: number; t: number; type: EventType; v: number }
export interface Batch { node: string; fw: string; dropped: number; events: NodeEvent[] }

const isUint = (x: unknown, max = 2 ** 32 - 1): x is number =>
  Number.isInteger(x) && (x as number) >= 0 && (x as number) <= max;

/** Validerar en batch från en nod. Kastar med ett begripligt fel i stället för att spara skräp. */
export function parseBatch(body: unknown): Batch {
  if (typeof body !== "object" || body === null) throw new Error("kroppen måste vara ett JSON-objekt");
  const b = body as Record<string, unknown>;
  if (typeof b.node !== "string" || !/^[a-z0-9-]{1,32}$/.test(b.node)) throw new Error("ogiltigt node-id");
  if (typeof b.fw !== "string" || b.fw.length > 16) throw new Error("ogiltig firmwareversion");
  if (!isUint(b.dropped)) throw new Error("dropped måste vara ett icke-negativt heltal");
  if (!Array.isArray(b.events) || b.events.length > 256) throw new Error("events måste vara en lista med högst 256 poster");
  const events = b.events.map((e, i): NodeEvent => {
    const ev = e as Record<string, unknown>;
    if (!isUint(ev.seq) || ev.seq === 0) throw new Error(`events[${i}].seq ogiltig`);
    if (!isUint(ev.t)) throw new Error(`events[${i}].t ogiltig`);
    if (!EVENT_TYPES.includes(ev.type as EventType)) throw new Error(`events[${i}].type okänd`);
    if (!Number.isInteger(ev.v) || (ev.v as number) < -32768 || (ev.v as number) > 32767)
      throw new Error(`events[${i}].v ogiltig`);
    if (ev.type === "temperature" && ((ev.v as number) < -400 || (ev.v as number) > 850))
      throw new Error(`events[${i}] orimlig temperatur`);
    return { seq: ev.seq as number, t: ev.t as number, type: ev.type as EventType, v: ev.v as number };
  });
  return { node: b.node, fw: b.fw, dropped: b.dropped as number, events };
}
