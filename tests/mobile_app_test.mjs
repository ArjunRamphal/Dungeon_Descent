// Automated tests for the Capacitor Android mobile app (offline + optional --live API probe).
import assert from "node:assert/strict";
import { spawnSync } from "node:child_process";
import fs from "node:fs";
import os from "node:os";
import path from "node:path";
import { fileURLToPath } from "node:url";
import { createApiServer } from "../server/server.mjs";

const __dirname = path.dirname(fileURLToPath(import.meta.url));
const repoRoot = path.resolve(__dirname, "..");
const mobileDir = path.join(repoRoot, "mobile");

function readPngDimensions(filePath) {
  const buf = fs.readFileSync(filePath);
  assert.ok(buf.length >= 24, `PNG too small: ${filePath}`);
  assert.equal(buf.toString("ascii", 1, 4), "PNG", `Not a PNG file: ${filePath}`);
  return {
    width: buf.readUInt32BE(16),
    height: buf.readUInt32BE(20)
  };
}

async function testCapacitorProductionCors() {
  const prevNodeEnv = process.env.NODE_ENV;
  process.env.NODE_ENV = "production";
  const tmpDir = fs.mkdtempSync(path.join(os.tmpdir(), "dd-mobile-cors-"));
  const dbPath = path.join(tmpDir, "test.sqlite");
  const { server } = createApiServer({ dbPath, enableRateLimit: false });
  await new Promise((resolve) => server.listen(0, "127.0.0.1", resolve));
  const { port } = server.address();
  const base = `http://127.0.0.1:${port}`;

  try {
    for (const origin of ["https://localhost", "capacitor://localhost"]) {
      const preflight = await fetch(`${base}/api/health`, {
        method: "OPTIONS",
        headers: { Origin: origin, "Access-Control-Request-Method": "GET" }
      });
      assert.equal(preflight.status, 204, `Preflight failed for ${origin}`);
      assert.equal(
        preflight.headers.get("access-control-allow-origin"),
        origin,
        `Missing ACAO header for ${origin}`
      );

      const health = await fetch(`${base}/api/health`, { headers: { Origin: origin } });
      assert.equal(health.status, 200);
      assert.equal(health.headers.get("access-control-allow-origin"), origin);
      const body = await health.json();
      assert.equal(body.ok, true);
    }

    // Disallowed arbitrary origin must still be rejected in production
    const bad = await fetch(`${base}/api/health`, { headers: { Origin: "https://evil.example" } });
    assert.equal(bad.headers.get("access-control-allow-origin"), null);
  } finally {
    await new Promise((resolve) => server.close(resolve));
    fs.rmSync(tmpDir, { recursive: true, force: true });
    if (prevNodeEnv === undefined) delete process.env.NODE_ENV;
    else process.env.NODE_ENV = prevNodeEnv;
  }
}

function testIconAndSplashQuality() {
  const srcIcon = path.join(mobileDir, "assets", "app_icon.png");
  assert.ok(fs.existsSync(srcIcon), "High-res mobile/assets/app_icon.png must exist");
  const srcDims = readPngDimensions(srcIcon);
  assert.ok(srcDims.width >= 512 && srcDims.height >= 512, `app_icon.png too small: ${srcDims.width}x${srcDims.height}`);

  const splashIcon = path.join(mobileDir, "android", "app", "src", "main", "res", "drawable-xxxhdpi", "splash_icon.png");
  assert.ok(fs.existsSync(splashIcon), "drawable-xxxhdpi/splash_icon.png must exist");
  const splashDims = readPngDimensions(splashIcon);
  assert.ok(
    splashDims.width >= 512 && splashDims.height >= 512,
    `splash_icon.png too small: ${splashDims.width}x${splashDims.height}`
  );

  const fgIcon = path.join(mobileDir, "android", "app", "src", "main", "res", "mipmap-xxxhdpi", "ic_launcher_foreground.png");
  assert.ok(fs.existsSync(fgIcon), "mipmap-xxxhdpi/ic_launcher_foreground.png must exist");
  const fgDims = readPngDimensions(fgIcon);
  assert.ok(fgDims.width >= 432 && fgDims.height >= 432, `ic_launcher_foreground.png too small: ${fgDims.width}x${fgDims.height}`);

  const stylesXml = fs.readFileSync(
    path.join(mobileDir, "android", "app", "src", "main", "res", "values", "styles.xml"),
    "utf8"
  );
  assert.ok(
    stylesXml.includes("@drawable/splash_icon"),
    "styles.xml must bind windowSplashScreenAnimatedIcon to @drawable/splash_icon"
  );
}

function testStagingAndUiContracts() {
  const res = spawnSync(process.execPath, [path.join(mobileDir, "scripts", "sync_web.mjs")], {
    cwd: mobileDir,
    encoding: "utf8"
  });
  assert.equal(res.status, 0, `sync_web.mjs failed: ${res.stderr}`);

  const wwwDir = path.join(mobileDir, "www");
  for (const rel of [
    "index.html",
    "styles.css",
    "text-bundle.json",
    "js/app.js",
    "media/startscreen.mp4",
    "media/candle.mp4",
    "media/candle_mobile.jpg",
    "assets/candle/candle1.jpg",
    "assets/images/startscreen/startscreen1.jpg"
  ]) {
    assert.ok(fs.existsSync(path.join(wwwDir, rel)), `Staged file missing: ${rel}`);
  }
  assert.ok(
    !fs.existsSync(path.join(wwwDir, "assets", "images", "startscreen", "startscreen2.jpg")),
    "Unused desktop frame startscreen2.jpg should be excluded from mobile bundle"
  );
  assert.ok(
    !fs.existsSync(path.join(wwwDir, "assets", "candle", "candle2.jpg")),
    "Unused desktop frame candle2.jpg should be excluded from mobile bundle"
  );

  const appJs = fs.readFileSync(path.join(repoRoot, "web", "js", "app.js"), "utf8");
  assert.ok(appJs.includes("isNativeMobile()"), "app.js must define isNativeMobile()");
  assert.ok(appJs.includes("kbLabel(label, hint)"), "app.js must define kbLabel() to omit keyboard hints on mobile");
  assert.ok(appJs.includes("soundButtonLabel()"), "app.js must define soundButtonLabel()");
  assert.ok(!appJs.includes("Continue [Enter]"), "Raw 'Continue [Enter]' hint should use kbLabel()");
  assert.ok(!appJs.includes("Close [Esc]"), "Raw 'Close [Esc]' hint should use kbLabel()");
  assert.ok(
    appJs.includes('this.isNativeMobile() ? "" : `<button class="btn btn-sm" id="btn-fullscreen">Fullscreen</button>`'),
    "Main menu Fullscreen button must be hidden in native mobile mode"
  );
  assert.ok(
    appJs.includes('this.isNativeMobile() ? "" : `<button class="btn" id="ov-fullscreen">Toggle Browser Fullscreen</button>`'),
    "Settings Fullscreen button must be hidden in native mobile mode"
  );

  const stylesCss = fs.readFileSync(path.join(repoRoot, "web", "styles.css"), "utf8");
  assert.ok(stylesCss.includes("body.native-mobile .menu-layout"), "Missing native-mobile fit-to-screen menu CSS");
  assert.ok(stylesCss.includes("body.native-mobile .card-grid-4"), "Missing native-mobile 2x2 grid CSS");
  assert.ok(stylesCss.includes("body.native-mobile .lore-layout .narrative-text.tall"), "Missing mobile scrollable Lore dossier CSS");
  assert.ok(stylesCss.includes("body.native-mobile .chamber-art"), "Missing mobile edge-to-edge chamber art CSS");
  assert.ok(stylesCss.includes("body.native-mobile .narrative-panel"), "Missing mobile narrative-panel min-height CSS");
  assert.ok(stylesCss.includes("body.native-mobile .choice-deck:has(.tactical-preview) .choice-list"), "Missing mobile 2x2 combat tactics grid CSS");
  assert.ok(stylesCss.includes("body.native-mobile .filter-strip"), "Missing mobile horizontal filter-strip CSS");
  assert.ok(stylesCss.includes("body.native-mobile .summary-card .summary-stats-grid"), "Missing mobile 2-column Results summary grid CSS");
  assert.ok(stylesCss.includes("body.native-mobile .lb-mobile-list"), "Missing mobile card-list leaderboard CSS (zero horizontal scroll)");
  assert.ok(appJs.includes("btn-results-tab-summary"), "Results screen must split Summary and Leaderboards into mobile tabs");
  assert.ok(appJs.includes("lb-mobile-row"), "Leaderboard must render mobile card rows instead of wide 9-col table on mobile");
  assert.ok(stylesCss.includes("env(safe-area-inset-top"), "Missing safe-area-inset CSS");

  const mainActivity = fs.readFileSync(
    path.join(mobileDir, "android", "app", "src", "main", "java", "org", "dungeondescent", "app", "MainActivity.java"),
    "utf8"
  );
  assert.ok(
    mainActivity.includes("WindowInsetsCompat.Type.systemBars()"),
    "MainActivity.java must apply systemBars WindowInsets so UI clears the Android gesture bar"
  );

  const capConfig = JSON.parse(fs.readFileSync(path.join(mobileDir, "capacitor.config.json"), "utf8"));
  assert.equal(
    capConfig?.plugins?.CapacitorHttp?.enabled,
    true,
    "capacitor.config.json must enable CapacitorHttp so native API requests work without WebView CORS blocks"
  );
}

async function testLiveProductionApi() {
  const res = await fetch("https://dungeondescent.duckdns.org/api/health", {
    headers: { Origin: "https://localhost" },
    signal: AbortSignal.timeout(8000)
  });
  assert.equal(res.status, 200, `Live API health returned HTTP ${res.status}`);
  assert.equal(
    res.headers.get("access-control-allow-origin"),
    "https://localhost",
    "Live API missing CORS header for https://localhost"
  );
  const body = await res.json();
  assert.equal(body.ok, true, "Live API health ok !== true");
}

await testCapacitorProductionCors();
testIconAndSplashQuality();
testStagingAndUiContracts();

if (process.argv.includes("--live")) {
  await testLiveProductionApi();
  console.log("Mobile App Tests (Offline + LIVE API) PASSED!");
} else {
  console.log("Mobile App Tests (Offline CORS, High-Res Icon/Splash, Staging & UI Contracts) PASSED!");
}
