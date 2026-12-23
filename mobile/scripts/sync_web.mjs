// Stages the Web Edition (web/) and runtime assets (assets/) into mobile/www/
// Excludes unused desktop-only SFML animation frames (candle2..11.jpg, startscreen2..80.jpg)
// while preserving candle1.jpg and startscreen1.jpg used as video posters.

import fs from "node:fs";
import path from "node:path";
import { fileURLToPath } from "node:url";

const __dirname = path.dirname(fileURLToPath(import.meta.url));
const mobileDir = path.resolve(__dirname, "..");
const repoRoot = path.resolve(mobileDir, "..");
const webSrc = path.join(repoRoot, "web");
const assetsSrc = path.join(repoRoot, "assets");
const outDir = path.join(mobileDir, "www");

function shouldSkipAsset(relPosix) {
  // Keep candle1.jpg and startscreen1.jpg for HTML5 video posters; skip desktop-only frame sequences
  if (/^candle\/candle(?!1\.jpg$)\d+\.jpg$/i.test(relPosix)) return true;
  if (/^images\/startscreen\/startscreen(?!1\.jpg$)\d+\.jpg$/i.test(relPosix)) return true;
  return false;
}

function copyDirFiltered(src, dest, baseSrc = src, filterFn = null) {
  fs.mkdirSync(dest, { recursive: true });
  let count = 0;
  let bytes = 0;
  for (const entry of fs.readdirSync(src, { withFileTypes: true })) {
    const srcPath = path.join(src, entry.name);
    const destPath = path.join(dest, entry.name);
    const relPosix = path.relative(baseSrc, srcPath).split(path.sep).join("/");
    if (filterFn && filterFn(relPosix)) continue;
    if (entry.isDirectory()) {
      const sub = copyDirFiltered(srcPath, destPath, baseSrc, filterFn);
      count += sub.count;
      bytes += sub.bytes;
    } else if (entry.isFile()) {
      fs.copyFileSync(srcPath, destPath);
      count++;
      bytes += fs.statSync(srcPath).size;
    }
  }
  return { count, bytes };
}

fs.rmSync(outDir, { recursive: true, force: true });
fs.mkdirSync(outDir, { recursive: true });

const webStats = copyDirFiltered(webSrc, outDir, webSrc, (rel) => rel === "CNAME");
const assetStats = copyDirFiltered(assetsSrc, path.join(outDir, "assets"), assetsSrc, shouldSkipAsset);

const totalMb = ((webStats.bytes + assetStats.bytes) / (1024 * 1024)).toFixed(2);
console.log(
  `Staged mobile/www: ${webStats.count} web files + ${assetStats.count} asset files (${totalMb} MB total)`
);
