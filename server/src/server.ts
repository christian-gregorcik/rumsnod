import pg from "pg";
import { createServer } from "./app.js";
import { PgStore } from "./store.js";

const pool = new pg.Pool({ connectionString: process.env.DATABASE_URL });
const port = Number(process.env.PORT ?? 3000);
createServer(new PgStore(pool)).listen(port, () => console.log(`ingest lyssnar på :${port}`));
