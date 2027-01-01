import assert from "node:assert/strict";
import fs from "node:fs";
import path from "node:path";

const root = path.resolve(import.meta.dirname, "..");
const outDir = path.join(root, "out");
const SITE_URL = "https://tgdrive.devs.surf";
assert.ok(fs.existsSync(outDir), "out/ directory missing — run npm run build first");

const routes = [
  { file: "index.html", canonical: `${SITE_URL}/` },
  { file: "download/index.html", canonical: `${SITE_URL}/download/` },
  { file: "guide/index.html", canonical: `${SITE_URL}/guide/` },
];
const tokens = fs.readFileSync(path.join(root, "src/styles/tokens.css"), "utf8");
const styles = fs.readFileSync(path.join(root, "src/styles/globals.css"), "utf8");
const allCss = tokens + "\n" + styles;

const seenTitles = new Set();
const seenDescs = new Set();
const seenCanonicals = new Set();
const validPaths = new Set(["/", "/download/", "/guide/", "/manifest.webmanifest"]);

// 1. Technical SEO + Search Engine Readiness + Security checks on exported HTML
for (const { file, canonical } of routes) {
  const html = fs.readFileSync(path.join(outDir, file), "utf8");

  const titleMatch = html.match(/<title>([^<]+)<\/title>/);
  assert.ok(titleMatch, `${file}: missing title`);
  assert.ok(!seenTitles.has(titleMatch[1]), `${file}: duplicate title "${titleMatch[1]}"`);
  seenTitles.add(titleMatch[1]);

  const descMatch = html.match(/<meta name="description" content="([^"]+)"/);
  assert.ok(descMatch, `${file}: missing description`);
  assert.ok(!seenDescs.has(descMatch[1]), `${file}: duplicate description`);
  seenDescs.add(descMatch[1]);

  const canonMatch = html.match(/<link rel="canonical" href="([^"]+)"/);
  assert.ok(canonMatch, `${file}: missing canonical URL`);
  assert.equal(canonMatch[1], canonical, `${file}: canonical mismatch`);
  assert.ok(!seenCanonicals.has(canonMatch[1]), `${file}: duplicate canonical`);
  seenCanonicals.add(canonMatch[1]);

  // No accidental noindex on indexable pages
  assert.doesNotMatch(html, /<meta name="robots" content="[^"]*noindex/i, `${file}: accidental noindex`);

  // No staging/wrong canonical origin leaked
  assert.doesNotMatch(html, /unknownsideofme\.github\.io/, `${file}: old github.io canonical leaked`);

  // Open Graph, Twitter, favicon, apple-touch-icon, manifest, referrer
  assert.match(html, /<meta property="og:title" content=".+"/, `${file}: missing og:title`);
  assert.match(html, /<meta property="og:description" content=".+"/, `${file}: missing og:description`);
  assert.match(html, /<meta property="og:url" content="https:\/\/tgdrive\.devs\.surf\//, `${file}: missing og:url`);
  assert.match(html, /property="og:image" content="https:\/\/tgdrive\.devs\.surf\/assets\/og-preview\.png"/, `${file}: og:image must use canonical URL`);
  assert.match(html, /<meta name="twitter:card" content="summary_large_image"/, `${file}: missing twitter:card`);
  assert.match(html, /rel="apple-touch-icon"/, `${file}: missing apple-touch-icon`);
  assert.match(html, /rel="manifest" href="\/manifest\.webmanifest"/, `${file}: missing webmanifest link`);
  assert.match(html, /<meta name="referrer" content="strict-origin-when-cross-origin"/, `${file}: missing referrer`);

  // No private data leaks or AI-slop filler words
  assert.doesNotMatch(html, /5637487978|5ec64dafc09e05e592c5063aee55a371/, `${file}: private data leaked`);
  assert.doesNotMatch(html, /\b(seamless|seamlessly|cutting-edge|unlock|empower|revolutionize|leverage|effortlessly|robust|next-gen)\b/i, `${file}: AI-slop word detected`);

  // Every target="_blank" must include rel="noopener noreferrer"
  for (const m of html.matchAll(/<a\b[^>]*target="_blank"[^>]*>/g)) {
    assert.match(m[0], /rel="noopener noreferrer"/, `${file}: missing noopener noreferrer on ${m[0]}`);
  }

  // Every internal href starting with "/" (not "//") must map to a real route or asset
  for (const m of html.matchAll(/href="(\/[^"#?]*)/g)) {
    const p = m[1];
    if (p.startsWith("/_next/") || p.startsWith("/assets/")) continue;
    const normalized = p.endsWith("/") ? p : `${p}/`;
    assert.ok(validPaths.has(p) || validPaths.has(normalized), `${file}: broken internal link "${p}"`);
  }

  // Every <img> must have an alt attribute
  for (const m of html.matchAll(/<img\b[^>]*>/g)) {
    assert.match(m[0], /\balt="/, `${file}: img missing alt attribute: ${m[0]}`);
  }

  // Skip link, single h1, main landmark
  assert.match(html, /class="skip-link"/, `${file}: missing skip link`);
  assert.equal((html.match(/<h1\b/g) || []).length, 1, `${file}: must have exactly one h1`);
  assert.match(html, /<main id="main">/, `${file}: missing main landmark`);
}

// 404 must be noindex
const notFoundHtml = fs.readFileSync(path.join(outDir, "404.html"), "utf8");
assert.match(notFoundHtml, /noindex/i, "404.html must include noindex");

// SoftwareApplication JSON-LD on homepage parses cleanly and matches canonical URL
const homeHtml = fs.readFileSync(path.join(outDir, "index.html"), "utf8");
const ldMatch = homeHtml.match(/<script type="application\/ld\+json">([\s\S]*?)<\/script>/);
assert.ok(ldMatch, "index.html missing SoftwareApplication JSON-LD");
const ld = JSON.parse(ldMatch[1]);
assert.equal(ld["@type"], "SoftwareApplication");
assert.equal(ld.url, `${SITE_URL}/`);
assert.match(ld.downloadUrl, /^https:\/\/github\.com\/unknownsideofme\/TGDrive\/releases\/download\/v\d+\.\d+\.\d+\/TGDrive-macos-arm64\.dmg$/);

// robots.txt, sitemap.xml, manifest.webmanifest, assets
const robotsTxt = fs.readFileSync(path.join(outDir, "robots.txt"), "utf8");
assert.match(robotsTxt, /Allow:\s*\//);
assert.match(robotsTxt, /Sitemap:\s*https:\/\/tgdrive\.devs\.surf\/sitemap\.xml/);

const sitemapXml = fs.readFileSync(path.join(outDir, "sitemap.xml"), "utf8");
const locs = [...sitemapXml.matchAll(/<loc>([^<]+)<\/loc>/g)].map((m) => m[1]);
assert.deepEqual(
  locs.sort(),
  [`${SITE_URL}/`, `${SITE_URL}/download/`, `${SITE_URL}/guide/`].sort(),
  "sitemap.xml must contain strictly the 3 canonical indexable URLs"
);

assert.ok(fs.existsSync(path.join(outDir, "manifest.webmanifest")), "manifest.webmanifest missing");
assert.ok(fs.statSync(path.join(outDir, "assets/og-preview.png")).size > 10_000, "og-preview.png too small");
assert.ok(fs.statSync(path.join(outDir, "assets/apple-touch-icon.png")).size > 1_000, "apple-touch-icon.png missing");

// _headers security headers & hash-locked CSP (no unsafe-inline / unsafe-eval in script-src)
const headers = fs.readFileSync(path.join(outDir, "_headers"), "utf8");
assert.match(headers, /Strict-Transport-Security:/);
assert.match(headers, /X-Content-Type-Options:\s*nosniff/);
assert.match(headers, /Referrer-Policy:\s*strict-origin-when-cross-origin/);
assert.match(headers, /Permissions-Policy:/);
assert.match(headers, /frame-ancestors 'none'/);
for (const m of headers.matchAll(/script-src\s+([^;]+);/g)) {
  assert.doesNotMatch(m[1], /unsafe-inline|unsafe-eval/, `unsafe directive in script-src: ${m[1]}`);
  assert.match(m[1], /'sha256-[A-Za-z0-9+/=]+'/, "script-src should contain exact SHA-256 hashes");
}

// 2. React / TypeScript source security checks
function walk(dir) {
  const results = [];
  for (const entry of fs.readdirSync(dir, { withFileTypes: true })) {
    const full = path.join(dir, entry.name);
    if (entry.isDirectory()) results.push(...walk(full));
    else if (/\.(ts|tsx)$/.test(entry.name)) results.push(full);
  }
  return results;
}

for (const file of walk(path.join(root, "src"))) {
  const src = fs.readFileSync(file, "utf8");
  const rel = path.relative(root, file);
  if (rel === "src/components/JsonLd.tsx") {
    assert.match(src, /replace\(\/</g, "JsonLd.tsx must escape '<' characters");
  } else {
    assert.doesNotMatch(src, /dangerouslySetInnerHTML|innerHTML|outerHTML|document\.write|\beval\(|new Function/, `${rel}: unsafe DOM/eval`);
  }
  assert.doesNotMatch(src, /style=\{\{/, `${rel}: avoid inline style objects`);
  if (rel.startsWith("src/app/") && rel.endsWith("page.tsx")) {
    assert.doesNotMatch(src, /^"use client"/m, `${rel}: route page should stay a Server Component`);
  }
}

// 3. No hardcoded release metadata or analytics IDs
const siteData = fs.readFileSync(path.join(root, "src/data/site.ts"), "utf8");
assert.doesNotMatch(siteData, /[a-f0-9]{64}/i, "site.ts must not hardcode SHA-256 checksums");
assert.doesNotMatch(siteData, /v\d+\.\d+\.\d+/, "site.ts must not hardcode release versions");
const analyticsSrc = fs.readFileSync(path.join(root, "src/lib/analytics.ts"), "utf8");
assert.doesNotMatch(analyticsSrc, /G-[A-Z0-9]{6,}/, "analytics.ts must not hardcode a fake GA measurement ID");

// Download page contains fetched release DMG URL & SHA-256
const downloadHtml = fs.readFileSync(path.join(outDir, "download/index.html"), "utf8");
assert.match(downloadHtml, /releases\/download\/v\d+\.\d+\.\d+\/TGDrive-macos-arm64\.dmg/, "download page missing fetched DMG URL");
assert.match(downloadHtml, /[a-f0-9]{64}/, "download page missing fetched SHA-256 checksum");

// 4. CSS & 17-point checks
assert.match(styles, /min-height:\s*100vh;[\s\S]*min-height:\s*100svh;/, "missing 100svh with vh fallback (#15)");
assert.match(styles, /:focus-visible\s*\{[^}]*outline:\s*2px solid/, "missing visible focus ring (#11)");
assert.doesNotMatch(styles, /outline:\s*(none|0)\b/, "bare outline removal forbidden (#11)");
assert.match(styles, /font-variant-numeric:\s*slashed-zero/, "missing slashed-zero (#7)");
assert.match(styles, /font-feature-settings:\s*"zero"\s*1/, "missing OpenType zero feature (#7)");
assert.match(styles, /hanging-punctuation:\s*first allow-end last/, "missing hanging-punctuation (#17)");
assert.match(styles, /overflow-x:\s*clip/, "missing overflow-x clip (#12)");
assert.match(styles, /prefers-reduced-motion/, "missing reduced-motion (#3)");
assert.match(styles, /\.btn\s*\{[^}]*white-space:\s*nowrap/, "buttons must stay on one line (#5)");
assert.match(styles, /\.code-row code\.checksum[\s\S]*?white-space:\s*normal/, "checksum must wrap inside code-row");
assert.doesNotMatch(allCss, /box-shadow:[^;]*(#000|rgba\(\s*0\s*,\s*0\s*,\s*0)/i, "neutral black shadow found (#16)");
for (const m of allCss.matchAll(/font-weight:\s*(\d+)/g)) {
  assert.ok(Number(m[1]) >= 400, `thin font-weight ${m[1]} found (#13)`);
}
for (const m of styles.matchAll(/font-size:\s*([0-9.]+)rem/g)) {
  assert.ok(Number(m[1]) >= 0.8125, `small font-size ${m[1]}rem found (#13)`);
}

console.log(`PASS: SEO, robots/sitemap/manifest/JSON-LD, hash-locked CSP headers, security, and 17-point CSS checks passed for ${routes.length} routes + 404.`);
