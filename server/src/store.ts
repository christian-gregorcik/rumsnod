import type pg from "pg";
import type { Batch } from "./validate.js";

export interface RoomStatus {
  node_id: string;
  room: string | null;
  status: "occupied" | "vacant" | null;
  since: string | null;
  temperature_c: number | null;
  last_seen: string | null;
}

export interface Store {
  keyHash(nodeId: string): Promise<string | null>;
  /** Saves a batch and returns how many events were new (resends don't count). */
  save(batch: Batch, receivedAt: Date): Promise<number>;
  rooms(): Promise<RoomStatus[]>;
}

export class PgStore implements Store {
  constructor(private readonly pool: pg.Pool) {}

  async keyHash(nodeId: string): Promise<string | null> {
    const { rows } = await this.pool.query("SELECT key_hash FROM node WHERE id = $1 AND active", [nodeId]);
    return rows[0]?.key_hash ?? null;
  }

  async save(b: Batch, receivedAt: Date): Promise<number> {
    const client = await this.pool.connect();
    try {
      await client.query("BEGIN");
      let inserted = 0;
      if (b.events.length) {
        // The node has no wall clock. Each event happened (now - t) seconds before
        // the batch arrived, which is accurate to within the network delay.
        const res = await client.query(
          `INSERT INTO event (node_id, boot, seq, type, value, occurred_at)
           SELECT $1, $2, e.seq, e.type, e.value, $3::timestamptz - make_interval(secs => $4 - e.t)
           FROM unnest($5::bigint[], $6::event_type[], $7::smallint[], $8::bigint[]) AS e(seq, type, value, t)
           ON CONFLICT DO NOTHING`,
          [
            b.node,
            b.boot,
            receivedAt,
            b.now,
            b.events.map((e) => e.seq),
            b.events.map((e) => e.type),
            b.events.map((e) => e.v),
            b.events.map((e) => e.t),
          ],
        );
        inserted = res.rowCount ?? 0;
      }
      // A resend (the node never saw our reply) inserts nothing. Its drop count
      // was already added the first time, so skip it.
      const addDropped = inserted > 0 || b.events.length === 0 ? b.dropped : 0;
      await client.query(
        `UPDATE node SET fw = $2, last_seen = $3, dropped_total = dropped_total + $4 WHERE id = $1`,
        [b.node, b.fw, receivedAt, addDropped],
      );
      await client.query("COMMIT");
      return inserted;
    } catch (err) {
      await client.query("ROLLBACK");
      throw err;
    } finally {
      client.release();
    }
  }

  async rooms(): Promise<RoomStatus[]> {
    const { rows } = await this.pool.query("SELECT * FROM room_status ORDER BY room NULLS LAST, node_id");
    return rows.map((r) => ({
      ...r,
      temperature_c: r.temperature_c === null ? null : Number(r.temperature_c),
      since: r.since?.toISOString() ?? null,
      last_seen: r.last_seen?.toISOString() ?? null,
    }));
  }
}
