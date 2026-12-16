import http from "node:http";
import type { Store } from "./store.js";
import { parseBatch } from "./validate.js";

const MAX_BODY = 64 * 1024;

export function createServer(store: Store): http.Server {
  return http.createServer(async (req, res) => {
    const send = (code: number, body: object) => {
      res.writeHead(code, { "content-type": "application/json" }).end(JSON.stringify(body));
    };
    if (req.method === "GET" && req.url === "/health") return send(200, { status: "ok" });
    if (req.method !== "POST" || req.url !== "/ingest") return send(404, { error: "hittades inte" });

    let size = 0;
    const chunks: Buffer[] = [];
    for await (const chunk of req) {
      size += (chunk as Buffer).length;
      if (size > MAX_BODY) return send(413, { error: "för stor batch" });
      chunks.push(chunk as Buffer);
    }
    let batch;
    try {
      batch = parseBatch(JSON.parse(Buffer.concat(chunks).toString("utf8")));
    } catch (e) {
      return send(400, { error: (e as Error).message });
    }
    try {
      const inserted = await store.save(batch);
      send(200, { received: batch.events.length, inserted });
    } catch (e) {
      console.error("databasfel", e);
      send(503, { error: "kunde inte spara, försök igen" }); // noden behåller batchen och försöker igen
    }
  });
}
