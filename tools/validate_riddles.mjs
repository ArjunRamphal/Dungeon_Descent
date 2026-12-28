#!/usr/bin/env node
// Automated quality, schema, lore-boundary, deduplication, and bundle-parity validator
// for Dungeon Descent Floors 1-3 riddle banks (Easy, Medium, Hard).

import fs from "node:fs";
import path from "node:path";
import { fileURLToPath } from "node:url";
import { parseRiddleBank } from "../web/js/assets.js";

const __dirname = path.dirname(fileURLToPath(import.meta.url));
const repoRoot = path.resolve(__dirname, "..");

const EXPECTED_PER_TIER = [350, 350, 350];
const TIER_NAMES = ["Easy (Floor 1)", "Medium (Floor 2)", "Hard (Floor 3)"];
const TIER_FILES = [
  "textfiles/riddles/1/EasyRiddles.txt",
  "textfiles/riddles/2/MediumRiddles.txt",
  "textfiles/riddles/3/HardRiddles.txt"
];
const LEGACY_COUNTS = [70, 75, 75];

// Allowed requiredBiome numeric codes per tier:
// 0=ice, 1=jungle, 2=desert, 3=ghost, 4=lava, null=untagged
const ALLOWED_BIOMES = [
  new Set([null, 0, 1]),
  new Set([null, 0, 1, 2, 3]),
  new Set([null, 0, 1, 2, 3, 4])
];

// Prequel-only lore terms (Ashes of Falkreath) that must NEVER appear in Floors 1-3
const PREQUEL_BLOCKLIST = [
  /\bsolon\b/i,
  /\barch-?mage\s+solon\b/i,
  /\biron\s+captain\b/i,
  /\broyal\s+tax\s+envoy\b/i,
  /\bcharter\s+of\s+the\s+riverlands\b/i,
  /\bcaptain\s+of\s+the\s+palace\s+guard\b/i,
  /\bashes\s+of\s+falkreath\b/i,
  /\bhollow\s+crown\b/i,
  /\blast\s+doubt\b/i,
  /\broyal\s+stiletto\b/i,
  /\bsovereign\s+command\b/i,
  /\brally\s+the\s+banner\b/i,
  /\bmolten\s+ward\b/i,
  /\bprequel\b/i
];

// Cross-floor spoiler guards for new riddles (indices >= LEGACY_COUNTS[tier])
const FLOOR1_SPOILER_BLOCKLIST = [
  /\bvorthak\b/i,
  /\bvarkas\b/i,
  /\brazul\b/i,
  /\bathelon\b/i,
  /\bahmose\b/i,
  /\bdracula\b/i,
  /\bkhalil\b/i,
  /\bmorwen\b/i,
  /\bsandwyrm\b/i,
  /\bfocusing\s+seal\b/i,
  /\bprincess\s+diary\b/i,
  /\bobsidian\s+cataclysm\b/i,
  /\barcane\s+ward\b/i,
  /\bblood\s+siphon\b/i,
  /\bcurse\s+of\s+the\s+sands\b/i,
  /\bsecret\s+lover\b/i,
  /\bfalkreath'?s?\s+last\s+heir\b/i,
  /\bcrown\s+in\s+ashes\b/i,
  /\bjustice\s+for\s+falkreath\b/i
];

const FLOOR2_SPOILER_BLOCKLIST = [
  /\bvorthak\b/i,
  /\bvarkas\b/i,
  /\bfocusing\s+seal\b/i,
  /\bprincess\s+diary\b/i,
  /\bobsidian\s+cataclysm\b/i,
  /\bemberheart\s+elixir\b/i,
  /\bcorebound\s+tincture\b/i,
  /\binferno\s+draught\b/i,
  /\blava\s+knight\b/i,
  /\blava\s+mini\s+dragon\b/i,
  /\bsearing\s+scales\b/i,
  /\bvolcanic\s+plate\b/i,
  /\bmolten\s+cleave\b/i,
  /\bcrown\s+in\s+ashes\b/i,
  /\bjustice\s+for\s+falkreath\b/i
];

const STOPWORDS = new Set([
  "i", "am", "a", "an", "the", "of", "in", "on", "to", "and", "or", "but", "yet", "for",
  "with", "from", "by", "at", "as", "is", "are", "be", "that", "this", "it", "my", "me",
  "you", "your", "no", "not", "what", "who", "which", "when", "where", "how", "have",
  "has", "do", "does", "can", "will", "into", "through", "over", "under", "all", "one",
  "two", "three", "every", "never", "always", "without", "within", "before", "after",
  "name", "called", "known", "am", "what", "title", "creature", "beast", "thing", "object"
]);

function normalizeText(s) {
  return s.toLowerCase().replace(/[^a-z0-9\s]/g, " ").replace(/\s+/g, " ").trim();
}

function contentTokens(s) {
  return new Set(
    normalizeText(s)
      .split(" ")
      .filter((w) => w.length >= 3 && !STOPWORDS.has(w))
  );
}

function jaccard(setA, setB) {
  if (setA.size === 0 || setB.size === 0) return 0;
  let inter = 0;
  for (const w of setA) if (setB.has(w)) inter++;
  return inter / (setA.size + setB.size - inter);
}

function stripLeadingArticle(s) {
  return normalizeText(s).replace(/^(a|an|the)\s+/, "");
}

function main() {
  const args = new Set(process.argv.slice(2));
  const checkBundle = !args.has("--skip-bundle");
  const checkCounts = !args.has("--allow-partial");

  const errors = [];
  const warnings = [];
  const allEntries = [];
  const banks = [];

  for (let t = 0; t < 3; t++) {
    const fullPath = path.join(repoRoot, "assets", TIER_FILES[t]);
    const raw = fs.readFileSync(fullPath, "utf8");
    if (raw.startsWith("\uFEFF")) {
      errors.push(`[${TIER_NAMES[t]}] File has UTF-8 BOM`);
    }
    if (raw.includes("\u2014")) {
      errors.push(`[${TIER_NAMES[t]}] File contains forbidden em dash character`);
    }
    if (/â€|Ã[\x80-\xBF]/.test(raw)) {
      errors.push(`[${TIER_NAMES[t]}] File contains mojibake sequence`);
    }

    const lines = raw.replace(/\r/g, "").split("\n");
    // Ensure no blank lines between riddle blocks (trailing newline at EOF is fine)
    const trimmedEnd = lines.length > 0 && lines[lines.length - 1] === "" ? lines.slice(0, -1) : lines;
    if (trimmedEnd.length % 4 !== 0) {
      errors.push(`[${TIER_NAMES[t]}] Line count (${trimmedEnd.length}) is not a multiple of 4`);
    }
    trimmedEnd.forEach((ln, idx) => {
      if (!ln.trim()) {
        errors.push(`[${TIER_NAMES[t]}] Empty line at line ${idx + 1}`);
      }
      if (ln !== ln.trim()) {
        warnings.push(`[${TIER_NAMES[t]}] Leading/trailing whitespace at line ${idx + 1}`);
      }
    });

    const parsed = parseRiddleBank(raw);
    banks.push(parsed);

    if (checkCounts && parsed.length !== EXPECTED_PER_TIER[t]) {
      errors.push(`[${TIER_NAMES[t]}] Expected ${EXPECTED_PER_TIER[t]} riddles, got ${parsed.length}`);
    }

    const tagCounts = { none: 0, 0: 0, 1: 0, 2: 0, 3: 0, 4: 0 };
    parsed.forEach((r, idx) => {
      const isNew = idx >= LEGACY_COUNTS[t];
      const loc = `${TIER_NAMES[t]} #${idx + 1}`;
      const combined = `${r.question}\n${r.answers.join("\n")}`;

      if (!ALLOWED_BIOMES[t].has(r.requiredBiome)) {
        errors.push(`[${loc}] Disallowed biome tag (${r.requiredBiome}) for this floor: "${r.question}"`);
      }
      tagCounts[r.requiredBiome === null ? "none" : r.requiredBiome]++;

      if (r.question.startsWith("[")) {
        errors.push(`[${loc}] Unstripped or malformed tag prefix: "${r.question}"`);
      }

      // Length bounds (strict on new riddles, warn if legacy exceeds)
      if (r.question.length > 260) {
        (isNew ? errors : warnings).push(`[${loc}] Question too long (${r.question.length} > 260): "${r.question.slice(0, 80)}..."`);
      }
      if (r.question.length < 30) {
        (isNew ? errors : warnings).push(`[${loc}] Question unusually short (${r.question.length}): "${r.question}"`);
      }

      // Distinct answers & answer length bounds
      const seenAns = new Set();
      r.answers.forEach((ans, ai) => {
        const normAns = normalizeText(ans);
        if (!normAns) errors.push(`[${loc}] Empty answer #${ai + 1}`);
        if (seenAns.has(normAns)) {
          errors.push(`[${loc}] Duplicate answer choice "${ans}"`);
        }
        seenAns.add(normAns);
        if (ans.length > 50) {
          (isNew ? errors : warnings).push(`[${loc}] Answer #${ai + 1} too long (${ans.length} > 50): "${ans}"`);
        }
      });

      // Prequel blocklist (strict everywhere)
      for (const rx of PREQUEL_BLOCKLIST) {
        if (rx.test(combined)) {
          errors.push(`[${loc}] Forbidden prequel-only reference (${rx}): "${r.question}"`);
        }
      }

      // Cross-floor spoiler guards (strict on new riddles)
      if (isNew && t === 0) {
        for (const rx of FLOOR1_SPOILER_BLOCKLIST) {
          if (rx.test(combined)) {
            errors.push(`[${loc}] Floor 1 spoiler violation (${rx}): "${r.question}"`);
          }
        }
      }
      if (isNew && t === 1) {
        for (const rx of FLOOR2_SPOILER_BLOCKLIST) {
          if (rx.test(combined)) {
            errors.push(`[${loc}] Floor 2 spoiler violation (${rx}): "${r.question}"`);
          }
        }
      }

      // Answer leak check for new riddles: flag if single-word correct answer (>=4 chars)
      // appears verbatim as a whole word in the question
      if (isNew) {
        const cleanCorrect = stripLeadingArticle(r.answers[0]);
        if (cleanCorrect && !cleanCorrect.includes(" ") && cleanCorrect.length >= 4) {
          const qNorm = ` ${normalizeText(r.question)} `;
          if (qNorm.includes(` ${cleanCorrect} `)) {
            errors.push(`[${loc}] Correct answer "${r.answers[0]}" appears verbatim in question: "${r.question}"`);
          }
        }
      }

      allEntries.push({
        tier: t,
        idx,
        isNew,
        loc,
        question: r.question,
        correct: r.answers[0],
        normQ: normalizeText(r.question),
        normA: stripLeadingArticle(r.answers[0]),
        tokens: contentTokens(r.question)
      });
    });

    console.log(
      `${TIER_NAMES[t]}: ${parsed.length} riddles (untagged=${tagCounts.none}, ice=${tagCounts[0]}, jungle=${tagCounts[1]}, desert=${tagCounts[2]}, ghost=${tagCounts[3]}, lava=${tagCounts[4]})`
    );
  }

  // Check route eligibility counts on every valid route pairing
  if (checkCounts) {
    const f1Biomes = [0, 1];
    const f2Biomes = [2, 3];
    for (const b1 of f1Biomes) {
      const f1Eligible = banks[0].filter((r) => r.requiredBiome === null || r.requiredBiome === b1).length;
      if (f1Eligible < 240) {
        errors.push(`Floor 1 route biome=${b1} has too few eligible riddles (${f1Eligible} < 240)`);
      }
      for (const b2 of f2Biomes) {
        const f2Eligible = banks[1].filter(
          (r) => r.requiredBiome === null || r.requiredBiome === b1 || r.requiredBiome === b2
        ).length;
        if (f2Eligible < 220) {
          errors.push(`Floor 2 route (${b1}->${b2}) has too few eligible riddles (${f2Eligible} < 220)`);
        }
        const f3Eligible = banks[2].filter(
          (r) => r.requiredBiome === null || r.requiredBiome === b1 || r.requiredBiome === b2 || r.requiredBiome === 4
        ).length;
        if (f3Eligible < 240) {
          errors.push(`Floor 3 route (${b1}->${b2}->4) has too few eligible riddles (${f3Eligible} < 240)`);
        }
      }
    }
  }

  // Global exact & near-duplicate detection across all tiers
  const seenExact = new Map();
  for (const e of allEntries) {
    if (seenExact.has(e.normQ)) {
      errors.push(`Exact duplicate question: [${e.loc}] matches [${seenExact.get(e.normQ).loc}]: "${e.question}"`);
    } else {
      seenExact.set(e.normQ, e);
    }
  }

  for (let i = 0; i < allEntries.length; i++) {
    for (let j = i + 1; j < allEntries.length; j++) {
      const a = allEntries[i];
      const b = allEntries[j];
      const sim = jaccard(a.tokens, b.tokens);
      const sameAns = a.normA === b.normA;
      if (sim >= 0.72 || (sameAns && sim >= 0.45)) {
        const msg = `Near-duplicate (Jaccard=${sim.toFixed(2)}, sameAns=${sameAns}): [${a.loc}] "${a.question}" (${a.correct}) <-> [${b.loc}] "${b.question}" (${b.correct})`;
        if (a.isNew || b.isNew) errors.push(msg);
        else warnings.push(msg);
      }
    }
  }

  // Bundle parity check
  if (checkBundle) {
    const bundlePath = path.join(repoRoot, "web", "text-bundle.json");
    if (!fs.existsSync(bundlePath)) {
      errors.push("Missing web/text-bundle.json");
    } else {
      const bundle = JSON.parse(fs.readFileSync(bundlePath, "utf8"));
      for (let t = 0; t < 3; t++) {
        const rel = TIER_FILES[t];
        const disk = fs.readFileSync(path.join(repoRoot, "assets", rel), "utf8").replace(/\r/g, "");
        if (bundle.files?.[rel] !== disk) {
          errors.push(`web/text-bundle.json is out of sync with assets/${rel} (run node tools/build_text_bundle.mjs)`);
        }
      }
    }
  }

  const total = allEntries.length;
  console.log(`Total riddles: ${total}`);
  if (warnings.length > 0) {
    console.log(`\nWarnings (${warnings.length}):`);
    for (const w of warnings.slice(0, 30)) console.log(`  WARN: ${w}`);
    if (warnings.length > 30) console.log(`  ... and ${warnings.length - 30} more warnings`);
  }
  if (errors.length > 0) {
    console.error(`\nValidation FAILED with ${errors.length} error(s):`);
    for (const err of errors.slice(0, 50)) console.error(`  ERROR: ${err}`);
    if (errors.length > 50) console.error(`  ... and ${errors.length - 50} more errors`);
    process.exit(1);
  }
  console.log("Riddle validation PASSED with 0 errors.");
}

main();
