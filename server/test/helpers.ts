import type { AddressInfo } from "node:net";
import type http from "node:http";
import { generateNodeKey } from "../src/auth.js";
import type { RoomStatus, Store } from "../src/store.js";
import type { Batch } from "../src/validate.js";

export class MemoryStore implements Store {
  keys = new Map<string, string>();
  events = new Map<string, { type: string; occurredAt: Date }>();
  dropped = new Map<string, number>();
  failNext = false;

  addNode(id: string): string {
    const { key, hash } = generateNodeKey(id);
    this.keys.set(id, hash);
    return key;
  }

  async keyHash(id: string) {
    return this.keys.get(id) ?? null;
  }

  async save(b: Batch, receivedAt: Date) {
    if (this.failNext) {
      this.failNext = false;
      throw new Error("database down");
    }
    let n = 0;
    for (const e of b.events) {
      const k = `${b.node}:${b.boot}:${e.seq}`;
      if (this.events.has(k)) continue;
      this.events.set(k, { type: e.type, occurredAt: new Date(receivedAt.getTime() - (b.now - e.t) * 1000) });
      n++;
    }
    if (n > 0 || b.events.length === 0) this.dropped.set(b.node, (this.dropped.get(b.node) ?? 0) + b.dropped);
    return n;
  }

  async rooms(): Promise<RoomStatus[]> {
    return [...this.keys.keys()].map((id) => ({
      node_id: id,
      room: null,
      status: null,
      since: null,
      temperature_c: null,
      last_seen: null,
    }));
  }
}

export async function listen(server: http.Server): Promise<string> {
  await new Promise<void>((r) => server.listen(0, "127.0.0.1", () => r()));
  return `http://127.0.0.1:${(server.address() as AddressInfo).port}`;
}

/** The exact JSON the firmware test test_payload_exact_json expects encodeBatch to produce. */
export const FROM_FIRMWARE =
  '{"node":"rum-412","fw":"0.2.0","boot":7,"now":15,"dropped":3,"events":[{"seq":1,"t":12,"type":"door_open","v":0},{"seq":2,"t":13,"type":"temperature","v":215}]}';
