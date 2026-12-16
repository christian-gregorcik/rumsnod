import { createHash, randomBytes, timingSafeEqual } from "node:crypto";
import { NODE_ID } from "./validate.js";

/**
 * Node keys look like "rum-412.<secret>". The node id up front lets us look up
 * the right hash before reading the body. Only a SHA-256 of the secret is
 * stored, so a database leak does not hand out working keys. The secret is 32
 * random bytes, so a fast hash is fine here (no password-style stretching needed).
 */
export function generateNodeKey(nodeId: string): { key: string; hash: string } {
  if (!NODE_ID.test(nodeId)) throw new Error("invalid node id");
  const secret = randomBytes(32).toString("base64url");
  return { key: `${nodeId}.${secret}`, hash: hashSecret(secret) };
}

export function hashSecret(secret: string): string {
  return createHash("sha256").update(secret).digest("hex");
}

export function parseBearer(header: string | undefined): { nodeId: string; secret: string } | null {
  if (!header?.startsWith("Bearer ")) return null;
  const token = header.slice(7).trim();
  const dot = token.indexOf(".");
  if (dot < 1 || dot > 32) return null;
  const nodeId = token.slice(0, dot);
  const secret = token.slice(dot + 1);
  if (!NODE_ID.test(nodeId) || secret.length < 20 || secret.length > 100) return null;
  return { nodeId, secret };
}

export function safeEqual(a: string, b: string): boolean {
  const x = Buffer.from(a);
  const y = Buffer.from(b);
  return x.length === y.length && timingSafeEqual(x, y);
}
