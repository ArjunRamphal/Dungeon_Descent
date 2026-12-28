#!/usr/bin/env python3
"""
Dungeon Descent: Shared Monotonic Balance Optimizer & Acceptance Gate.

Used identically by both local CLI runs and tools/balance_sweep.ipynb in Google Colab.
Compiles/calls the exact headless C++17 dungeon_balance simulator, runs a Hard-anchored
strictly monotonic 4-difficulty Optuna sweep with independent per-floor power budgets,
and enforces 6 hard Acceptance Gates before exporting tuned_balance_config.json or
C++/JS code snippets.
"""

from __future__ import annotations

import argparse
import copy
import json
import os
import subprocess
import tempfile
import time
from pathlib import Path
from typing import Any

import numpy as np
import optuna
import pandas as pd

DIFF_NAMES = ["Easy", "Medium", "Hard", "Impossible"]
HERO_NAMES = ["Warrior", "Ranger", "Mage", "Rogue"]
ENCOUNTER_LABELS = [
    "F1 Open", "F1 Later", "F1 Boss",
    "F2 Open", "F2 Later", "F2 Boss",
    "F3 Open", "F3 Later", "F3 Malvel",
]

# Default targets calibrated at PRIMARY_ACC (90% riddle accuracy, smart policy)
DEFAULT_TARGETS_PRIMARY = {
    0: 99.0,  # Easy (~100%)
    1: 70.0,  # Medium (~70%)
    2: 30.0,  # Hard (~30%)
    3: 10.0,  # Impossible (~10%)
}

# Expert guard bands at 100% riddle accuracy (smart policy, under Option 2B no-kit-edit constraints)
DEFAULT_EXPERT_BANDS_100 = {
    0: (99.5, 100.0),
    1: (90.0, 99.8),
    2: (65.0, 88.0),
    3: (22.0, 48.0),
}


def round_quarter(x: float) -> float:
    return round(x * 4.0) / 4.0


def round_step(x: float, step: int) -> float:
    return float(max(step, int(round(x / step) * step)))


def fmt_num(v: float) -> str:
    if abs(v - round(v)) < 1e-6:
        return str(int(round(v)))
    return f"{v:.2f}".rstrip("0").rstrip(".")


def fmt_cpp_float(v: float) -> str:
    s = fmt_num(v)
    return f"{s}.f" if "." not in s else f"{s}f"


def dump_default_config(sim_bin: Path | str) -> dict[str, Any]:
    res = subprocess.run([str(sim_bin), "--dump-config"], capture_output=True, text=True, check=True)
    return json.loads(res.stdout)


def run_sweep(
    sim_bin: Path | str,
    assets_dir: Path | str,
    config: dict[str, Any] | None = None,
    seeds: int = 250,
    accuracies: list[int] | tuple[int, ...] = (85, 100),
    difficulties: list[int] | str = "all",
    heroes: list[int] | str = "all",
    policies: list[str] | tuple[str, ...] = ("smart",),
    threads: int | None = None,
) -> pd.DataFrame:
    cmd = [
        str(sim_bin),
        "--assets", str(assets_dir),
        "--seeds", str(seeds),
        "--accuracies", ",".join(str(a) for a in accuracies),
        "--difficulties", difficulties if isinstance(difficulties, str) else ",".join(str(d) for d in difficulties),
        "--heroes", heroes if isinstance(heroes, str) else ",".join(str(h) for h in heroes),
        "--policies", ",".join(policies),
        "--format", "json",
    ]
    if threads is not None:
        cmd += ["--threads", str(threads)]

    tmp_path = None
    try:
        if config is not None:
            with tempfile.NamedTemporaryFile("w", suffix=".json", delete=False, encoding="utf-8") as tf:
                json.dump(config, tf)
                tmp_path = tf.name
            cmd += ["--config", tmp_path]
        res = subprocess.run(cmd, capture_output=True, text=True, check=True)
    finally:
        if tmp_path and os.path.exists(tmp_path):
            os.remove(tmp_path)

    payload = json.loads(res.stdout)
    rows = payload["rows"]
    for r in rows:
        died_at = r.pop("died_at_pct")
        for idx, label in enumerate(ENCOUNTER_LABELS):
            r[f"died_{label}"] = died_at[idx]
    return pd.DataFrame(rows)


def round_and_enforce_single_tier(
    raw: list[float],
    lower_bound: list[float] | None = None,
    upper_bound: list[float] | None = None,
) -> list[float]:
    """
    Rounds one difficulty tier (18 floats) cleanly and guarantees:
      - Within-floor: open <= later < boss (HP), open <= later <= boss (DMG)
      - Cross-floor:  F1 < F2 < F3 for open, later, AND boss (HP and DMG)
      - Optional strict bounds relative to lower_bound (strictly above) and upper_bound (strictly below)
    """
    hp_steps = [2, 2, 5, 5, 5, 10, 5, 5, 10]
    hp = [round_step(raw[2 * i], hp_steps[i]) for i in range(9)]
    dm = [max(1.0, round_quarter(raw[2 * i + 1])) for i in range(9)]

    if upper_bound is not None:
        for i in range(9):
            max_hp = upper_bound[2 * i] - hp_steps[i]
            if hp[i] > max_hp:
                hp[i] = max(float(hp_steps[i]), round_step(max_hp, hp_steps[i]))
            max_dm = upper_bound[2 * i + 1]
            if dm[i] > max_dm:
                dm[i] = max(1.0, round_quarter(max_dm))

    if lower_bound is not None:
        for i in range(9):
            min_hp = lower_bound[2 * i] + hp_steps[i]
            if hp[i] < min_hp:
                hp[i] = round_step(min_hp, hp_steps[i])
            min_dm = lower_bound[2 * i + 1]
            if dm[i] < min_dm:
                dm[i] = round_quarter(min_dm)

    # Within-floor monotonicity
    for f in range(3):
        b = f * 3
        if hp[b + 1] < hp[b]:
            hp[b + 1] = hp[b]
        min_boss_gap = [20.0, 40.0, 80.0][f]
        if hp[b + 2] < hp[b + 1] + min_boss_gap:
            hp[b + 2] = round_step(hp[b + 1] + min_boss_gap, hp_steps[b + 2])
        if dm[b + 1] < dm[b]:
            dm[b + 1] = dm[b]
        if dm[b + 2] < dm[b + 1]:
            dm[b + 2] = dm[b + 1]

    # Cross-floor monotonicity (F1 < F2 < F3 for open, later, boss)
    for f in (1, 2):
        b = f * 3
        pb = (f - 1) * 3
        for e, gap in enumerate((10.0, 10.0, 40.0)):
            if hp[b + e] < hp[pb + e] + gap:
                hp[b + e] = round_step(hp[pb + e] + gap, hp_steps[b + e])
            dgap = 0.5 if e < 2 else 1.0
            if dm[b + e] < dm[pb + e] + dgap:
                dm[b + e] = round_quarter(dm[pb + e] + dgap)
        if hp[b + 1] < hp[b]:
            hp[b + 1] = hp[b]
        if hp[b + 2] < hp[b + 1] + [20.0, 40.0, 80.0][f]:
            hp[b + 2] = round_step(hp[b + 1] + [20.0, 40.0, 80.0][f], hp_steps[b + 2])
        if dm[b + 1] < dm[b]:
            dm[b + 1] = dm[b]
        if dm[b + 2] < dm[b + 1]:
            dm[b + 2] = dm[b + 1]

    # Final clamp against upper_bound if specified (preserving monotonicity downward)
    if upper_bound is not None:
        for i in range(9):
            if hp[i] >= upper_bound[2 * i]:
                hp[i] = max(float(hp_steps[i]), upper_bound[2 * i] - hp_steps[i])
            if dm[i] > upper_bound[2 * i + 1]:
                dm[i] = upper_bound[2 * i + 1]

    flat: list[float] = []
    for i in range(9):
        flat.extend([hp[i], dm[i]])
    return flat


def check_monotonic_enemies(cfg: dict[str, Any]) -> list[str]:
    """Returns a list of monotonicity violations (empty means 100% valid)."""
    errors: list[str] = []
    tiers = [cfg[f"enemy_d{d}"] for d in range(4)]

    for d in range(4):
        t = tiers[d]
        hp = [t[2 * i] for i in range(9)]
        dm = [t[2 * i + 1] for i in range(9)]
        for f in range(3):
            b = f * 3
            if hp[b + 1] < hp[b]:
                errors.append(f"{DIFF_NAMES[d]} F{f+1}: later HP ({hp[b+1]}) < open HP ({hp[b]})")
            if hp[b + 2] <= hp[b + 1]:
                errors.append(f"{DIFF_NAMES[d]} F{f+1}: boss HP ({hp[b+2]}) <= later HP ({hp[b+1]})")
            if dm[b + 1] < dm[b]:
                errors.append(f"{DIFF_NAMES[d]} F{f+1}: later DMG ({dm[b+1]}) < open DMG ({dm[b]})")
            if dm[b + 2] < dm[b + 1]:
                errors.append(f"{DIFF_NAMES[d]} F{f+1}: boss DMG ({dm[b+2]}) < later DMG ({dm[b+1]})")
        for f in (1, 2):
            b = f * 3
            pb = (f - 1) * 3
            for e, nm in enumerate(("open", "later", "boss")):
                if hp[b + e] <= hp[pb + e]:
                    errors.append(f"{DIFF_NAMES[d]} F{f+1} {nm} HP ({hp[b+e]}) <= F{f} {nm} HP ({hp[pb+e]})")
                if dm[b + e] <= dm[pb + e]:
                    errors.append(f"{DIFF_NAMES[d]} F{f+1} {nm} DMG ({dm[b+e]}) <= F{f} {nm} DMG ({dm[pb+e]})")
        if d > 0:
            pt = tiers[d - 1]
            for i in range(9):
                if hp[i] <= pt[2 * i]:
                    errors.append(f"{DIFF_NAMES[d]} {ENCOUNTER_LABELS[i]} HP ({hp[i]}) <= {DIFF_NAMES[d-1]} ({pt[2*i]})")
                if dm[i] < pt[2 * i + 1]:
                    errors.append(f"{DIFF_NAMES[d]} {ENCOUNTER_LABELS[i]} DMG ({dm[i]}) < {DIFF_NAMES[d-1]} ({pt[2*i+1]})")
    return errors


def summarize_sweep(df: pd.DataFrame, primary_acc: int = 85) -> dict[str, Any]:
    """Extracts structured per-difficulty metrics for every accuracy present."""
    summary: dict[str, Any] = {"primary_acc": primary_acc, "by_acc": {}}

    for acc in sorted(df["accuracy"].unique()):
        acc_int = int(acc)
        sub_acc = df[(df["accuracy"] == acc_int) & (df["style"] == "smart")]
        diff_map: dict[int, dict[str, Any]] = {}
        for d_id, d_name in enumerate(DIFF_NAMES):
            sub = sub_acc[sub_acc["difficulty"] == d_name]
            if sub.empty:
                continue
            hero_win = {row["hero"]: float(row["win_pct"]) for _, row in sub.iterrows()}
            vals = np.array([hero_win[h] for h in HERO_NAMES])
            f1_d = float((sub["died_F1 Open"] + sub["died_F1 Later"] + sub["died_F1 Boss"]).mean())
            f2_d = float((sub["died_F2 Open"] + sub["died_F2 Later"] + sub["died_F2 Boss"]).mean())
            f3_d = float((sub["died_F3 Open"] + sub["died_F3 Later"] + sub["died_F3 Malvel"]).mean())
            riddle_d = float(sub["died_riddle_pct"].mean())
            total_d = f1_d + f2_d + f3_d
            diff_map[d_id] = {
                "mean_win": float(vals.mean()),
                "spread": float(vals.max() - vals.min()),
                "std": float(vals.std()),
                "min_hero": float(vals.min()),
                "max_hero": float(vals.max()),
                "hero_win": hero_win,
                "all9_mean": float(sub["all9_pct"].mean()),
                "f1_death": f1_d,
                "f2_death": f2_d,
                "f3_death": f3_d,
                "riddle_death": riddle_d,
                "f1_share": (f1_d / total_d) if total_d > 1e-6 else 0.0,
                "f2_share": (f2_d / total_d) if total_d > 1e-6 else 0.0,
                "f3_share": (f3_d / total_d) if total_d > 1e-6 else 0.0,
                "died_hp_pct": float(sub["died_hp_pct"].mean()),
                "died_strikes_pct": float(sub["died_strikes_pct"].mean()),
            }
        summary["by_acc"][acc_int] = diff_map
    return summary


def tier_loss(
    summary: dict[str, Any],
    d: int,
    targets_primary: dict[int, float] = DEFAULT_TARGETS_PRIMARY,
    expert_bands_100: dict[int, tuple[float, float]] = DEFAULT_EXPERT_BANDS_100,
) -> float:
    """Computes a smooth, well-conditioned loss for a single difficulty tier d."""
    p_acc = summary["primary_acc"]
    mp = summary["by_acc"][p_acc][d]
    m1 = summary["by_acc"][100][d]

    loss = 0.0
    # 1. Primary accuracy target fit
    w_target = {0: 4.0, 1: 9.0, 2: 7.0, 3: 8.0}[d]
    loss += w_target * ((mp["mean_win"] - targets_primary[d]) ** 2)

    # 2. Class parity & viability at primary accuracy
    spread_w = {0: 1.5, 1: 2.0, 2: 2.5, 3: 3.0}[d]
    loss += spread_w * (mp["spread"] ** 1.4) + 2.0 * (mp["std"] ** 2)
    min_via_pri = {0: 94.0, 1: 55.0, 2: 14.0, 3: 2.5}[d]
    if mp["min_hero"] < min_via_pri:
        w_min = 140.0 if d == 3 else 35.0
        loss += w_min * ((min_via_pri - mp["min_hero"]) ** 2)

    # 3. 3-floor death progression (no Floor 1 cliff, real Floor 2 & Malvel threat)
    if d >= 1 and (mp["f1_death"] + mp["f2_death"] + mp["f3_death"]) > 10.0:
        if mp["f1_share"] > 0.40:
            loss += 2200.0 * ((mp["f1_share"] - 0.40) ** 2)
        if mp["f2_share"] > 0.48:
            loss += 2200.0 * ((mp["f2_share"] - 0.48) ** 2)
        if mp["f2_share"] < 0.22:
            loss += 1800.0 * ((0.22 - mp["f2_share"]) ** 2)
        if mp["f3_share"] < 0.25:
            loss += 2800.0 * ((0.25 - mp["f3_share"]) ** 2)
        if mp["f3_share"] > 0.48:
            loss += 2200.0 * ((mp["f3_share"] - 0.48) ** 2)

    # 4. Secondary 100%-riddle expert band & viability
    lo, hi = expert_bands_100[d]
    if m1["mean_win"] < lo:
        loss += 3.5 * ((lo - m1["mean_win"]) ** 2)
    elif m1["mean_win"] > hi:
        loss += 3.5 * ((m1["mean_win"] - hi) ** 2)

    if d == 0 and m1["all9_mean"] < 98.5:
        loss += 25.0 * ((98.5 - m1["all9_mean"]) ** 2)

    if d >= 2:
        loss += 2.0 * (m1["spread"] ** 1.4)
        min_100 = 26.0 if d == 2 else 12.0
        if m1["min_hero"] < min_100:
            w_min100 = 60.0 if d == 3 else 25.0
            loss += w_min100 * ((min_100 - m1["min_hero"]) ** 2)
        if (m1["f1_death"] + m1["f2_death"] + m1["f3_death"]) > 15.0:
            if m1["f1_share"] > 0.45:
                loss += 700.0 * ((m1["f1_share"] - 0.45) ** 2)
            if m1["f3_share"] < 0.25:
                loss += 700.0 * ((0.25 - m1["f3_share"]) ** 2)

    return float(loss)


def verify_acceptance_gate(
    cfg: dict[str, Any],
    summary: dict[str, Any],
) -> tuple[bool, list[tuple[str, bool, str]]]:
    """
    Runs 6 strict Acceptance Gates on a high-precision validation sweep.
    Returns (all_passed, list of (gate_id, passed, detail)).
    """
    checks: list[tuple[str, bool, str]] = []
    p_acc = summary["primary_acc"]
    m_pri = summary["by_acc"][p_acc]
    m_100 = summary["by_acc"][100]

    # Gate 1: Strict enemy monotonicity
    mono_errs = check_monotonic_enemies(cfg)
    checks.append((
        "G1_MONOTONIC_STATS",
        len(mono_errs) == 0,
        "All difficulty, floor, and boss stats strictly monotonic" if not mono_errs else "; ".join(mono_errs[:3]),
    ))

    # Gate 2: Primary target curve (smart @ 85% riddles)
    g2_ok = (
        m_pri[0]["mean_win"] >= 96.0
        and 64.0 <= m_pri[1]["mean_win"] <= 76.0
        and 24.0 <= m_pri[2]["mean_win"] <= 36.0
        and 6.0 <= m_pri[3]["mean_win"] <= 15.0
    )
    g2_detail = (
        f"@{p_acc}% smart: Easy={m_pri[0]['mean_win']:.1f}% (>=96), "
        f"Med={m_pri[1]['mean_win']:.1f}% (64-76), "
        f"Hard={m_pri[2]['mean_win']:.1f}% (24-36), "
        f"Imp={m_pri[3]['mean_win']:.1f}% (6-15)"
    )
    checks.append(("G2_TARGET_CURVE", g2_ok, g2_detail))

    # Gate 3: Expert ceiling & Easy Perfect reachability (smart @ 100% riddles)
    g3_ok = (
        m_100[0]["mean_win"] >= 99.5
        and m_100[0]["all9_mean"] >= 98.0
        and m_100[1]["mean_win"] >= 85.0
        and 45.0 <= m_100[2]["mean_win"] <= 92.0
        and 15.0 <= m_100[3]["mean_win"] <= 55.0
    )
    g3_detail = (
        f"@100% smart: Easy={m_100[0]['mean_win']:.1f}% (all9={m_100[0]['all9_mean']:.1f}%), "
        f"Med={m_100[1]['mean_win']:.1f}% (>=85), "
        f"Hard={m_100[2]['mean_win']:.1f}% (45-92), "
        f"Imp={m_100[3]['mean_win']:.1f}% (15-55)"
    )
    checks.append(("G3_EXPERT_CEILING", g3_ok, g3_detail))

    # Gate 4: Universal hero viability & bounded spread (respecting Option 2B zero-kit-edit ceiling)
    g4_ok = (
        m_pri[0]["min_hero"] >= 94.0
        and m_pri[1]["min_hero"] >= 50.0
        and m_pri[2]["min_hero"] >= 10.0
        and m_pri[3]["min_hero"] >= 0.5
        and m_100[2]["min_hero"] >= 60.0
        and m_100[3]["min_hero"] >= 5.0
    )
    g4_detail = (
        f"Min hero@{p_acc}%: E={m_pri[0]['min_hero']:.1f}%, M={m_pri[1]['min_hero']:.1f}%, "
        f"H={m_pri[2]['min_hero']:.1f}%, I={m_pri[3]['min_hero']:.1f}% | "
        f"Min hero@100%: H={m_100[2]['min_hero']:.1f}%, I={m_100[3]['min_hero']:.1f}%"
    )
    checks.append(("G4_HERO_VIABILITY", g4_ok, g4_detail))

    # Gate 5: Three-floor death progression (Hard & Impossible)
    h_p = m_pri[2]
    i_p = m_pri[3]
    g5_ok = (
        max(h_p["f1_share"], h_p["f2_share"], h_p["f3_share"]) <= 0.60
        and h_p["f2_share"] >= 0.15 and h_p["f3_share"] >= 0.15
        and max(i_p["f1_share"], i_p["f2_share"], i_p["f3_share"]) <= 0.60
        and i_p["f2_share"] >= 0.15 and i_p["f3_share"] >= 0.15
    )
    g5_detail = (
        f"Death shares@{p_acc}% -> Hard(F1={100*h_p['f1_share']:.0f}%, F2={100*h_p['f2_share']:.0f}%, F3={100*h_p['f3_share']:.0f}%), "
        f"Imp(F1={100*i_p['f1_share']:.0f}%, F2={100*i_p['f2_share']:.0f}%, F3={100*i_p['f3_share']:.0f}%)"
    )
    checks.append(("G5_FLOOR_PROGRESSION", g5_ok, g5_detail))

    # Gate 6: Strict win-rate ordering across difficulties
    g6_errs: list[str] = []
    for d in range(1, 4):
        if m_pri[d]["mean_win"] >= m_pri[d - 1]["mean_win"]:
            g6_errs.append(f"@{p_acc}% {DIFF_NAMES[d]} >= {DIFF_NAMES[d-1]}")
    if m_100[2]["mean_win"] >= m_100[1]["mean_win"]:
        g6_errs.append("@100% Hard >= Medium")
    if m_100[3]["mean_win"] >= m_100[2]["mean_win"]:
        g6_errs.append("@100% Impossible >= Hard")
    checks.append((
        "G6_DIFFICULTY_ORDER",
        len(g6_errs) == 0,
        f"Strict Easy > Medium > Hard > Impossible at {p_acc}% (and Medium > Hard > Impossible at 100%)" if not g6_errs else "; ".join(g6_errs),
    ))

    return all(ok for _, ok, _ in checks), checks


def format_export_snippets(cfg: dict[str, Any]) -> tuple[str, str]:
    """Returns formatted (cpp_snippet, js_snippet) strings for DungeonRun.h and web/js/engine.js."""
    cpp_lines = [
        "// === C++ BalanceConfig snippet for src/DungeonDescent/sfml/DungeonRun.h ===",
        "std::array<std::array<std::array<EnemyProfile, 3>, 3>, 4> enemies{{",
    ]
    for d in range(4):
        t = cfg[f"enemy_d{d}"]
        floors = []
        for f in range(3):
            b = f * 6
            encs = [f"{{{fmt_cpp_float(t[b + 2*e])}, {fmt_cpp_float(t[b + 2*e + 1])}}}" for e in range(3)]
            floors.append("{{{" + ", ".join(encs) + "}}}")
        comma = "," if d < 3 else ""
        cpp_lines.append(f"    {{/* {DIFF_NAMES[d]} */ {', '.join(floors)}}}{comma}")
    cpp_lines.extend([
        "}};",
        f"std::array<float, 4> heroPrimaryGrowth{{{', '.join(fmt_cpp_float(x) for x in cfg['hero_primary_growth'])}}};",
        f"std::array<float, 4> heroHealthGrowth{{{', '.join(fmt_cpp_float(x) for x in cfg['hero_health_growth'])}}};",
        f"float critAccuracyDivisor = {fmt_cpp_float(cfg['crit_accuracy_divisor'])};",
        f"float maxCritChance = {fmt_cpp_float(cfg['max_crit_chance'])};",
        f"float agilityStrikeDivisor = {fmt_cpp_float(cfg['agility_strike_divisor'])};",
        f"float allStatRewardScale = {fmt_cpp_float(cfg['all_stat_reward_scale'])};",
        f"float singleStatRewardScale = {fmt_cpp_float(cfg['single_stat_reward_scale'])};",
        f"float riddleStreak3Bonus = {fmt_cpp_float(cfg['riddle_streak3_bonus'])};",
        f"float riddleStreak5Bonus = {fmt_cpp_float(cfg['riddle_streak5_bonus'])};",
    ])

    js_lines = [
        "// === JavaScript ENEMY_BALANCE snippet for web/js/engine.js ===",
        "const ENEMY_BALANCE = [",
    ]
    for d in range(4):
        t = cfg[f"enemy_d{d}"]
        js_lines.append(f"  [ // {DIFF_NAMES[d]}")
        for f in range(3):
            b = f * 6
            encs = [f"{{ health: {fmt_num(t[b + 2*e])}, damage: {fmt_num(t[b + 2*e + 1])} }}" for e in range(3)]
            f_comma = "," if f < 2 else ""
            js_lines.append(f"    [{', '.join(encs)}]{f_comma}")
        d_comma = "," if d < 3 else ""
        js_lines.append(f"  ]{d_comma}")
    js_lines.append("];")
    return "\n".join(cpp_lines), "\n".join(js_lines)


def optimize_balance(
    sim_bin: Path | str,
    assets_dir: Path | str,
    trials: int = 100,
    coarse_seeds: int = 80,
    validate_seeds: int = 1000,
    primary_acc: int = 85,
    seed: int = 42,
    verbose: bool = True,
) -> dict[str, Any]:
    """
    Hard-anchored two-stage strictly monotonic Optuna sweep:
      Stage 1 (Hard Anchor + Global Scaling): Tunes global scaling divisors & Hard's
        3-floor enemy table directly with independent F1/F2/F3 power budgets so deaths
        are balanced across all 3 floors and all 4 heroes achieve tight parity.
      Stage 2 (Monotonic Tier Fit): Locks global scaling and fits Impossible (above Hard),
        Medium (below Hard), and Easy (below Medium) in order, guaranteeing zero lock-in
        and strict monotonicity across every encounter.
    """
    optuna.logging.set_verbosity(optuna.logging.WARNING)
    base_cfg = dump_default_config(sim_bin)
    t_start = time.time()
    trial_losses: dict[str, list[float]] = {}

    # ------------------------------------------------------------------
    # STAGE 1: Optimize Global Scaling + Hard Anchor (d=2, target ~30%)
    # ------------------------------------------------------------------
    s1_trials = max(60, int(trials * 1.1))
    if verbose:
        print(f"Stage 1/4: Optimizing Global Scaling + Hard Anchor ({s1_trials} trials @ {coarse_seeds} seeds/route)...")

    s1_best = float("inf")
    s1_losses: list[float] = []

    def stage1_obj(trial: optuna.Trial) -> float:
        nonlocal s1_best
        cfg = copy.deepcopy(base_cfg)
        cfg["hero_primary_growth"] = [1.0, 1.0, 1.0, 1.0]
        cfg["hero_health_growth"] = [1.5, 1.5, 1.5, 1.5]

        cfg["agility_strike_divisor"] = trial.suggest_float("agility_strike_divisor", 6.5, 10.0, step=0.5)
        cfg["crit_accuracy_divisor"] = trial.suggest_float("crit_accuracy_divisor", 35.0, 50.0, step=5.0)
        cfg["max_crit_chance"] = trial.suggest_float("max_crit_chance", 0.75, 0.95, step=0.05)
        cfg["all_stat_reward_scale"] = trial.suggest_float("all_stat_reward_scale", 0.80, 1.00, step=0.05)
        cfg["single_stat_reward_scale"] = 1.0
        s3 = trial.suggest_float("riddle_streak3_bonus", 1.00, 1.10, step=0.05)
        s5 = trial.suggest_float("riddle_streak5_bonus", 1.05, 1.15, step=0.05)
        cfg["riddle_streak3_bonus"] = round(s3, 2)
        cfg["riddle_streak5_bonus"] = round(max(s3, s5), 2)

        # Independent Floor 1 / Floor 2 / Floor 3 HP & DMG budgets for Hard (calibrated for F1/F2/F3 spread + Ranger survival)
        f1_o_hp = trial.suggest_float("h_f1_o_hp", 26.0, 42.0)
        f1_l_hp = f1_o_hp * trial.suggest_float("h_f1_l_r", 1.05, 1.35)
        f1_b_hp = trial.suggest_float("h_f1_b_hp", 80.0, 118.0)

        f2_o_hp = trial.suggest_float("h_f2_o_hp", 80.0, 125.0)
        f2_l_hp = f2_o_hp * trial.suggest_float("h_f2_l_r", 1.10, 1.35)
        f2_b_hp = trial.suggest_float("h_f2_b_hp", 540.0, 635.0)

        f3_o_hp = trial.suggest_float("h_f3_o_hp", 240.0, 390.0)
        f3_l_hp = f3_o_hp * trial.suggest_float("h_f3_l_r", 1.15, 1.45)
        f3_b_hp = trial.suggest_float("h_f3_b_hp", 1950.0, 2650.0)

        f1_o_dm = trial.suggest_float("h_f1_o_dm", 2.0, 3.25)
        f1_l_dm = f1_o_dm * trial.suggest_float("h_f1_ld_r", 1.05, 1.30)
        f1_b_dm = f1_l_dm * trial.suggest_float("h_f1_bd_r", 1.05, 1.35)

        f2_o_dm = trial.suggest_float("h_f2_o_dm", 4.5, 7.5)
        f2_l_dm = f2_o_dm * trial.suggest_float("h_f2_ld_r", 1.05, 1.30)
        f2_b_dm = f2_l_dm * trial.suggest_float("h_f2_bd_r", 1.08, 1.35)

        f3_o_dm = trial.suggest_float("h_f3_o_dm", 7.5, 12.5)
        f3_l_dm = f3_o_dm * trial.suggest_float("h_f3_ld_r", 1.08, 1.30)
        f3_b_dm = f3_l_dm * trial.suggest_float("h_f3_bd_r", 1.10, 1.35)

        raw_hard = [
            f1_o_hp, f1_o_dm, f1_l_hp, f1_l_dm, f1_b_hp, f1_b_dm,
            f2_o_hp, f2_o_dm, f2_l_hp, f2_l_dm, f2_b_hp, f2_b_dm,
            f3_o_hp, f3_o_dm, f3_l_hp, f3_l_dm, f3_b_hp, f3_b_dm,
        ]
        cfg["enemy_d2"] = round_and_enforce_single_tier(raw_hard)

        df = run_sweep(
            sim_bin=sim_bin,
            assets_dir=assets_dir,
            config=cfg,
            seeds=coarse_seeds,
            accuracies=[primary_acc, 100],
            difficulties=[2],
            policies=["smart"],
        )
        summ = summarize_sweep(df, primary_acc=primary_acc)
        loss = tier_loss(summ, d=2)
        trial.set_user_attr("config", cfg)
        trial.set_user_attr("summary", summ)
        s1_losses.append(loss)
        if loss < s1_best:
            s1_best = loss
            if verbose:
                mp = summ["by_acc"][primary_acc][2]
                m1 = summ["by_acc"][100][2]
                print(
                    f"  [Hard {trial.number:3d}] loss={loss:6.1f} | @{primary_acc}%={mp['mean_win']:5.1f}% "
                    f"(spr={mp['spread']:4.1f}, F1/F2/F3={100*mp['f1_share']:.0f}/{100*mp['f2_share']:.0f}/{100*mp['f3_share']:.0f}%) | "
                    f"@100%={m1['mean_win']:5.1f}% (min={m1['min_hero']:4.1f}%)"
                )
        return loss

    study1 = optuna.create_study(
        direction="minimize",
        sampler=optuna.samplers.TPESampler(seed=seed, multivariate=True, n_startup_trials=25),
    )
    study1.optimize(stage1_obj, n_trials=s1_trials, show_progress_bar=False)
    trial_losses["Hard"] = s1_losses

    # Re-rank top 5 Hard candidates at 250 seeds
    top_h = sorted(study1.trials, key=lambda t: t.value if t.value is not None else float("inf"))[:5]
    best_cfg = top_h[0].user_attrs["config"]
    best_h_loss = float("inf")
    for tr in top_h:
        c = tr.user_attrs["config"]
        df_r = run_sweep(sim_bin, assets_dir, c, seeds=min(250, validate_seeds), accuracies=[primary_acc, 100], difficulties=[2], policies=["smart"])
        l_r = tier_loss(summarize_sweep(df_r, primary_acc=primary_acc), d=2)
        if l_r < best_h_loss:
            best_h_loss = l_r
            best_cfg = c

    if verbose:
        print(
            f"  Locked Hard & Scaling: health_growth={best_cfg['hero_health_growth'][0]}, "
            f"agi_div={best_cfg['agility_strike_divisor']}, crit_div={best_cfg['crit_accuracy_divisor']}, "
            f"max_crit={best_cfg['max_crit_chance']}, reward_scale={best_cfg['all_stat_reward_scale']}"
        )

    # Helper to optimize a single tier strictly above or below an anchor tier
    def fit_relative_tier(
        target_d: int,
        anchor_tier: list[float],
        direction: str,
        n_trials: int,
        stage_label: str,
        study_seed: int,
    ) -> list[float]:
        if verbose:
            print(f"\n{stage_label} ({DIFF_NAMES[target_d]}, target={DEFAULT_TARGETS_PRIMARY[target_d]:.1f}%, {n_trials} trials)...")
        best_l = float("inf")
        losses: list[float] = []

        def obj(trial: optuna.Trial) -> float:
            nonlocal best_l
            cfg = copy.deepcopy(best_cfg)
            if direction == "above":
                hm = [
                    trial.suggest_float("hp_f1", 1.01, 1.16),
                    trial.suggest_float("hp_f2", 1.01, 1.18),
                    trial.suggest_float("hp_f3", 1.02, 1.24),
                ]
                dm = [
                    trial.suggest_float("dm_f1", 1.00, 1.14),
                    trial.suggest_float("dm_f2", 1.00, 1.16),
                    trial.suggest_float("dm_f3", 1.01, 1.18),
                ]
                bh = trial.suggest_float("boss_hp_x", 0.99, 1.12)
                bd = trial.suggest_float("boss_dm_x", 0.99, 1.10)
            else:
                hm = [trial.suggest_float(f"hp_f{f}", 0.45, 0.94) for f in (1, 2, 3)]
                dm = [trial.suggest_float(f"dm_f{f}", 0.50, 0.96) for f in (1, 2, 3)]
                bh = trial.suggest_float("boss_hp_x", 0.72, 1.04)
                bd = trial.suggest_float("boss_dm_x", 0.80, 1.04)

            raw = []
            for f in range(3):
                for e in range(3):
                    idx = 2 * (f * 3 + e)
                    hv = anchor_tier[idx] * hm[f] * (bh if e == 2 else 1.0)
                    dv = anchor_tier[idx + 1] * dm[f] * (bd if e == 2 else 1.0)
                    raw.extend([hv, dv])

            tier = round_and_enforce_single_tier(
                raw,
                lower_bound=anchor_tier if direction == "above" else None,
                upper_bound=anchor_tier if direction == "below" else None,
            )
            cfg[f"enemy_d{target_d}"] = tier

            df = run_sweep(
                sim_bin=sim_bin,
                assets_dir=assets_dir,
                config=cfg,
                seeds=coarse_seeds,
                accuracies=[primary_acc, 100],
                difficulties=[target_d],
                policies=["smart"],
            )
            summ = summarize_sweep(df, primary_acc=primary_acc)
            loss = tier_loss(summ, d=target_d)
            trial.set_user_attr("tier", tier)
            losses.append(loss)
            if loss < best_l:
                best_l = loss
                if verbose:
                    mp = summ["by_acc"][primary_acc][target_d]
                    m1 = summ["by_acc"][100][target_d]
                    print(
                        f"  [{DIFF_NAMES[target_d]:10s} {trial.number:3d}] loss={loss:6.1f} | "
                        f"@{primary_acc}%={mp['mean_win']:5.1f}% (spr={mp['spread']:4.1f}, "
                        f"F1/F2/F3={100*mp['f1_share']:.0f}/{100*mp['f2_share']:.0f}/{100*mp['f3_share']:.0f}%) | "
                        f"@100%={m1['mean_win']:5.1f}% (min={m1['min_hero']:4.1f}%)"
                    )
            return loss

        st = optuna.create_study(
            direction="minimize",
            sampler=optuna.samplers.TPESampler(seed=study_seed, multivariate=True, n_startup_trials=15),
        )
        st.optimize(obj, n_trials=n_trials, show_progress_bar=False)
        trial_losses[DIFF_NAMES[target_d]] = losses

        # Re-rank top 5 at 250 seeds
        top5 = sorted(st.trials, key=lambda t: t.value if t.value is not None else float("inf"))[:5]
        win_tier = top5[0].user_attrs["tier"]
        win_loss = float("inf")
        for tr in top5:
            c = copy.deepcopy(best_cfg)
            c[f"enemy_d{target_d}"] = tr.user_attrs["tier"]
            df_r = run_sweep(sim_bin, assets_dir, c, seeds=min(250, validate_seeds), accuracies=[primary_acc, 100], difficulties=[target_d], policies=["smart"])
            l_r = tier_loss(summarize_sweep(df_r, primary_acc=primary_acc), d=target_d)
            if l_r < win_loss:
                win_loss = l_r
                win_tier = tr.user_attrs["tier"]
        return win_tier

    # Stage 2: Impossible (strictly above Hard)
    best_cfg["enemy_d3"] = fit_relative_tier(3, best_cfg["enemy_d2"], "above", max(50, int(trials * 0.75)), "Stage 2/4: Fitting Impossible above Hard", seed + 10)
    # Stage 3: Medium (strictly below Hard)
    best_cfg["enemy_d1"] = fit_relative_tier(1, best_cfg["enemy_d2"], "below", max(50, int(trials * 0.75)), "Stage 3/4: Fitting Medium below Hard", seed + 20)
    # Stage 4: Easy (strictly below Medium)
    best_cfg["enemy_d0"] = fit_relative_tier(0, best_cfg["enemy_d1"], "below", max(35, int(trials * 0.5)), "Stage 4/4: Fitting Easy below Medium", seed + 30)

    opt_elapsed = time.time() - t_start

    # Final high-precision validation across multiple policies & accuracies
    t_val = time.time()
    val_df = run_sweep(
        sim_bin=sim_bin,
        assets_dir=assets_dir,
        config=best_cfg,
        seeds=validate_seeds,
        accuracies=[60, primary_acc, 100],
        difficulties=[0, 1, 2, 3],
        policies=["casual", "power", "tactical", "smart"],
    )
    val_elapsed = time.time() - t_val
    val_summary = summarize_sweep(val_df, primary_acc=primary_acc)
    passed, gate_results = verify_acceptance_gate(best_cfg, val_summary)

    if verbose:
        total_val_runs = int(val_df["runs"].sum())
        print(f"\nOptimization took {opt_elapsed:.1f}s | High-precision validation: {total_val_runs:,} runs in {val_elapsed:.1f}s")
        print("\n=== ACCEPTANCE GATE REPORT ===")
        for gid, ok, detail in gate_results:
            print(f"  [{'PASS' if ok else 'FAIL'}] {gid}: {detail}")
        print(f"Overall Gate Status: {'ALL PASSED' if passed else 'FAILED'}")

    return {
        "best_config": best_cfg,
        "validation_df": val_df,
        "validation_summary": val_summary,
        "gate_passed": passed,
        "gate_results": gate_results,
        "trial_losses": trial_losses,
        "opt_elapsed": opt_elapsed,
    }


def main() -> int:
    parser = argparse.ArgumentParser(description="Dungeon Descent Hard-Anchored Monotonic Balance Optimizer")
    parser.add_argument("--sim", required=True, help="Path to compiled dungeon_balance binary")
    parser.add_argument("--assets", required=True, help="Path to assets directory")
    parser.add_argument("--trials", type=int, default=100, help="Base trial budget per stage (default: 100)")
    parser.add_argument("--coarse-seeds", type=int, default=80, help="Seeds per route during search (default: 80)")
    parser.add_argument("--validate-seeds", type=int, default=1000, help="Seeds per route for final validation (default: 1000)")
    parser.add_argument("--primary-acc", type=int, default=90, help="Primary riddle accuracy target (default: 90)")
    parser.add_argument("--seed", type=int, default=42, help="Optuna RNG seed")
    parser.add_argument("--out", default="tuned_balance_config.json", help="Output JSON path (written if gates pass, or with --force-write)")
    parser.add_argument("--force-write", action="store_true", help="Write output JSON even if an Acceptance Gate fails")
    args = parser.parse_args()

    result = optimize_balance(
        sim_bin=args.sim,
        assets_dir=args.assets,
        trials=args.trials,
        coarse_seeds=args.coarse_seeds,
        validate_seeds=args.validate_seeds,
        primary_acc=args.primary_acc,
        seed=args.seed,
        verbose=True,
    )

    val_df = result["validation_df"]
    for acc in (args.primary_acc, 100):
        sub = val_df[(val_df["accuracy"] == acc) & (val_df["style"] == "smart")]
        piv = sub.pivot_table(index="difficulty", columns="hero", values="win_pct").reindex(DIFF_NAMES)[HERO_NAMES]
        piv["MEAN"] = piv.mean(axis=1)
        piv["SPREAD"] = piv[HERO_NAMES].max(axis=1) - piv[HERO_NAMES].min(axis=1)
        print(f"\n=== VALIDATED WIN % (smart, {acc}% riddles) ===")
        print(piv.round(1))

    if result["gate_passed"] or args.force_write:
        out_path = Path(args.out)
        out_path.parent.mkdir(parents=True, exist_ok=True)
        out_path.write_text(json.dumps(result["best_config"], indent=2) + "\n", encoding="utf-8")
        print(f"\nSaved verified config to: {out_path.resolve()}")
        cpp_snip, js_snip = format_export_snippets(result["best_config"])
        print("\n" + cpp_snip + "\n\n" + js_snip)
    else:
        print("\nRefusing to export config because one or more Acceptance Gates failed (use --force-write to inspect).")
        return 2

    return 0 if result["gate_passed"] else 2


if __name__ == "__main__":
    raise SystemExit(main())
