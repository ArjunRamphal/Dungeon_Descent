#!/usr/bin/env node
// Bundles all 69 Dungeon Descent story and riddle textfiles into a single JSON file
// so the Web Edition loads all narrative & riddle assets in 1 HTTP request instead of 69.

import fs from "node:fs";
import path from "node:path";
import { fileURLToPath } from "node:url";
import { ALL_TEXT_FILES } from "../web/js/assets.js";

const __dirname = path.dirname(fileURLToPath(import.meta.url));
const repoRoot = path.resolve(__dirname, "..");
const assetsDir = path.resolve(process.argv[2] || path.join(repoRoot, "assets"));
const outFile = path.resolve(process.argv[3] || path.join(repoRoot, "web", "text-bundle.json"));

const files = {};
for (const rel of ALL_TEXT_FILES) {
  const full = path.join(assetsDir, rel);
  let text = fs.readFileSync(full, "utf8").replace(/\r/g, "");
  if (text.startsWith("\uFEFF")) text = text.slice(1);
  files[rel] = text;
}

fs.mkdirSync(path.dirname(outFile), { recursive: true });
const payload = JSON.stringify({ version: 1, count: ALL_TEXT_FILES.length, files });
fs.writeFileSync(outFile, payload, "utf8");
console.log(`Bundled ${ALL_TEXT_FILES.length} text assets -> ${outFile} (${(Buffer.byteLength(payload) / 1024).toFixed(1)} KB)`);
