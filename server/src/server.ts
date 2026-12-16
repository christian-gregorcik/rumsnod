import pg from "pg";
import { createApp } from "./app.js";
import { PgStore } from "./store.js";

function env(name: string): string {
  const v = process.env[name];
  if (!v) {
    console.error(`missing ${name}`);
    process.exit(1);
  }
  return v;
}

const adminToken = env("ADMIN_TOKEN");
if (adminToken.length < 32) {
  console.error("ADMIN_TOKEN must be at least 32 characters");
  process.exit(1);
}

const pool = new pg.Pool({ connectionString: env("DATABASE_URL"), max: 10 });
const log = (msg: string, extra: Record<string, unknown> = {}) =>
  console.log(JSON.stringify({ time: new Date().toISOString(), msg, ...extra }));

const server = createApp({ store: new PgStore(pool), adminToken, log });
// Slow clients should not be able to hold connections open forever.
server.headersTimeout = 10_000;
server.requestTimeout = 15_000;

const port = Number(process.env.PORT ?? 3000);
server.listen(port, () => log("listening", { port }));

function shutdown() {
  log("shutting down");
  server.close(() => pool.end().then(() => process.exit(0)));
  setTimeout(() => process.exit(1), 10_000).unref();
}
process.on("SIGTERM", shutdown);
process.on("SIGINT", shutdown);
