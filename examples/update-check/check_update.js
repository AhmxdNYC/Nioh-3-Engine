#!/usr/bin/env node
// Check whether a newer Nioh 3 Engine release exists (Node 18+, no packages).
//
// Usage:  node check_update.js 1.8.98
// Prints  "update: yes" or "update: no", then the version, date, link and a one-line summary.
// Exit code: 0 = no update, 10 = update available, 2 = could not check (offline or blocked).
//
// Sources, in order (the first that answers wins):
//   1. GitHub releases API  https://api.github.com/repos/AhmxdNYC/Nioh-3-Engine-Mod-Forge/releases/latest
//   2. Mirror               https://nioh3-mod-feedback.vercel.app/version.json (same version, built from GitHub)
// Check once at startup, or at most once every 10 minutes: GitHub allows 60 unauthenticated
// requests per hour per IP address.

const GITHUB = "https://api.github.com/repos/AhmxdNYC/Nioh-3-Engine-Mod-Forge/releases/latest";
const MIRROR = "https://nioh3-mod-feedback.vercel.app/version.json";
const RELEASES = "https://github.com/AhmxdNYC/Nioh-3-Engine-Mod-Forge/releases/latest";
const HEADERS = { "User-Agent": "nioh3-update-check-example/1", Accept: "application/vnd.github+json" };
const TIMEOUT_MS = 8000; // keep it short and fail quietly (slow networks, China)

// "v1.8.100" -> [1, 8, 100]. Numeric, so 1.8.100 is newer than 1.8.99.
function versionParts(v) {
  const m = /(\d+)\.(\d+)\.(\d+)/.exec(v || "");
  if (!m) throw new Error(`not a version: ${v}`);
  return m.slice(1, 4).map(Number);
}

function isNewer(a, b) {
  const x = versionParts(a), y = versionParts(b);
  for (let i = 0; i < 3; i++) if (x[i] !== y[i]) return x[i] > y[i];
  return false;
}

// First plain sentence of the release notes (skips headings), good for a popup.
function summary(body) {
  for (let line of (body || "").split(/\r?\n/)) {
    line = line.trim();
    if (!line || /^(#|\||```|>)/.test(line)) continue;
    return line.replace(/^[-*+]\s+/, "").replace(/\[([^\]]*)\]\([^)]*\)/g, "$1").replace(/[*_`]/g, "").slice(0, 300);
  }
  return "";
}

async function getJson(url) {
  const r = await fetch(url, { headers: HEADERS, signal: AbortSignal.timeout(TIMEOUT_MS) });
  if (!r.ok) throw new Error(`HTTP ${r.status}`);
  return r.json();
}

// Returns {version, date, url, summary, source}; throws if every source failed.
async function latest() {
  const errors = [];
  try {
    const d = await getJson(GITHUB);
    return { version: d.tag_name.replace(/^v/, ""), date: d.published_at || "", url: d.html_url || RELEASES,
             summary: summary(d.body), source: "github" };
  } catch (e) { errors.push(`github: ${e.message}`); }
  try {
    const d = await getJson(MIRROR);
    return { version: d.version, date: "", url: RELEASES, summary: (d.notes || "").slice(0, 300), source: "mirror" };
  } catch (e) { errors.push(`mirror: ${e.message}`); }
  throw new Error(errors.join("; "));
}

async function main() {
  const current = process.argv[2];
  if (!current) { console.log("Usage:  node check_update.js 1.8.98"); return 2; }
  let info;
  try { info = await latest(); } catch (e) { console.log(`update: unknown (${e.message})`); return 2; }
  const newer = isNewer(info.version, current);
  console.log(`update: ${newer ? "yes" : "no"}`);
  console.log(`latest: v${info.version}  (you have v${current.replace(/^v/, "")})`);
  if (info.date) console.log(`released: ${info.date}`);
  console.log(`link: ${info.url}`);
  console.log(`notes: ${info.summary}`);
  console.log(`source: ${info.source}`);
  return newer ? 10 : 0;
}

if (require.main === module) main().then((code) => process.exit(code));
module.exports = { latest, isNewer, summary };
