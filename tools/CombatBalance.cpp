#include "DungeonRun.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <cctype>
#include <cmath>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <random>
#include <sstream>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

using namespace dungeon;

namespace {

enum class Style { Power = 0, Reputation = 1, Survival = 2, Tactical = 3, Smart = 4, Casual = 5 };

constexpr std::array<const char*, 6> StyleNames = {
    "power", "reputation", "survival", "tactical", "smart", "casual"
};

struct Totals {
    int runs = 0;
    int first = 0;
    int second = 0;
    int wins = 0;
    int allBattles = 0;
    int perfect = 0;
    int malvel = 0;
    int diedHp = 0;
    int diedStrikes = 0;
    int diedRiddle = 0;
    std::array<int, 3> bosses{};
    std::array<int, 3> attacks{};
    std::array<int, 9> diedAtEncounter{}; // (floor-1)*3 + (0=open,1=later,2=boss)
    double healthAtMalvel = 0.0;
    double primaryAtMalvel = 0.0;
    double strikesAtMalvel = 0.0;
    double healthAfterWin = 0.0;

    void add(const Totals& other) {
        runs += other.runs;
        first += other.first;
        second += other.second;
        wins += other.wins;
        allBattles += other.allBattles;
        perfect += other.perfect;
        malvel += other.malvel;
        diedHp += other.diedHp;
        diedStrikes += other.diedStrikes;
        diedRiddle += other.diedRiddle;
        for (std::size_t i = 0; i < 3; ++i) {
            bosses[i] += other.bosses[i];
            attacks[i] += other.attacks[i];
        }
        for (std::size_t i = 0; i < 9; ++i) {
            diedAtEncounter[i] += other.diedAtEncounter[i];
        }
        healthAtMalvel += other.healthAtMalvel;
        primaryAtMalvel += other.primaryAtMalvel;
        strikesAtMalvel += other.strikesAtMalvel;
        healthAfterWin += other.healthAfterWin;
    }
};

std::string trim(const std::string& s) {
    const auto start = s.find_first_not_of(" \t\r\n");
    if (start == std::string::npos) return {};
    const auto end = s.find_last_not_of(" \t\r\n");
    return s.substr(start, end - start + 1);
}

std::string toLower(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return s;
}

std::vector<std::string> split(const std::string& s, char delim) {
    std::vector<std::string> out;
    std::stringstream ss(s);
    std::string item;
    while (std::getline(ss, item, delim)) {
        item = trim(item);
        if (!item.empty()) out.push_back(item);
    }
    return out;
}

std::vector<float> parseFloatList(const std::string& raw) {
    std::string cleaned;
    cleaned.reserve(raw.size());
    for (char c : raw) {
        if (c == '[' || c == ']' || c == '"' || c == '\'') continue;
        cleaned.push_back(c);
    }
    std::vector<float> vals;
    for (const auto& token : split(cleaned, ',')) {
        vals.push_back(std::stof(token));
    }
    return vals;
}

void applyOverride(BalanceConfig& cfg, const std::string& rawKey, const std::string& rawVal) {
    const std::string key = toLower(trim(rawKey));
    const std::string val = trim(rawVal);

    if (key == "enemies") {
        const auto vals = parseFloatList(val);
        if (vals.size() != 72) throw std::runtime_error("'enemies' expects 72 floats (4 diffs x 3 floors x 3 encounters x {hp,dmg})");
        std::size_t idx = 0;
        for (std::size_t d = 0; d < 4; ++d)
            for (std::size_t f = 0; f < 3; ++f)
                for (std::size_t e = 0; e < 3; ++e) {
                    cfg.enemies[d][f][e].health = vals[idx++];
                    cfg.enemies[d][f][e].damage = vals[idx++];
                }
        return;
    }
    if (key.rfind("enemy_d", 0) == 0 && key.size() == 8 && std::isdigit(static_cast<unsigned char>(key[7]))) {
        const std::size_t d = static_cast<std::size_t>(key[7] - '0');
        if (d >= 4) throw std::runtime_error("Invalid difficulty index in " + key);
        const auto vals = parseFloatList(val);
        if (vals.size() != 18) throw std::runtime_error("'" + key + "' expects 18 floats (3 floors x 3 encounters x {hp,dmg})");
        std::size_t idx = 0;
        for (std::size_t f = 0; f < 3; ++f)
            for (std::size_t e = 0; e < 3; ++e) {
                cfg.enemies[d][f][e].health = vals[idx++];
                cfg.enemies[d][f][e].damage = vals[idx++];
            }
        return;
    }
    if (key.rfind("enemy.", 0) == 0) {
        const auto parts = split(key, '.');
        if (parts.size() != 5) throw std::runtime_error("Expected enemy.<d>.<f>.<e>.<hp|dmg>, got: " + key);
        const std::size_t d = static_cast<std::size_t>(std::stoul(parts[1]));
        const std::size_t f = static_cast<std::size_t>(std::stoul(parts[2]));
        const std::size_t e = static_cast<std::size_t>(std::stoul(parts[3]));
        if (d >= 4 || f >= 3 || e >= 3) throw std::runtime_error("Out-of-range enemy index in " + key);
        const float num = std::stof(val);
        if (parts[4] == "hp" || parts[4] == "health") cfg.enemies[d][f][e].health = num;
        else if (parts[4] == "dmg" || parts[4] == "damage") cfg.enemies[d][f][e].damage = num;
        else throw std::runtime_error("Unknown enemy field in " + key);
        return;
    }
    if (key == "hero_primary_growth") {
        const auto vals = parseFloatList(val);
        if (vals.size() != 4) throw std::runtime_error("'hero_primary_growth' expects 4 floats");
        for (std::size_t i = 0; i < 4; ++i) cfg.heroPrimaryGrowth[i] = vals[i];
        return;
    }
    if (key == "hero_health_growth") {
        const auto vals = parseFloatList(val);
        if (vals.size() != 4) throw std::runtime_error("'hero_health_growth' expects 4 floats");
        for (std::size_t i = 0; i < 4; ++i) cfg.heroHealthGrowth[i] = vals[i];
        return;
    }
    if (key.rfind("hero_base_stats.", 0) == 0) {
        const auto parts = split(key, '.');
        if (parts.size() != 2) throw std::runtime_error("Expected hero_base_stats.<0..3>");
        const std::size_t h = static_cast<std::size_t>(std::stoul(parts[1]));
        if (h >= 4) throw std::runtime_error("Out-of-range hero index in " + key);
        const auto vals = parseFloatList(val);
        if (vals.size() != 6) throw std::runtime_error("'hero_base_stats' expects 6 floats");
        for (std::size_t i = 0; i < 6; ++i) cfg.heroBaseStats[h][i] = vals[i];
        return;
    }
    if (key == "crit_accuracy_divisor") { cfg.critAccuracyDivisor = std::stof(val); return; }
    if (key == "max_crit_chance") { cfg.maxCritChance = std::stof(val); return; }
    if (key == "agility_strike_divisor") { cfg.agilityStrikeDivisor = std::stof(val); return; }
    if (key == "all_stat_reward_scale") { cfg.allStatRewardScale = std::stof(val); return; }
    if (key == "single_stat_reward_scale") { cfg.singleStatRewardScale = std::stof(val); return; }
    if (key == "riddle_streak3_bonus") { cfg.riddleStreak3Bonus = std::stof(val); return; }
    if (key == "riddle_streak5_bonus") { cfg.riddleStreak5Bonus = std::stof(val); return; }
    throw std::runtime_error("Unknown balance config key: " + key);
}

// Loads either key=value lines (ignoring # comments) or a flat JSON object of scalar/array values.
void loadConfigFile(BalanceConfig& cfg, const std::string& path) {
    std::ifstream in(path);
    if (!in) throw std::runtime_error("Cannot open config file: " + path);
    std::ostringstream ss;
    ss << in.rdbuf();
    const std::string content = trim(ss.str());
    if (content.empty()) return;

    if (content.front() == '{') {
        // Minimal zero-dependency flat JSON object parser: {"key": value, ...}
        std::size_t pos = 1;
        const auto skipWs = [&]() {
            while (pos < content.size() && std::isspace(static_cast<unsigned char>(content[pos]))) ++pos;
        };
        while (pos < content.size()) {
            skipWs();
            if (pos >= content.size() || content[pos] == '}') break;
            if (content[pos] == ',') { ++pos; continue; }
            if (content[pos] != '"') throw std::runtime_error("Expected JSON key string in config file");
            ++pos;
            const std::size_t keyStart = pos;
            while (pos < content.size() && content[pos] != '"') ++pos;
            if (pos >= content.size()) throw std::runtime_error("Unterminated JSON key string");
            const std::string key = content.substr(keyStart, pos - keyStart);
            ++pos;
            skipWs();
            if (pos >= content.size() || content[pos] != ':') throw std::runtime_error("Expected ':' after JSON key " + key);
            ++pos;
            skipWs();
            std::string val;
            if (pos < content.size() && content[pos] == '[') {
                const std::size_t valStart = pos;
                int depth = 0;
                while (pos < content.size()) {
                    if (content[pos] == '[') ++depth;
                    else if (content[pos] == ']') {
                        --depth;
                        if (depth == 0) { ++pos; break; }
                    }
                    ++pos;
                }
                val = content.substr(valStart, pos - valStart);
            } else if (pos < content.size() && content[pos] == '"') {
                ++pos;
                const std::size_t valStart = pos;
                while (pos < content.size() && content[pos] != '"') ++pos;
                val = content.substr(valStart, pos - valStart);
                if (pos < content.size()) ++pos;
            } else {
                const std::size_t valStart = pos;
                while (pos < content.size() && content[pos] != ',' && content[pos] != '}' && !std::isspace(static_cast<unsigned char>(content[pos]))) ++pos;
                val = content.substr(valStart, pos - valStart);
            }
            applyOverride(cfg, key, val);
        }
        return;
    }

    std::istringstream lines(content);
    std::string line;
    while (std::getline(lines, line)) {
        const auto hash = line.find('#');
        if (hash != std::string::npos) line.erase(hash);
        line = trim(line);
        if (line.empty()) continue;
        const auto eq = line.find('=');
        if (eq == std::string::npos) throw std::runtime_error("Expected key=value in config line: " + line);
        applyOverride(cfg, line.substr(0, eq), line.substr(eq + 1));
    }
}

void dumpConfigJson(const BalanceConfig& cfg, std::ostream& out) {
    out << std::fixed << std::setprecision(4);
    out << "{\n";
    for (std::size_t d = 0; d < 4; ++d) {
        out << "  \"enemy_d" << d << "\": [";
        bool first = true;
        for (std::size_t f = 0; f < 3; ++f) {
            for (std::size_t e = 0; e < 3; ++e) {
                if (!first) out << ", ";
                first = false;
                out << cfg.enemies[d][f][e].health << ", " << cfg.enemies[d][f][e].damage;
            }
        }
        out << "],\n";
    }
    out << "  \"hero_primary_growth\": [" << cfg.heroPrimaryGrowth[0] << ", " << cfg.heroPrimaryGrowth[1] << ", "
        << cfg.heroPrimaryGrowth[2] << ", " << cfg.heroPrimaryGrowth[3] << "],\n";
    out << "  \"hero_health_growth\": [" << cfg.heroHealthGrowth[0] << ", " << cfg.heroHealthGrowth[1] << ", "
        << cfg.heroHealthGrowth[2] << ", " << cfg.heroHealthGrowth[3] << "],\n";
    for (std::size_t h = 0; h < 4; ++h) {
        out << "  \"hero_base_stats." << h << "\": [";
        for (std::size_t s = 0; s < 6; ++s) {
            if (s > 0) out << ", ";
            out << cfg.heroBaseStats[h][s];
        }
        out << "],\n";
    }
    out << "  \"crit_accuracy_divisor\": " << cfg.critAccuracyDivisor << ",\n";
    out << "  \"max_crit_chance\": " << cfg.maxCritChance << ",\n";
    out << "  \"agility_strike_divisor\": " << cfg.agilityStrikeDivisor << ",\n";
    out << "  \"all_stat_reward_scale\": " << cfg.allStatRewardScale << ",\n";
    out << "  \"single_stat_reward_scale\": " << cfg.singleStatRewardScale << ",\n";
    out << "  \"riddle_streak3_bonus\": " << cfg.riddleStreak3Bonus << ",\n";
    out << "  \"riddle_streak5_bonus\": " << cfg.riddleStreak5Bonus << "\n";
    out << "}\n";
}

std::size_t chooseRoom(const DungeonRun& run, Style style, std::mt19937& policyRng) {
    const auto hero = run.player().hero;
    const int floor = run.floorNumber();
    const bool reputation = style == Style::Reputation;

    if (style == Style::Casual) {
        switch (run.room()) {
        case Room::Library: {
            // Casual players pick their primary stat 65% of the time, otherwise a random book.
            if (std::uniform_int_distribution<int>(0, 99)(policyRng) < 65) {
                return run.displayChoiceFor(hero == Hero::Mage ? 2 : hero == Hero::Warrior ? 0 : 1);
            }
            return static_cast<std::size_t>(std::uniform_int_distribution<int>(0, 3)(policyRng));
        }
        case Room::Encounter:
            return static_cast<std::size_t>(std::uniform_int_distribution<int>(0, 1)(policyRng));
        case Room::Respite:
            return run.player().stats[Health] < 60.f * floor ? 0 : 1;
        case Room::Shop:
            if (run.player().stats[Health] < 50.f * floor) return run.displayChoiceFor(0);
            if (floor == 3) return run.displayChoiceFor(2);
            return run.displayChoiceFor(1);
        case Room::Battle: {
            const auto summary = run.combatSummary();
            const float hits = std::ceil(summary.enemyMaxHealth / std::max(1.f, summary.expectedDamage));
            if (hits > static_cast<float>(summary.expectedStrikes) ||
                run.player().stats[Health] - (hits - 1.f) * summary.enemyCounterDamage < 20.f * floor) {
                return 1;
            }
            return 0;
        }
        default: return 0;
        }
    }

    switch (run.room()) {
    case Room::Library:
        if (reputation && floor == 3) return run.displayChoiceFor(0);
        return run.displayChoiceFor(hero == Hero::Mage ? 2 : hero == Hero::Warrior ? 0 : 1);
    case Room::Encounter: return reputation ? 0 : 1;
    case Room::Respite:
        if (reputation && floor == 1) return 0;
        return run.player().stats[Health] < 45.f * floor ? 0 : 1;
    case Room::Shop:
        if (floor == 1) return run.displayChoiceFor(reputation ? 2 : 1);
        if (floor == 3) return run.displayChoiceFor(2);
        if (run.biome() == Biome::Ghost) return run.displayChoiceFor(1);
        return run.displayChoiceFor(hero == Hero::Mage ? 2 : hero == Hero::Warrior ? 1 : 0);
    case Room::Battle:
        if (style == Style::Survival) {
            const auto summary = run.combatSummary();
            const float hits = std::ceil(summary.enemyMaxHealth / summary.expectedDamage);
            const float available = static_cast<float>(summary.minStrikes);
            if (hits > available || run.player().stats[Health] - (hits - 1) * summary.enemyCounterDamage < 25.f * floor) return 1;
        }
        return 0;
    default: return 0;
    }
}

CombatAction chooseTacticalAction(const DungeonRun& run) {
    const auto summary = run.combatSummary();
    const int strikes = run.strikesLeft();
    const float hp = run.player().stats[Health];
    const float enemyHp = run.enemyHealth();
    const float counter = summary.enemyCounterDamage;
    if (enemyHp <= summary.baseDamage) return CombatAction::StandardStrike;
    if (run.classAbilityAvailable()) {
        if (run.player().hero == Hero::Rogue || run.player().hero == Hero::Warrior) return CombatAction::ClassAbility;
        if (run.player().hero == Hero::Ranger && enemyHp > summary.baseDamage * 1.5f) return CombatAction::ClassAbility;
        if (run.player().hero == Hero::Mage && (hp < 35.f * run.floorNumber() || enemyHp > summary.baseDamage)) return CombatAction::ClassAbility;
    }
    if (strikes >= 2 && enemyHp <= summary.heavyDamage && hp > counter * 1.25f) {
        return CombatAction::HeavyStrike;
    }
    if (hp <= counter * 1.5f && enemyHp > summary.baseDamage) return CombatAction::GuardStrike;
    return CombatAction::StandardStrike;
}

CombatAction chooseSmartAction(const DungeonRun& run) {
    const auto intent = run.bossIntent();
    const auto summary = run.combatSummary();
    const auto stdPrev = run.previewCombatAction(CombatAction::StandardStrike);
    const auto heavyPrev = run.previewCombatAction(CombatAction::HeavyStrike);
    const auto guardPrev = run.previewCombatAction(CombatAction::GuardStrike);
    const auto abilPrev = run.previewCombatAction(CombatAction::ClassAbility);

    const int strikes = run.strikesLeft();
    const float hp = run.player().stats[Health];
    const float enemyHp = run.enemyHealth();
    const Hero hero = run.player().hero;
    const bool negatingHero = (hero == Hero::Warrior || hero == Hero::Rogue);

    // 1. Guaranteed clean kill with 1 strike (avoid Undying block).
    if (!intent.undyingActive && stdPrev.minDamage >= enemyHp) {
        return CombatAction::StandardStrike;
    }
    if (intent.undyingActive) {
        if (abilPrev.available && abilPrev.minDamage >= enemyHp) return CombatAction::ClassAbility;
        if (heavyPrev.available && !intent.heavyBacklash && heavyPrev.minDamage >= enemyHp) return CombatAction::HeavyStrike;
    }
    if (abilPrev.available && abilPrev.minDamage >= enemyHp) {
        return CombatAction::ClassAbility;
    }
    // 2. Guaranteed kill with Heavy Strike (saves retaliation when safe from Searing Scales backlash).
    if (heavyPrev.available && !intent.heavyBacklash && heavyPrev.minDamage >= enemyHp &&
        stdPrev.minDamage < enemyHp) {
        return CombatAction::HeavyStrike;
    }

    // 3. Respond to dangerous telegraphed boss/monster counter intents.
    const bool dangerousCounter = intent.telegraphed &&
        (intent.counterMultiplier >= 1.35f || intent.drainsStrike || intent.lifestealRatio > 0.f);
    if (dangerousCounter) {
        if (abilPrev.available && negatingHero) return CombatAction::ClassAbility;
        // Check if we can afford a Guard Strike without running out of strikes on a boss.
        const float estHitsLeft = enemyHp / std::max(1.f, summary.expectedDamage);
        const bool strikeStarved = (run.room() == Room::Boss) && (static_cast<float>(strikes) <= estHitsLeft + 0.5f);
        if (!strikeStarved || hp <= stdPrev.expectedCounter * 1.2f || intent.drainsStrike || intent.lifestealRatio > 0.f) {
            return CombatAction::GuardStrike;
        }
    }

    // 4. Pierce/shatter defensive wards & shells (Glacial Shell, Arcane Ward, Volcanic Plate, Armored Scales).
    if (intent.damageTakenMultiplier < 1.f && (intent.heavyPierces || intent.shattersOnPierce)) {
        if (abilPrev.available) return CombatAction::ClassAbility;
        if (heavyPrev.available && !intent.heavyBacklash && hp > heavyPrev.expectedCounter * 1.15f) {
            return CombatAction::HeavyStrike;
        }
    }

    // 5. Manage Giant Scorpion Venom stacks.
    if (intent.appliesVenom && run.playerVenomStacks() >= 1) {
        if (abilPrev.available && negatingHero) return CombatAction::ClassAbility;
        if (hp <= stdPrev.expectedCounter * 2.f) return CombatAction::GuardStrike;
    }

    // 6. Use high-value Class Abilities proactively on Bosses or dangerous enemies.
    // Ranger saves Precision Shot (2.5x) for a 0-retaliation finisher (Rule 1), armor pierce (Rule 4),
    // or urgent burst when low on strikes so Ranger avoids unnecessary counterattacks.
    if (abilPrev.available) {
        if (hero == Hero::Ranger && (strikes <= 2 || (run.room() == Room::Boss && enemyHp <= abilPrev.minDamage * 1.15f))) {
            return CombatAction::ClassAbility;
        }
        if (hero == Hero::Mage && (hp < 40.f * run.floorNumber() || run.room() == Room::Boss)) return CombatAction::ClassAbility;
        if (hero == Hero::Rogue && (run.room() == Room::Boss || intent.regenRatio > 0.f || hp <= stdPrev.expectedCounter * 2.f)) {
            return CombatAction::ClassAbility;
        }
        if (hero == Hero::Warrior && run.room() != Room::Boss && hp <= stdPrev.expectedCounter * 2.f) {
            return CombatAction::ClassAbility;
        }
    }

    // 7. Survival & HP-conservation guard:
    //    - Always guard if an unguarded counter would kill us.
    //    - Also guard to preserve HP across the descent when we have comfortable strike surplus
    //      (this reflects real skilled play: trading surplus strikes for 75% less counter damage).
    if (hp <= stdPrev.expectedCounter && guardPrev.expectedCounter < hp) {
        return CombatAction::GuardStrike;
    }
    const float expectedGuardDmg = std::max(1.f, summary.expectedDamage * 0.75f *
        (intent.damageTakenMultiplier < 1.f ? intent.damageTakenMultiplier : 1.f));
    const float estGuardHits = std::ceil(enemyHp / expectedGuardDmg);
    const bool hasStrikeSurplus = static_cast<float>(strikes) >= estGuardHits + (run.room() == Room::Boss ? 2.f : 1.f);
    if (hasStrikeSurplus && stdPrev.expectedCounter > guardPrev.expectedCounter &&
        hp < 45.f * static_cast<float>(run.floorNumber()) + stdPrev.expectedCounter * 3.f) {
        return CombatAction::GuardStrike;
    }

    return CombatAction::StandardStrike;
}

CombatAction chooseCasualAction(const DungeonRun& run, std::mt19937& policyRng) {
    const auto summary = run.combatSummary();
    const float hp = run.player().stats[Health];
    if (run.classAbilityAvailable() && std::uniform_int_distribution<int>(0, 99)(policyRng) < 60) {
        return CombatAction::ClassAbility;
    }
    if (hp <= summary.enemyCounterDamage * 1.5f && run.enemyHealth() > summary.baseDamage) {
        return CombatAction::GuardStrike;
    }
    if (run.strikesLeft() >= 2 && std::uniform_int_distribution<int>(0, 99)(policyRng) < 20) {
        return CombatAction::HeavyStrike;
    }
    return CombatAction::StandardStrike;
}

void play(DungeonRun& run, Difficulty difficulty, Hero hero, Biome first, Biome second,
          unsigned seed, int accuracy, Style style, Totals& totals) {
    run.start(hero, first, seed, difficulty);
    std::mt19937 answers(seed ^ (0x85ebca6bu * (1u + static_cast<unsigned>(hero))) ^
                         (0xc2b2ae35u * static_cast<unsigned>(second)));
    std::mt19937 policyRng(seed ^ (0x27d4eb2du * (1u + static_cast<unsigned>(style))) ^
                           (0x165667b1u * (1u + static_cast<unsigned>(difficulty))));
    ++totals.runs;

    bool diedInRiddle = false;
    for (int step = 0; step < 1500 && run.inProgress(); ++step) {
        switch (run.phase()) {
        case Phase::Room:
            run.choose(chooseRoom(run, style, policyRng));
            if (run.room() == Room::Boss && run.phase() == Phase::Combat) {
                ++totals.bosses[static_cast<std::size_t>(run.floorNumber() - 1)];
                if (run.floorNumber() == 3) {
                    ++totals.malvel;
                    totals.healthAtMalvel += static_cast<double>(run.player().stats[Health]);
                    totals.primaryAtMalvel += static_cast<double>(run.combatSummary().baseDamage);
                    totals.strikesAtMalvel += static_cast<double>(run.strikesLeft());
                }
            }
            break;
        case Phase::Combat:
            if (run.room() == Room::Boss) ++totals.attacks[static_cast<std::size_t>(run.floorNumber() - 1)];
            if (style == Style::Smart) run.attack(chooseSmartAction(run));
            else if (style == Style::Tactical) run.attack(chooseTacticalAction(run));
            else if (style == Style::Casual) run.attack(chooseCasualAction(run, policyRng));
            else run.attack();
            break;
        case Phase::Riddle:
            if (std::uniform_int_distribution<int>(0, 99)(answers) < accuracy) {
                run.answer(run.riddle().correct);
            } else {
                for (std::size_t i = 0; i < 3; ++i) {
                    if (i != run.riddle().correct && run.answerAvailable(i)) {
                        run.answer(i);
                        break;
                    }
                }
            }
            if (run.phase() == Phase::Defeat) diedInRiddle = true;
            break;
        case Phase::Complete:
            if (run.floorNumber() == 1) ++totals.first;
            else ++totals.second;
            if (!run.descend(run.floorNumber() == 1 ? second : Biome::Lava)) {
                throw std::runtime_error("Blocked valid descent");
            }
            break;
        default:
            run.advance();
            break;
        }
    }
    if (run.inProgress()) throw std::runtime_error("Simulation exceeded its step budget");

    if (run.phase() == Phase::Ending && run.ending() != Ending::Bad) {
        ++totals.wins;
        if (run.player().battlesWon == 9) ++totals.allBattles;
        if (run.ending() == Ending::Perfect) ++totals.perfect;
        totals.healthAfterWin += static_cast<double>(run.player().stats[Health]);
    } else {
        if (run.player().stats[Health] <= 0.f) ++totals.diedHp;
        else ++totals.diedStrikes;

        if (diedInRiddle) {
            ++totals.diedRiddle;
        } else {
            const int role = (run.room() == Room::Boss) ? 2 : (run.roomNumber() <= 3 ? 0 : 1);
            const std::size_t bucket = static_cast<std::size_t>((run.floorNumber() - 1) * 3 + role);
            if (bucket < totals.diedAtEncounter.size()) {
                ++totals.diedAtEncounter[bucket];
            }
        }
    }
}

double mean(double value, int count) { return count == 0 ? 0.0 : value / static_cast<double>(count); }
double percent(int value, int count) { return 100.0 * mean(static_cast<double>(value), count); }

std::vector<int> parseDifficultyList(const std::string& raw) {
    if (toLower(raw) == "all") return {0, 1, 2, 3};
    std::vector<int> out;
    for (const auto& t : split(raw, ',')) {
        const auto s = toLower(t);
        if (s == "0" || s == "easy") out.push_back(0);
        else if (s == "1" || s == "medium") out.push_back(1);
        else if (s == "2" || s == "hard") out.push_back(2);
        else if (s == "3" || s == "impossible") out.push_back(3);
        else throw std::runtime_error("Unknown difficulty: " + t);
    }
    return out;
}

std::vector<int> parseHeroList(const std::string& raw) {
    if (toLower(raw) == "all") return {0, 1, 2, 3};
    std::vector<int> out;
    for (const auto& t : split(raw, ',')) {
        const auto s = toLower(t);
        if (s == "0" || s == "warrior") out.push_back(0);
        else if (s == "1" || s == "ranger") out.push_back(1);
        else if (s == "2" || s == "mage") out.push_back(2);
        else if (s == "3" || s == "rogue") out.push_back(3);
        else throw std::runtime_error("Unknown hero: " + t);
    }
    return out;
}

std::vector<Style> parsePolicyList(const std::string& raw) {
    if (toLower(raw) == "all") {
        return {Style::Power, Style::Reputation, Style::Survival, Style::Tactical, Style::Smart, Style::Casual};
    }
    std::vector<Style> out;
    for (const auto& t : split(raw, ',')) {
        const auto s = toLower(t);
        if (s == "power") out.push_back(Style::Power);
        else if (s == "reputation") out.push_back(Style::Reputation);
        else if (s == "survival") out.push_back(Style::Survival);
        else if (s == "tactical") out.push_back(Style::Tactical);
        else if (s == "smart") out.push_back(Style::Smart);
        else if (s == "casual") out.push_back(Style::Casual);
        else throw std::runtime_error("Unknown policy: " + t);
    }
    return out;
}

std::vector<int> parseAccuracyList(const std::string& raw) {
    std::vector<int> out;
    for (const auto& t : split(raw, ',')) {
        const int v = std::stoi(t);
        if (v < 0 || v > 100) throw std::runtime_error("Accuracy must be 0..100, got: " + t);
        out.push_back(v);
    }
    return out;
}

struct Job {
    int difficulty = 0;
    int hero = 0;
    Style style = Style::Power;
    int accuracy = 100;
};

void printUsage() {
    std::cerr
        << "Usage:\n"
        << "  Legacy: dungeon_balance ASSETS [SEEDS_PER_ROUTE=500] [RIDDLE_ACCURACY=100]\n"
        << "  Sweep:  dungeon_balance --assets ASSETS [options]\n"
        << "Options:\n"
        << "  --assets PATH           Assets directory (required unless --dump-config)\n"
        << "  --seeds N               Seeds per biome route (default: 500; 4 routes per combo)\n"
        << "  --accuracies LIST       Comma-separated riddle accuracies 0..100 (default: 100)\n"
        << "  --difficulties LIST     easy,medium,hard,impossible or 0..3 (default: all)\n"
        << "  --heroes LIST           warrior,ranger,mage,rogue or 0..3 (default: all)\n"
        << "  --policies LIST         power,reputation,survival,tactical,smart,casual (default: power,reputation,survival,tactical,smart)\n"
        << "  --threads N             Worker threads (default: hardware concurrency)\n"
        << "  --config PATH           Load BalanceConfig overrides from JSON or key=value file\n"
        << "  --override KEY=VAL      Apply a single BalanceConfig override (repeatable)\n"
        << "  --format csv|json       Output format (default: csv)\n"
        << "  --extended              Include death-location and Malvel-entry columns in CSV\n"
        << "  --dump-config           Print effective BalanceConfig as JSON and exit\n";
}

} // namespace

int main(int argc, char** argv) {
    try {
        std::string assetsPath;
        int seeds = 500;
        std::vector<int> accuracies = {100};
        std::vector<int> difficulties = {0, 1, 2, 3};
        std::vector<int> heroes = {0, 1, 2, 3};
        std::vector<Style> policies = {Style::Power, Style::Reputation, Style::Survival, Style::Tactical};
        unsigned int numThreads = std::max(1u, std::thread::hardware_concurrency());
        std::string format = "csv";
        bool extended = false;
        bool dumpConfig = false;
        BalanceConfig balanceCfg = DungeonRun::defaultBalanceConfig();

        bool flagMode = false;
        for (int i = 1; i < argc; ++i) {
            if (argv[i][0] == '-') { flagMode = true; break; }
        }

        if (!flagMode) {
            if (argc < 2 || argc > 4) {
                printUsage();
                return 1;
            }
            assetsPath = argv[1];
            if (argc >= 3) seeds = std::stoi(argv[2]);
            if (argc >= 4) accuracies = {std::stoi(argv[3])};
            if (seeds < 1 || seeds > 200000 || accuracies[0] < 0 || accuracies[0] > 100) {
                throw std::runtime_error("Invalid seed count or answer accuracy");
            }
        } else {
            policies = {Style::Power, Style::Reputation, Style::Survival, Style::Tactical, Style::Smart};
            for (int i = 1; i < argc; ++i) {
                const std::string arg = argv[i];
                const auto nextVal = [&]() -> std::string {
                    if (i + 1 >= argc) throw std::runtime_error("Missing value for " + arg);
                    return argv[++i];
                };
                if (arg == "--help" || arg == "-h") { printUsage(); return 0; }
                else if (arg == "--assets") assetsPath = nextVal();
                else if (arg == "--seeds") seeds = std::stoi(nextVal());
                else if (arg == "--accuracies" || arg == "--accuracy") accuracies = parseAccuracyList(nextVal());
                else if (arg == "--difficulties" || arg == "--difficulty") difficulties = parseDifficultyList(nextVal());
                else if (arg == "--heroes" || arg == "--hero") heroes = parseHeroList(nextVal());
                else if (arg == "--policies" || arg == "--policy") policies = parsePolicyList(nextVal());
                else if (arg == "--threads") numThreads = static_cast<unsigned int>(std::max(1, std::stoi(nextVal())));
                else if (arg == "--config") loadConfigFile(balanceCfg, nextVal());
                else if (arg == "--override") {
                    const std::string kv = nextVal();
                    const auto eq = kv.find('=');
                    if (eq == std::string::npos) throw std::runtime_error("Expected KEY=VAL in --override: " + kv);
                    applyOverride(balanceCfg, kv.substr(0, eq), kv.substr(eq + 1));
                }
                else if (arg == "--format") format = toLower(nextVal());
                else if (arg == "--extended") extended = true;
                else if (arg == "--dump-config") dumpConfig = true;
                else if (assetsPath.empty() && arg[0] != '-') assetsPath = arg;
                else throw std::runtime_error("Unknown option: " + arg);
            }
            if (dumpConfig) {
                dumpConfigJson(balanceCfg, std::cout);
                return 0;
            }
            if (assetsPath.empty()) throw std::runtime_error("Missing required --assets PATH");
            if (seeds < 1 || seeds > 200000) throw std::runtime_error("Seeds must be in [1, 200000]");
            if (format != "csv" && format != "json") throw std::runtime_error("Format must be 'csv' or 'json'");
        }

        std::vector<Job> jobs;
        jobs.reserve(difficulties.size() * heroes.size() * policies.size() * accuracies.size());
        for (int acc : accuracies) {
            for (int diff : difficulties) {
                for (int hero : heroes) {
                    for (Style style : policies) {
                        jobs.push_back(Job{diff, hero, style, acc});
                    }
                }
            }
        }

        std::vector<Totals> results(jobs.size());
        const unsigned int workerCount = std::min<unsigned int>(numThreads, static_cast<unsigned int>(std::max<std::size_t>(1, jobs.size())));

        if (workerCount <= 1) {
            DungeonRun run(assetsPath);
            run.setBalanceConfig(balanceCfg);
            for (std::size_t j = 0; j < jobs.size(); ++j) {
                const auto& job = jobs[j];
                for (int first = 0; first < 2; ++first) {
                    for (int second = 2; second < 4; ++second) {
                        for (unsigned seed = 0; seed < static_cast<unsigned>(seeds); ++seed) {
                            play(run, static_cast<Difficulty>(job.difficulty), static_cast<Hero>(job.hero),
                                 static_cast<Biome>(first), static_cast<Biome>(second),
                                 seed, job.accuracy, job.style, results[j]);
                        }
                    }
                }
            }
        } else {
            std::atomic<std::size_t> nextJob{0};
            std::vector<std::thread> workers;
            std::vector<std::exception_ptr> workerErrors(workerCount, nullptr);
            workers.reserve(workerCount);
            for (unsigned int w = 0; w < workerCount; ++w) {
                workers.emplace_back([&, w]() {
                    try {
                        DungeonRun run(assetsPath);
                        run.setBalanceConfig(balanceCfg);
                        while (true) {
                            const std::size_t j = nextJob.fetch_add(1, std::memory_order_relaxed);
                            if (j >= jobs.size()) break;
                            const auto& job = jobs[j];
                            Totals local;
                            for (int first = 0; first < 2; ++first) {
                                for (int second = 2; second < 4; ++second) {
                                    for (unsigned seed = 0; seed < static_cast<unsigned>(seeds); ++seed) {
                                        play(run, static_cast<Difficulty>(job.difficulty), static_cast<Hero>(job.hero),
                                             static_cast<Biome>(first), static_cast<Biome>(second),
                                             seed, job.accuracy, job.style, local);
                                    }
                                }
                            }
                            results[j] = local;
                        }
                    } catch (...) {
                        workerErrors[w] = std::current_exception();
                    }
                });
            }
            for (auto& t : workers) t.join();
            for (auto& err : workerErrors) {
                if (err) std::rethrow_exception(err);
            }
        }

        std::cout << std::fixed << std::setprecision(2);
        if (format == "json") {
            std::cout << "{\n  \"seeds_per_route\": " << seeds << ",\n  \"rows\": [\n";
            for (std::size_t j = 0; j < jobs.size(); ++j) {
                const auto& job = jobs[j];
                const auto& t = results[j];
                std::cout << "    {"
                          << "\"difficulty\":\"" << DungeonRun::difficultyName(static_cast<Difficulty>(job.difficulty)) << "\","
                          << "\"difficulty_id\":" << job.difficulty << ","
                          << "\"hero\":\"" << DungeonRun::heroName(static_cast<Hero>(job.hero)) << "\","
                          << "\"hero_id\":" << job.hero << ","
                          << "\"style\":\"" << StyleNames[static_cast<std::size_t>(job.style)] << "\","
                          << "\"accuracy\":" << job.accuracy << ","
                          << "\"runs\":" << t.runs << ","
                          << "\"floor1_pct\":" << percent(t.first, t.runs) << ","
                          << "\"floor2_pct\":" << percent(t.second, t.runs) << ","
                          << "\"win_pct\":" << percent(t.wins, t.runs) << ","
                          << "\"all9_pct\":" << percent(t.allBattles, t.runs) << ","
                          << "\"perfect_pct\":" << percent(t.perfect, t.runs) << ","
                          << "\"boss1_attacks\":" << mean(static_cast<double>(t.attacks[0]), t.bosses[0]) << ","
                          << "\"boss2_attacks\":" << mean(static_cast<double>(t.attacks[1]), t.bosses[1]) << ","
                          << "\"boss3_attacks\":" << mean(static_cast<double>(t.attacks[2]), t.bosses[2]) << ","
                          << "\"malvel_entry_hp\":" << mean(t.healthAtMalvel, t.malvel) << ","
                          << "\"malvel_entry_primary\":" << mean(t.primaryAtMalvel, t.malvel) << ","
                          << "\"malvel_entry_strikes\":" << mean(t.strikesAtMalvel, t.malvel) << ","
                          << "\"win_hp\":" << mean(t.healthAfterWin, t.wins) << ","
                          << "\"died_hp_pct\":" << percent(t.diedHp, t.runs) << ","
                          << "\"died_strikes_pct\":" << percent(t.diedStrikes, t.runs) << ","
                          << "\"died_riddle_pct\":" << percent(t.diedRiddle, t.runs) << ","
                          << "\"died_at_pct\":[";
                for (std::size_t k = 0; k < 9; ++k) {
                    if (k > 0) std::cout << ",";
                    std::cout << percent(t.diedAtEncounter[k], t.runs);
                }
                std::cout << "]}" << (j + 1 < jobs.size() ? ",\n" : "\n");
            }
            std::cout << "  ]\n}\n";
        } else {
            std::cout << "difficulty,hero,style,accuracy,seeds_per_route,runs,floor1_pct,floor2_pct,win_pct,all9_pct,perfect_pct,boss1_attacks,boss2_attacks,boss3_attacks,malvel_entry_hp,win_hp";
            if (extended) {
                std::cout << ",died_hp_pct,died_strikes_pct,died_riddle_pct"
                          << ",died_f1_open_pct,died_f1_later_pct,died_f1_boss_pct"
                          << ",died_f2_open_pct,died_f2_later_pct,died_f2_boss_pct"
                          << ",died_f3_open_pct,died_f3_later_pct,died_f3_malvel_pct"
                          << ",malvel_entry_primary,malvel_entry_strikes";
            }
            std::cout << '\n';
            for (std::size_t j = 0; j < jobs.size(); ++j) {
                const auto& job = jobs[j];
                const auto& t = results[j];
                std::cout << DungeonRun::difficultyName(static_cast<Difficulty>(job.difficulty)) << ','
                          << DungeonRun::heroName(static_cast<Hero>(job.hero)) << ','
                          << StyleNames[static_cast<std::size_t>(job.style)] << ','
                          << job.accuracy << ',' << seeds << ',' << t.runs << ','
                          << percent(t.first, t.runs) << ',' << percent(t.second, t.runs) << ','
                          << percent(t.wins, t.runs) << ',' << percent(t.allBattles, t.runs) << ','
                          << percent(t.perfect, t.runs) << ','
                          << mean(static_cast<double>(t.attacks[0]), t.bosses[0]) << ','
                          << mean(static_cast<double>(t.attacks[1]), t.bosses[1]) << ','
                          << mean(static_cast<double>(t.attacks[2]), t.bosses[2]) << ','
                          << mean(t.healthAtMalvel, t.malvel) << ','
                          << mean(t.healthAfterWin, t.wins);
                if (extended) {
                    std::cout << ',' << percent(t.diedHp, t.runs)
                              << ',' << percent(t.diedStrikes, t.runs)
                              << ',' << percent(t.diedRiddle, t.runs);
                    for (std::size_t k = 0; k < 9; ++k) {
                        std::cout << ',' << percent(t.diedAtEncounter[k], t.runs);
                    }
                    std::cout << ',' << mean(t.primaryAtMalvel, t.malvel)
                              << ',' << mean(t.strikesAtMalvel, t.malvel);
                }
                std::cout << '\n';
            }
        }
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
