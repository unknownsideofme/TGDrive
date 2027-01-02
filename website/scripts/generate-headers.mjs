import crypto from "node:crypto";
import fs from "node:fs";
import path from "node:path";

const root = path.resolve(import.meta.dirname, "..");
const outDir = path.join(root, "out");
if (!fs.existsSync(outDir)) {
  throw new Error("out/ missing — run next build first");
}

function sha256Base64(content) {
  return crypto.createHash("sha256").update(content, "utf8").digest("base64");
}

function extractInlineScriptHashes(html) {
  const hashes = new Set();
  for (const match of html.matchAll(/<script\b([^>]*)>([\s\S]*?)<\/script>/gi)) {
    const attrs = match[1] || "";
    const body = match[2] || "";
    if (/\bsrc\s*=/i.test(attrs)) continue;
    // Skip non-executable JSON-LD data blocks (CSP does not apply to data scripts,
    // keeping hashes strictly limited to executable JavaScript).
    if (/type\s*=\s*["']application\/ld\+json["']/i.test(attrs)) continue;
    if (body.length === 0) continue;
    hashes.add(`'sha256-${sha256Base64(body)}'`);
  }
  return [...hashes];
}

function buildCsp(scriptHashes) {
  const scriptSrc = ["'self'", ...scriptHashes].join(" ");
  return [
    "default-src 'self'",
    `script-src ${scriptSrc}`,
    // Framer Motion writes inline transform/opacity style attributes at runtime.
    "style-src 'self' 'unsafe-inline'",
    "img-src 'self' data: https://api.producthunt.com",
    "font-src 'self'",
    "connect-src 'self'",
    "object-src 'none'",
    "base-uri 'self'",
    "form-action 'none'",
    "frame-ancestors 'none'",
    "upgrade-insecure-requests",
  ].join("; ");
}

const commonHeaders = [
  "Strict-Transport-Security: max-age=31536000; includeSubDomains; preload",
  "X-Content-Type-Options: nosniff",
  "Referrer-Policy: strict-origin-when-cross-origin",
  "Permissions-Policy: camera=(), microphone=(), geolocation=(), interest-cohort=()",
  "Cross-Origin-Opener-Policy: same-origin",
];

const routes = [
  { route: "/", file: "index.html" },
  { route: "/download/", file: "download/index.html" },
  { route: "/guide/", file: "guide/index.html" },
  { route: "/404.html", file: "404.html" },
];

const blocks = [];

// Immutable long-term caching for hashed Next.js assets (CSS/JS/fonts)
blocks.push(
  [
    "/_next/static/*",
    "  Cache-Control: public, max-age=31536000, immutable",
  ].join("\n")
);

// Static images/icons
blocks.push(
  [
    "/assets/*",
    "  Cache-Control: public, max-age=86400, stale-while-revalidate=604800",
  ].join("\n")
);

// Global security baseline
blocks.push(
  [
    "/*",
    ...commonHeaders.map((h) => `  ${h}`),
  ].join("\n")
);

// Route-specific hash-locked CSP (zero 'unsafe-inline', zero 'unsafe-eval' in script-src)
for (const entry of routes) {
  const html = fs.readFileSync(path.join(outDir, entry.file), "utf8");
  const hashes = extractInlineScriptHashes(html);
  const csp = buildCsp(hashes);
  blocks.push(
    [
      entry.route,
      `  Content-Security-Policy: ${csp}`,
    ].join("\n")
  );
  if (entry.route === "/") {
    blocks.push(
      [
        "/index.html",
        `  Content-Security-Policy: ${csp}`,
      ].join("\n")
    );
  }
}

fs.writeFileSync(path.join(outDir, "_headers"), blocks.join("\n\n") + "\n");
console.log(`Generated out/_headers with hash-locked script-src CSP for ${routes.length} routes.`);
