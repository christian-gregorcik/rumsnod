// Registers a node and prints its key once. Usage: npm run add-node -- rum-412 "Room 412"
import pg from "pg";
import { generateNodeKey } from "../src/auth.js";

const [nodeId, room] = process.argv.slice(2);
if (!nodeId) {
  console.error('usage: npm run add-node -- <node-id> ["room name"]');
  process.exit(1);
}

const { key, hash } = generateNodeKey(nodeId);
const pool = new pg.Pool({ connectionString: process.env.DATABASE_URL });
try {
  await pool.query(
    `INSERT INTO node (id, room, key_hash) VALUES ($1, $2, $3)
     ON CONFLICT (id) DO UPDATE SET key_hash = EXCLUDED.key_hash, room = COALESCE(EXCLUDED.room, node.room), active = true`,
    [nodeId, room ?? null, hash],
  );
  console.log(`Node ${nodeId} registered. Put this in config.h as NODE_KEY (it is not stored and cannot be shown again):`);
  console.log(key);
} finally {
  await pool.end();
}
