import type pg from "pg";
import type { Batch } from "./validate.js";

export interface Store {
  /** Sparar en batch. Returnerar hur många händelser som var nya (omsändningar räknas inte). */
  save(batch: Batch): Promise<number>;
}

/** Skriver i en transaktion: noden upsertas, händelser avdubblas på (node_id, seq). */
export class PgStore implements Store {
  constructor(private pool: pg.Pool) {}

  async save(b: Batch): Promise<number> {
    const c = await this.pool.connect();
    try {
      await c.query("BEGIN");
      await c.query(
        `INSERT INTO node (id, fw, last_seen) VALUES ($1, $2, now())
         ON CONFLICT (id) DO UPDATE SET fw = EXCLUDED.fw, last_seen = now()`,
        [b.node, b.fw],
      );
      let inserted = 0;
      if (b.events.length) {
        const res = await c.query(
          `INSERT INTO event (node_id, seq, type, value, uptime_s)
           SELECT $1, * FROM unnest($2::bigint[], $3::event_type[], $4::smallint[], $5::bigint[])
           ON CONFLICT DO NOTHING`,
          [b.node, b.events.map((e) => e.seq), b.events.map((e) => e.type), b.events.map((e) => e.v), b.events.map((e) => e.t)],
        );
        inserted = res.rowCount ?? 0;
      }
      // En omsänd batch (svaret tappades) ger inga nya rader. Då har dess förlustsiffra
      // redan räknats och ska inte läggas på en gång till.
      if (b.dropped > 0 && (inserted > 0 || b.events.length === 0)) {
        await c.query("UPDATE node SET dropped_total = dropped_total + $2 WHERE id = $1", [b.node, b.dropped]);
      }
      await c.query("COMMIT");
      return inserted;
    } catch (err) {
      await c.query("ROLLBACK");
      throw err;
    } finally {
      c.release();
    }
  }
}
