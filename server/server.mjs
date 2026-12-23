// Dungeon Descent Global Leaderboard & Accounts API Server
// Zero external dependencies (Node.js 22+ built-ins only) — lightweight for Oracle Free Tier Micro VM.

import fs from "node:fs";
import http from "node:http";
import path from "node:path";
import { fileURLToPath } from "node:url";
import { GameDatabase } from "./db.mjs";

const __dirname = path.dirname(fileURLToPath(import.meta.url));
const MAX_BODY_BYTES = 32 * 1024; // 32 KB cap protects 1 GB Micro VM

const STATIC_MIME = {
  ".html": "text/html; charset=utf-8",
  ".css": "text/css; charset=utf-8",
  ".js": "application/javascript; charset=utf-8",
  ".mjs": "application/javascript; charset=utf-8",
  ".json": "application/json; charset=utf-8",
  ".txt": "text/plain; charset=utf-8",
  ".png": "image/png",
  ".jpg": "image/jpeg",
  ".jpeg": "image/jpeg",
  ".webp": "image/webp",
  ".svg": "image/svg+xml",
  ".ico": "image/x-icon",
  ".ttf": "font/ttf",
  ".woff2": "font/woff2",
  ".ogg": "audio/ogg",
  ".mp3": "audio/mpeg",
  ".wav": "audio/wav",
  ".mp4": "video/mp4",
  ".webm": "video/webm"
};

const SESSION_COOKIE_NAME = "dd_session";
const SESSION_COOKIE_MAX_AGE_SEC = 30 * 24 * 60 * 60; // 30 days
const STATIC_CSP = [
  "default-src 'self'",
  "script-src 'self'",
  "style-src 'self' 'unsafe-inline' https://fonts.googleapis.com",
  "font-src 'self' https://fonts.gstatic.com",
  "img-src 'self' data:",
  "media-src 'self'",
  "connect-src 'self' https://dungeondescent.duckdns.org",
  "frame-ancestors 'none'",
  "base-uri 'self'",
  "form-action 'self'"
].join("; ");

function pipeFileSafely(stream, res) {
  stream.on("error", () => {
    if (!res.headersSent) {
      res.writeHead(500, { "Content-Type": "text/plain; charset=utf-8" });
      res.end("Internal Server Error");
    } else if (!res.writableEnded) {
      res.destroy();
    }
  });
  stream.pipe(res);
}

async function serveStaticFile(req, res, staticRoot, pathname) {
  let decoded;
  try {
    decoded = decodeURIComponent(pathname);
  } catch {
    res.writeHead(400);
    res.end("Bad Request");
    return true;
  }
  const rel = decoded === "/" ? "index.html" : decoded.replace(/^\/+/, "");
  const fullPath = path.resolve(staticRoot, rel);
  const rootPrefix = staticRoot.endsWith(path.sep) ? staticRoot : staticRoot + path.sep;
  if (fullPath !== staticRoot && !fullPath.startsWith(rootPrefix)) {
    res.writeHead(404);
    res.end("Not Found");
    return true;
  }

  let stat;
  try {
    stat = await fs.promises.stat(fullPath);
  } catch {
    res.writeHead(404);
    res.end("Not Found");
    return true;
  }
  if (!stat.isFile()) {
    res.writeHead(404);
    res.end("Not Found");
    return true;
  }

  const ext = path.extname(fullPath).toLowerCase();
  const contentType = STATIC_MIME[ext] || "application/octet-stream";
  const cacheControl = (rel.startsWith("assets/") || rel.startsWith("media/"))
    ? "public, max-age=604800"
    : "no-cache";
  const size = stat.size;
  const etag = `W/"${size.toString(16)}-${Math.trunc(stat.mtimeMs).toString(16)}"`;
  const lastModified = stat.mtime.toUTCString();
  const range = req.headers.range;

  res.setHeader("X-Content-Type-Options", "nosniff");
  res.setHeader("X-Frame-Options", "DENY");
  res.setHeader("Referrer-Policy", "strict-origin-when-cross-origin");
  res.setHeader("Permissions-Policy", "camera=(), microphone=(), geolocation=()");
  if (ext === ".html") {
    res.setHeader("Content-Security-Policy", STATIC_CSP);
  }
  res.setHeader("Accept-Ranges", "bytes");
  res.setHeader("Cache-Control", cacheControl);
  res.setHeader("ETag", etag);
  res.setHeader("Last-Modified", lastModified);
  res.setHeader("Content-Type", contentType);

  if (!range && req.headers["if-none-match"] === etag) {
    res.writeHead(304);
    res.end();
    return true;
  }

  if (range && /^bytes=\d*-\d*$/.test(range)) {
    const [startStr, endStr] = range.replace(/^bytes=/, "").split("-");
    const start = startStr ? Number(startStr) : Math.max(0, size - Number(endStr));
    const end = endStr ? Math.min(size - 1, Number(endStr)) : size - 1;
    if (!Number.isFinite(start) || !Number.isFinite(end) || start > end || start >= size) {
      res.writeHead(416, { "Content-Range": `bytes */${size}` });
      res.end();
      return true;
    }
    res.writeHead(206, {
      "Content-Range": `bytes ${start}-${end}/${size}`,
      "Content-Length": end - start + 1
    });
    if (req.method === "HEAD") {
      res.end();
      return true;
    }
    pipeFileSafely(fs.createReadStream(fullPath, { start, end }), res);
    return true;
  }

  res.writeHead(200, { "Content-Length": size });
  if (req.method === "HEAD") {
    res.end();
    return true;
  }
  pipeFileSafely(fs.createReadStream(fullPath), res);
  return true;
}

class RateLimiter {
  constructor(maxBuckets = 10_000) {
    this.buckets = new Map();
    this.maxBuckets = maxBuckets;
    this.lastSweep = Date.now();
  }

  check(key, limit, windowMs) {
    const now = Date.now();
    if (now - this.lastSweep > 60_000 || this.buckets.size >= this.maxBuckets) {
      for (const [k, b] of this.buckets) {
        if (b.resetAt <= now) this.buckets.delete(k);
      }
      // Hard cap prevents unbounded memory growth under distributed floods
      while (this.buckets.size >= this.maxBuckets) {
        const oldestKey = this.buckets.keys().next().value;
        if (oldestKey === undefined) break;
        this.buckets.delete(oldestKey);
      }
      this.lastSweep = now;
    }
    let entry = this.buckets.get(key);
    if (!entry || entry.resetAt <= now) {
      entry = { count: 0, resetAt: now + windowMs };
      this.buckets.set(key, entry);
    }
    entry.count++;
    if (entry.count > limit) {
      const retrySec = Math.max(1, Math.ceil((entry.resetAt - now) / 1000));
      return { allowed: false, retrySec };
    }
    return { allowed: true, retrySec: 0 };
  }
}

function parseAllowedOrigins(envVal) {
  const isProd = process.env.NODE_ENV === "production";
  const defaults = [
    "https://dungeondescent.duckdns.org",
    "https://arjunramphal.github.io",
    "https://localhost",
    "capacitor://localhost"
  ];
  if (!isProd || process.env.ALLOW_LOCALHOST_CORS === "1") {
    defaults.push(
      "http://localhost:8000",
      "http://127.0.0.1:8000",
      "http://localhost:5173",
      "http://127.0.0.1:5173"
    );
  }
  const raw = envVal || defaults.join(",");
  return raw.split(",").map((s) => s.trim()).filter(Boolean);
}

function isOriginAllowed(origin, allowed) {
  if (!origin) return false;
  if (allowed.includes("*")) return true;
  if (allowed.includes(origin)) return true;
  // Allow arbitrary localhost/127.0.0.1 dev ports only outside production (or when explicitly enabled)
  const allowDevLocalhost = process.env.NODE_ENV !== "production" || process.env.ALLOW_LOCALHOST_CORS === "1";
  if (allowDevLocalhost && allowed.some((o) => o.startsWith("http://localhost") || o.startsWith("http://127.0.0.1"))) {
    if (/^http:\/\/(localhost|127\.0\.0\.1)(:\d+)?$/.test(origin)) return true;
  }
  return false;
}

function isLoopbackAddress(addr) {
  if (!addr) return false;
  return addr === "127.0.0.1" || addr === "::1" || addr === "::ffff:127.0.0.1";
}

function getClientIp(req) {
  const remote = req.socket?.remoteAddress || "unknown";
  // Only trust reverse-proxy IP headers when the TCP peer is local loopback (Caddy on 127.0.0.1)
  if (isLoopbackAddress(remote)) {
    const realIp = req.headers["x-real-ip"];
    if (typeof realIp === "string" && realIp.trim()) {
      return realIp.trim();
    }
    const xff = req.headers["x-forwarded-for"];
    if (typeof xff === "string" && xff.trim()) {
      const parts = xff.split(",").map((p) => p.trim()).filter(Boolean);
      if (parts.length > 0) return parts[parts.length - 1];
    }
  }
  return remote;
}

function parseCookies(req) {
  const header = req.headers.cookie;
  const out = {};
  if (typeof header !== "string" || !header) return out;
  for (const part of header.split(";")) {
    const idx = part.indexOf("=");
    if (idx <= 0) continue;
    const k = part.slice(0, idx).trim();
    const v = part.slice(idx + 1).trim();
    if (k) out[k] = v;
  }
  return out;
}

function getSessionToken(req) {
  const cookies = parseCookies(req);
  if (cookies[SESSION_COOKIE_NAME]) {
    return cookies[SESSION_COOKIE_NAME];
  }
  const auth = req.headers.authorization;
  if (typeof auth !== "string") return null;
  const match = /^Bearer\s+(.+)$/i.exec(auth.trim());
  return match ? match[1].trim() : null;
}

function isSecureRequest(req) {
  if (req.socket?.encrypted) return true;
  if (isLoopbackAddress(req.socket?.remoteAddress)) {
    const proto = String(req.headers["x-forwarded-proto"] || "").toLowerCase();
    if (proto === "https") return true;
  }
  return false;
}

function setSessionCookie(req, res, token) {
  const parts = [
    `${SESSION_COOKIE_NAME}=${token}`,
    "Path=/api",
    "HttpOnly",
    "SameSite=Lax",
    `Max-Age=${SESSION_COOKIE_MAX_AGE_SEC}`
  ];
  if (isSecureRequest(req)) parts.push("Secure");
  res.setHeader("Set-Cookie", parts.join("; "));
}

function clearSessionCookie(req, res) {
  const parts = [
    `${SESSION_COOKIE_NAME}=`,
    "Path=/api",
    "HttpOnly",
    "SameSite=Lax",
    "Max-Age=0"
  ];
  if (isSecureRequest(req)) parts.push("Secure");
  res.setHeader("Set-Cookie", parts.join("; "));
}

async function readJsonBody(req) {
  const chunks = [];
  let total = 0;
  for await (const chunk of req) {
    total += chunk.length;
    if (total > MAX_BODY_BYTES) {
      throw Object.assign(new Error("Request body too large."), { status: 413 });
    }
    chunks.push(chunk);
  }
  if (total === 0) return {};
  try {
    return JSON.parse(Buffer.concat(chunks).toString("utf8"));
  } catch {
    throw Object.assign(new Error("Invalid JSON body."), { status: 400 });
  }
}

export function createApiServer({
  dbPath = path.join(__dirname, "data", "dungeon_descent.sqlite"),
  staticDir = process.env.STATIC_DIR || "",
  allowedOrigins = parseAllowedOrigins(process.env.ALLOWED_ORIGINS),
  enableRateLimit = true
} = {}) {
  const db = new GameDatabase(dbPath);
  const resolvedStaticDir = staticDir ? path.resolve(staticDir) : "";
  const limiter = new RateLimiter();
  const startedAt = Date.now();

  const purgeTimer = setInterval(() => {
    try { db.purgeExpiredSessions(); } catch {}
  }, 6 * 60 * 60 * 1000);
  purgeTimer.unref();

  function applyHeaders(req, res, noStore = false) {
    const origin = req.headers.origin;
    if (origin && isOriginAllowed(origin, allowedOrigins)) {
      res.setHeader("Access-Control-Allow-Origin", origin);
      res.setHeader("Access-Control-Allow-Credentials", "true");
      res.setHeader("Vary", "Origin");
      res.setHeader("Access-Control-Allow-Methods", "GET, POST, PUT, OPTIONS");
      res.setHeader("Access-Control-Allow-Headers", "Content-Type, Authorization");
      res.setHeader("Access-Control-Max-Age", "86400");
    }
    res.setHeader("X-Content-Type-Options", "nosniff");
    res.setHeader("X-Frame-Options", "DENY");
    res.setHeader("Referrer-Policy", "no-referrer");
    res.setHeader("Permissions-Policy", "camera=(), microphone=(), geolocation=()");
    if (noStore) res.setHeader("Cache-Control", "no-store");
  }

  function sendJson(req, res, status, data, noStore = false) {
    applyHeaders(req, res, noStore);
    const body = JSON.stringify(data);
    res.writeHead(status, {
      "Content-Type": "application/json; charset=utf-8",
      "Content-Length": Buffer.byteLength(body)
    });
    res.end(body);
  }

  const server = http.createServer(async (req, res) => {
    const method = req.method || "GET";
    const url = new URL(req.url || "/", "http://localhost");
    const pathname = url.pathname;
    const ip = getClientIp(req);

    // Serve static Web Edition files for non-/api/* requests when STATIC_DIR is configured
    if (resolvedStaticDir && !pathname.startsWith("/api/") && (method === "GET" || method === "HEAD")) {
      return serveStaticFile(req, res, resolvedStaticDir, pathname);
    }

    if (method === "OPTIONS") {
      applyHeaders(req, res);
      res.writeHead(204);
      res.end();
      return;
    }

    try {
      if (enableRateLimit) {
        const general = limiter.check(`gen:${ip}`, 240, 60_000);
        if (!general.allowed) {
          res.setHeader("Retry-After", String(general.retrySec));
          return sendJson(req, res, 429, { error: "Too many requests. Please slow down." }, true);
        }
      }

      // GET /api/health
      if (method === "GET" && pathname === "/api/health") {
        const stats = db.stats();
        return sendJson(req, res, 200, {
          ok: true,
          service: "dungeon-descent-api",
          version: 1,
          users: stats.users,
          entries: stats.entries,
          uptimeSeconds: Math.floor((Date.now() - startedAt) / 1000)
        });
      }

      // POST /api/auth/register
      if (method === "POST" && pathname === "/api/auth/register") {
        if (enableRateLimit) {
          const rl = limiter.check(`auth:${ip}`, 25, 15 * 60_000);
          if (!rl.allowed) {
            res.setHeader("Retry-After", String(rl.retrySec));
            return sendJson(req, res, 429, { error: "Too many account attempts. Try again later." }, true);
          }
        }
        const body = await readJsonBody(req);
        const result = await db.register(body.username, body.password, body.localCodex);
        setSessionCookie(req, res, result.token);
        return sendJson(req, res, 201, result, true);
      }

      // POST /api/auth/login
      if (method === "POST" && pathname === "/api/auth/login") {
        if (enableRateLimit) {
          const rl = limiter.check(`auth:${ip}`, 30, 15 * 60_000);
          if (!rl.allowed) {
            res.setHeader("Retry-After", String(rl.retrySec));
            return sendJson(req, res, 429, { error: "Too many sign-in attempts. Try again later." }, true);
          }
        }
        const body = await readJsonBody(req);
        const result = await db.login(body.username, body.password, body.localCodex);
        setSessionCookie(req, res, result.token);
        return sendJson(req, res, 200, result, true);
      }

      // POST /api/auth/logout
      if (method === "POST" && pathname === "/api/auth/logout") {
        const token = getSessionToken(req);
        if (token) db.logout(token);
        clearSessionCookie(req, res);
        return sendJson(req, res, 200, { ok: true }, true);
      }

      // POST /api/auth/logout-all
      if (method === "POST" && pathname === "/api/auth/logout-all") {
        const auth = db.authenticate(getSessionToken(req));
        if (!auth) return sendJson(req, res, 401, { error: "Not signed in." }, true);
        db.logoutAll(auth.user.id);
        clearSessionCookie(req, res);
        return sendJson(req, res, 200, { ok: true }, true);
      }

      // GET /api/auth/me
      if (method === "GET" && pathname === "/api/auth/me") {
        const auth = db.authenticate(getSessionToken(req));
        if (!auth) return sendJson(req, res, 401, { error: "Not signed in." }, true);
        return sendJson(req, res, 200, { user: auth.user, codex: auth.codex }, true);
      }

      // PUT /api/codex
      if (method === "PUT" && pathname === "/api/codex") {
        const auth = db.authenticate(getSessionToken(req));
        if (!auth) return sendJson(req, res, 401, { error: "Sign in to sync your Codex." }, true);
        const body = await readJsonBody(req);
        const merged = db.syncCodex(auth.user.id, body.codex ?? body);
        return sendJson(req, res, 200, { codex: merged }, true);
      }

      // GET /api/leaderboard
      if (method === "GET" && pathname === "/api/leaderboard") {
        const mineOnly = url.searchParams.get("mine") === "1";
        let filterUserId = null;
        if (mineOnly) {
          const auth = db.authenticate(getSessionToken(req));
          if (!auth) return sendJson(req, res, 401, { error: "Sign in to filter your own runs." }, true);
          filterUserId = auth.user.id;
        }
        const result = db.queryLeaderboard({
          difficulty: url.searchParams.get("difficulty") ?? "0",
          hero: url.searchParams.get("hero") ?? "-1",
          ending: url.searchParams.get("ending") ?? "0",
          page: url.searchParams.get("page") ?? "1",
          pageSize: url.searchParams.get("pageSize") ?? "10",
          userId: filterUserId
        });
        return sendJson(req, res, 200, result);
      }

      // POST /api/leaderboard
      if (method === "POST" && pathname === "/api/leaderboard") {
        if (enableRateLimit) {
          const rl = limiter.check(`score:${ip}`, 40, 15 * 60_000);
          if (!rl.allowed) {
            res.setHeader("Retry-After", String(rl.retrySec));
            return sendJson(req, res, 429, { error: "Too many score submissions. Please wait." }, true);
          }
        }
        const auth = db.authenticate(getSessionToken(req));
        if (!auth) return sendJson(req, res, 401, { error: "Sign in to post scores to the Global Leaderboard." }, true);
        const body = await readJsonBody(req);
        const result = db.submitScore(auth.user, body);
        return sendJson(req, res, 201, result, true);
      }

      return sendJson(req, res, 404, { error: "Not found." });
    } catch (err) {
      const status = Number(err?.status) || 500;
      const message = status >= 500 ? "Internal server error." : err.message;
      if (status >= 500) {
        console.error("[dungeon-descent-api]", err);
      }
      return sendJson(req, res, status, { error: message }, true);
    }
  });

  // Explicit HTTP timeout hardening against slow-loris / stalled connections (SEC-07)
  server.headersTimeout = 15_000;
  server.requestTimeout = 30_000;
  server.keepAliveTimeout = 10_000;

  server.on("close", () => {
    clearInterval(purgeTimer);
    db.close();
  });

  return { server, db };
}

// Run directly when executed as main entry point
if (process.argv[1] && path.resolve(process.argv[1]) === fileURLToPath(import.meta.url)) {
  const host = process.env.HOST || "127.0.0.1";
  const port = Number(process.env.PORT || 8787);
  const dbPath = process.env.DB_PATH || path.join(__dirname, "data", "dungeon_descent.sqlite");
  const { server } = createApiServer({ dbPath });
  server.listen(port, host, () => {
    console.log(`Dungeon Descent API listening on http://${host}:${port} (DB: ${dbPath})`);
  });
  const shutdown = () => {
    server.close(() => process.exit(0));
  };
  process.on("SIGINT", shutdown);
  process.on("SIGTERM", shutdown);
}
