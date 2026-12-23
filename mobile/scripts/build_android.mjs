// Runs Gradle in mobile/android to build a debug APK or release AAB/APK.
import { spawnSync } from "node:child_process";
import fs from "node:fs";
import path from "node:path";
import { fileURLToPath } from "node:url";

const __dirname = path.dirname(fileURLToPath(import.meta.url));
const mobileDir = path.resolve(__dirname, "..");
const androidDir = path.join(mobileDir, "android");
const mode = (process.argv[2] || "debug").toLowerCase();
const isWin = process.platform === "win32";
const gradlew = path.join(androidDir, isWin ? "gradlew.bat" : "gradlew");

if (!fs.existsSync(gradlew)) {
  console.error("Android project not initialized. Run `npx cap add android` in mobile/ first.");
  process.exit(1);
}

const task = mode === "release" ? "assembleRelease" : "assembleDebug";
console.log(`Running Gradle task :app:${task} in ${androidDir}...`);

const res = spawnSync(isWin ? "cmd.exe" : gradlew, isWin ? ["/c", "gradlew.bat", task] : [task], {
  cwd: androidDir,
  stdio: "inherit",
  env: process.env
});

if (res.status !== 0) {
  process.exit(res.status ?? 1);
}

const outApk = path.join(
  androidDir,
  "app",
  "build",
  "outputs",
  "apk",
  mode === "release" ? "release" : "debug",
  mode === "release" ? "app-release-unsigned.apk" : "app-debug.apk"
);
if (fs.existsSync(outApk)) {
  const mb = (fs.statSync(outApk).size / (1024 * 1024)).toFixed(2);
  console.log(`\nBuilt APK: ${outApk} (${mb} MB)`);
}
