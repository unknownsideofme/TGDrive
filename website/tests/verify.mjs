import assert from "node:assert/strict";
import fs from "node:fs";
import path from "node:path";

const root = path.resolve(import.meta.dirname, "..");
const outDir = path.join(root, "out");
assert.ok(fs.existsSync(outDir), "out/ directory missing — run npm run build first");

const pages = ["index.html", "download/index.html", "guide/index.html"];
const tokens = fs.readFileSync(path.join(root, "src/styles/tokens.css"), "utf8");
const styles = fs.readFileSync(path.join(root, "src/styles/globals.css"), "utf8");
const allCss = tokens + "\n" + styles;

// 1. Built HTML checks (meta, OG, Twitter, security, accessibility, anti-slop)
for (const page of pages) {
  const html = fs.readFileSync(path.join(outDir, page), "utf8");

  assert.match(html, /<title>.+<\/title>/, `${page}: missing title`);
  assert.match(html, /<meta name="description" content=".+"/, `${page}: missing description`);
  assert.match(html, /<meta property="og:title" content=".+"/, `${page}: missing og:title`);
  assert.match(html, /<meta property="og:description" content=".+"/, `${page}: missing og:description`);
  assert.match(html, /property="og:image" content="[^"]*\/assets\/og-preview\.png"/, `${page}: missing og:image`);
  assert.match(html, /<meta name="twitter:card" content="summary_large_image"/, `${page}: missing twitter:card`);
  assert.match(html, /name="twitter:image" content="[^"]*\/assets\/og-preview\.png"/, `${page}: missing twitter:image`);
  assert.match(html, /<meta name="referrer" content="strict-origin-when-cross-origin"/, `${page}: missing referrer`);

  assert.doesNotMatch(html, /5637487978|5ec64dafc09e05e592c5063aee55a371/, `${page}: private data leaked`);
  assert.doesNotMatch(
    html,
    /\b(seamless|seamlessly|cutting-edge|unlock|empower|revolutionize|leverage|effortlessly|robust|next-gen)\b/i,
    `${page}: AI-slop phrase detected`
  );

  // Every target="_blank" must include rel="noopener noreferrer"
  for (const m of html.matchAll(/<a\b[^>]*target="_blank"[^>]*>/g)) {
    assert.match(m[0], /rel="noopener noreferrer"/, `${page}: missing noopener noreferrer on ${m[0]}`);
  }

  // Skip link, single h1, main landmark
  assert.match(html, /class="skip-link"/, `${page}: missing skip link`);
  assert.equal((html.match(/<h1\b/g) || []).length, 1, `${page}: must have exactly one h1`);
  assert.match(html, /<main id="main">/, `${page}: missing main landmark`);
}

assert.ok(fs.existsSync(path.join(outDir, "404.html")), "404.html not exported");
assert.ok(fs.statSync(path.join(outDir, "assets/og-preview.png")).size > 10_000, "og-preview.png missing or too small");

// 2. React / TypeScript source hygiene & Server Component default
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
  assert.doesNotMatch(src, /dangerouslySetInnerHTML|innerHTML|outerHTML|document\.write|\beval\(|new Function/, `${rel}: unsafe DOM/eval`);
  assert.doesNotMatch(src, /style=\{\{/, `${rel}: avoid inline style objects`);
  if (rel.startsWith("src/app/") && rel.endsWith("page.tsx")) {
    assert.doesNotMatch(src, /^"use client"/m, `${rel}: route page should stay a Server Component`);
  }
}

// 3. 17-point UI/UX CSS checks
assert.match(styles, /min-height:\s*100vh;[\s\S]*min-height:\s*100svh;/, "missing 100svh with vh fallback (#15)");
assert.match(styles, /:focus-visible\s*\{[^}]*outline:\s*2px solid/, "missing visible focus ring (#11)");
assert.doesNotMatch(styles, /outline:\s*(none|0)\b/, "bare outline removal forbidden (#11)");
assert.match(styles, /font-variant-numeric:\s*slashed-zero/, "missing slashed-zero (#7)");
assert.match(styles, /font-feature-settings:\s*"zero"\s*1/, "missing OpenType zero feature (#7)");
assert.match(styles, /hanging-punctuation:\s*first allow-end last/, "missing hanging-punctuation (#17)");
assert.match(styles, /overflow-x:\s*clip/, "missing overflow-x clip (#12)");
assert.match(styles, /prefers-reduced-motion/, "missing reduced-motion (#3)");
assert.match(styles, /prefers-reduced-motion:\s*reduce/, "missing reduced-motion support (#3)");
assert.match(styles, /\.btn\s*\{[^}]*white-space:\s*nowrap/, "buttons must stay on one line (#5)");
assert.match(styles, /\.code-row code\.checksum[\s\S]*?white-space:\s*normal/, "checksum must wrap inside code-row");

for (const m of allCss.matchAll(/hsl\(\s*(\d+)/g)) {
  const hue = Number(m[1]);
  assert.ok([30, 150, 14].includes(hue), `inconsistent hue ${hue} deg found (#4)`);
}
assert.doesNotMatch(allCss, /box-shadow:[^;]*(#000|rgba\(\s*0\s*,\s*0\s*,\s*0)/i, "neutral black shadow found (#16)");
for (const m of allCss.matchAll(/font-weight:\s*(\d+)/g)) {
  assert.ok(Number(m[1]) >= 400, `thin font-weight ${m[1]} found (#13)`);
}
for (const m of styles.matchAll(/font-size:\s*([0-9.]+)rem/g)) {
  assert.ok(Number(m[1]) >= 0.8125, `small font-size ${m[1]}rem found (#13)`);
}


// Ensure release version/checksums are fetched from GitHub, not hardcoded in site.ts
const siteData = fs.readFileSync(path.join(root, "src/data/site.ts"), "utf8");
assert.doesNotMatch(siteData, /[a-f0-9]{64}/i, "site.ts must not hardcode SHA-256 checksums");
assert.doesNotMatch(siteData, /v\d+\.\d+\.\d+/, "site.ts must not hardcode release versions");

// Verify fetched GitHub release data landed in exported download page
const downloadHtml = fs.readFileSync(path.join(outDir, "download/index.html"), "utf8");
assert.match(downloadHtml, /releases\/download\/v\d+\.\d+\.\d+\/TGDrive-macos-arm64\.dmg/, "download page missing fetched DMG URL");
assert.match(downloadHtml, /[a-f0-9]{64}/, "download page missing fetched SHA-256 checksum");

console.log(`PASS: Next.js build (${pages.length} routes + 404), React/TS security checks, and 17-point CSS assertions passed.`);
