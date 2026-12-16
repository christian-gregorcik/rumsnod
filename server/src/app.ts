import http from "node:http";
import { hashSecret, parseBearer, safeEqual } from "./auth.js";
import { RateLimiter } from "./rateLimit.js";
import type { Store } from "./store.js";
import { parseBatch, ValidationError } from "./validate.js";

export interface AppOptions {
  store: Store;
  adminToken: string;
  maxBody?: number;
  log?: (msg: string, extra?: Record<string, unknown>) => void;
  now?: () => number;
}

class HttpError extends Error {
  constructor(
    readonly status: number,
    message: string,
  ) {
    super(message);
  }
}

export function createApp(opts: AppOptions): http.Server {
  const { store, adminToken } = opts;
  const maxBody = opts.maxBody ?? 64 * 1024;
  const log = opts.log ?? (() => {});
  const now = opts.now ?? Date.now;

  // A node sends a batch every few seconds at most; 1/s with a burst of 10 is generous.
  const perNode = new RateLimiter(10, 1, now);
  // Failed auth attempts per client address, to slow down key guessing.
  const failedAuth = new RateLimiter(20, 20 / 60, now);

  async function readJson(req: http.IncomingMessage): Promise<unknown> {
    const type = req.headers["content-type"] ?? "";
    if (!type.toLowerCase().startsWith("application/json")) throw new HttpError(415, "expected application/json");
    const declared = Number(req.headers["content-length"] ?? 0);
    if (declared > maxBody) throw new HttpError(413, "batch too large");

    const chunks: Buffer[] = [];
    let size = 0;
    for await (const chunk of req) {
      size += (chunk as Buffer).length;
      if (size > maxBody) throw new HttpError(413, "batch too large");
      chunks.push(chunk as Buffer);
    }
    try {
      return JSON.parse(Buffer.concat(chunks).toString("utf8"));
    } catch {
      throw new HttpError(400, "invalid JSON");
    }
  }

  function clientIp(req: http.IncomingMessage): string {
    return req.socket.remoteAddress ?? "unknown";
  }

  async function ingest(req: http.IncomingMessage) {
    const ip = clientIp(req);
    const cred = parseBearer(req.headers.authorization);
    const expected = cred ? await store.keyHash(cred.nodeId) : null;
    // Hash and compare even when the node is unknown, so timing says nothing about which ids exist.
    const ok = cred !== null && safeEqual(hashSecret(cred.secret), expected ?? "0".repeat(64)) && expected !== null;
    if (!ok) {
      if (!failedAuth.take(ip)) throw new HttpError(429, "too many failed attempts");
      log("auth failed", { ip, node: cred?.nodeId });
      throw new HttpError(401, "invalid or missing node key");
    }
    if (!perNode.take(cred.nodeId)) throw new HttpError(429, "slow down");

    let batch;
    try {
      batch = parseBatch(await readJson(req));
    } catch (e) {
      if (e instanceof ValidationError) throw new HttpError(400, e.message);
      throw e;
    }
    if (batch.node !== cred.nodeId) throw new HttpError(403, "key does not belong to this node");

    const inserted = await store.save(batch, new Date(now()));
    if (batch.dropped > 0) log("node reported lost events", { node: batch.node, dropped: batch.dropped });
    return { received: batch.events.length, inserted };
  }

  async function rooms(req: http.IncomingMessage) {
    const header = req.headers.authorization ?? "";
    if (!header.startsWith("Bearer ") || !safeEqual(header.slice(7), adminToken)) {
      if (!failedAuth.take(clientIp(req))) throw new HttpError(429, "too many failed attempts");
      throw new HttpError(401, "admin token required");
    }
    return { rooms: await store.rooms() };
  }

  return http.createServer(async (req, res) => {
    const send = (status: number, body: unknown) => {
      res.writeHead(status, {
        "content-type": "application/json; charset=utf-8",
        "cache-control": "no-store",
        "x-content-type-options": "nosniff",
      });
      res.end(JSON.stringify(body));
    };

    const path = (req.url ?? "/").split("?")[0];
    try {
      if (req.method === "GET" && path === "/health") return send(200, { status: "ok" });
      if (req.method === "POST" && path === "/ingest") return send(200, await ingest(req));
      if (req.method === "GET" && path === "/rooms") return send(200, await rooms(req));
      return send(404, { error: "not found" });
    } catch (e) {
      if (e instanceof HttpError) {
        if (e.status === 413) res.setHeader("connection", "close");
        return send(e.status, { error: e.message });
      }
      log("unexpected error", { error: String(e) });
      // The node keeps the batch and retries on anything that isn't 200.
      return send(503, { error: "could not store the batch, try again" });
    }
  });
}
