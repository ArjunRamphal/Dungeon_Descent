#include "DungeonRun.h"
#include <algorithm>
#include <cmath>
#include <iostream>
#include <set>
#include <stdexcept>
using namespace dungeon;

namespace {
void check(bool condition, const std::string& message) {
    if (!condition) throw std::runtime_error(message);
}
void tacticalAttack(DungeonRun& game) {
    const auto intent = game.bossIntent();
    if (intent.telegraphed && (intent.counterMultiplier > 1.f || intent.drainsStrike)) {
        game.attack(CombatAction::GuardStrike);
    } else if (intent.telegraphed && (intent.shattersOnPierce || (intent.heavyPierces && intent.damageTakenMultiplier < 1.f)) &&
               !intent.heavyBacklash && game.strikesLeft() >= 2) {
        game.attack(CombatAction::HeavyStrike);
    } else if (intent.undyingActive && game.enemyHealth() <= game.previewCombatAction(CombatAction::HeavyStrike).minDamage &&
               game.strikesLeft() >= 2) {
        game.attack(CombatAction::HeavyStrike);
    } else {
        game.attack(CombatAction::StandardStrike);
    }
}
void playRoom(DungeonRun& game, bool correct = true, bool storyChoices = false, bool merciful = true) {
    const int room = game.roomNumber();
    for (int steps = 0; steps < 100 && game.roomNumber() == room; ++steps) {
        switch (game.phase()) {
        case Phase::Room: {
            std::size_t choice = 0;
            if (game.room() == Room::Library) {
                if (game.player().hero == Hero::Mage) choice = 2;
                else if (game.player().hero == Hero::Rogue) choice = 1;
            }
            // A generous growth route exercises every fight, including the boss.
            if (game.room() == Room::Respite) choice = 1;
            if (game.room() == Room::Shop) choice = game.floorNumber() == 3 ? 2 : 1;
            if (game.room() == Room::Encounter && !merciful) choice = 1;
            if (storyChoices && game.room() == Room::Respite) choice = 0;
            if (storyChoices && game.room() == Room::Shop) choice = game.floorNumber() == 1 ? 2 : 0;
            game.choose(game.displayChoiceFor(choice));
            break;
        }
        case Phase::Combat:
            if (correct) tacticalAttack(game);
            else game.attack();
            break;
        case Phase::Riddle:
            if (correct) game.answer(game.riddle().correct);
            else for (std::size_t i = 0; i < 3; ++i) if (i != game.riddle().correct && game.answerAvailable(i)) { game.answer(i); break; }
            break;
        case Phase::Outcome:
        case Phase::RiddleOutcome:
        case Phase::Loot: game.advance(); break;
        default: return;
        }
    }
}
void finishFloor(DungeonRun& game, bool storyChoices = false, bool merciful = true) {
    for (int i = 0; i < 9 && game.inProgress() && game.phase() != Phase::Complete; ++i)
        playRoom(game, true, storyChoices, merciful);
    check(game.phase() == (game.floorNumber() == 3 ? Phase::Ending : Phase::Complete), "Complete the current floor");
}
bool playPerfectRun(DungeonRun& game, Hero hero, Biome first, Biome second, unsigned seed) {
    game.start(hero, first, seed);
    for (int step = 0; step < 900 && game.inProgress(); ++step) {
        if (game.phase() == Phase::Complete) game.descend(game.floorNumber() == 1 ? second : Biome::Lava);
        else if (game.phase() == Phase::Room) {
            std::size_t choice = 0;
            if (game.room() == Room::Library && game.floorNumber() < 3)
                choice = hero == Hero::Mage ? 2 : hero == Hero::Rogue ? 1 : 0;
            if (game.room() == Room::Respite) choice = game.floorNumber() == 1 ? 0 : 1;
            if (game.room() == Room::Shop) choice = game.floorNumber() == 2 ? 1 : 2;
            game.choose(game.displayChoiceFor(choice));
        } else if (game.phase() == Phase::Combat) tacticalAttack(game);
        else if (game.phase() == Phase::Riddle) game.answer(game.riddle().correct);
        else game.advance();
    }
    return game.phase() == Phase::Ending && game.ending() == Ending::Perfect;
}
}
int main(int argc, char** argv) {
    try {
        check(argc == 2, "Pass the assets directory");
        const std::filesystem::path assets = argv[1];
        DungeonRun game(assets);
        check(game.riddles().size() == 350, "Load all 350 Easy riddles");
        int completed = 0;
        std::set<std::array<Room, 3>> permutations;
        for (int hero = 0; hero < 4; ++hero) for (int biome = 0; biome < 2; ++biome) for (unsigned seed = 0; seed < 100; ++seed) {
            game.start(static_cast<Hero>(hero), static_cast<Biome>(biome), seed);
            for (const std::size_t idx : game.riddleOrder()) {
                const auto& r = game.riddles()[idx];
                check(r.question.empty() || r.question[0] != '[', "Floor 1 riddle route tag prefix is stripped");
                check(!r.requiredBiome.has_value() || *r.requiredBiome == game.firstBiome(),
                      "Floor 1 riddle pool excludes unchosen Floor 1 biome");
            }
            permutations.insert({game.route()[0], game.route()[1], game.route()[2]});
            check(game.roomNumber() == 1 && game.player().riddlesAnswered == 0, "New run resets progress");
            std::set<std::string> questions;
            for (int room = 1; room <= 9; ++room) {
                check(game.roomNumber() == room, "Visit all nine rooms in order");
                check(std::filesystem::exists(assets / game.image()), "Room artwork exists: " + game.image());
                check(!DungeonRun::readText(assets / game.storyFile()).empty(), "Room story exists");
                if (room < 9) questions.insert(game.riddle().question);
                playRoom(game);
                if (game.phase() == Phase::Defeat) break;
            }
            check(game.phase() == Phase::Complete, "Winning route failed: hero " + std::to_string(hero) + " seed " + std::to_string(seed));
            check(game.player().riddlesAnswered == 8 && game.player().riddlesCorrect == 8, "Eight non-boss riddles");
            check(questions.size() == 8, "Riddles do not repeat within a floor");
            check(game.player().battlesFought == 3 && game.player().battlesWon >= 1, "Three battles attempted and boss defeated");
            const auto finalStats = game.player().stats;
            game.advance(); game.attack(); game.answer(0); game.choose(0);
            check(game.phase() == Phase::Complete && game.player().stats == finalStats, "Terminal state ignores extra input");
            ++completed;
        }
        check(permutations.size() == 6, "All six opening room orders are reachable");

        // Failed chest riddles never award loot; timeout resolves only once.
        for (bool timeout : {false, true}) {
            game.start(Hero::Warrior, Biome::Ice, 12);
            while (game.room() != Room::Chest) playRoom(game);
            game.choose(0);
            check(game.phase() == Phase::Riddle, "Chest is sealed before its riddle");
            const auto before = game.player().stats;
            if (timeout) game.tick(10000); else game.answer((game.riddle().correct + 1) % 3);
            const auto after = game.player().stats;
            const int count = game.player().riddlesAnswered;
            game.tick(10000); game.answer(game.riddle().correct);
            check(game.player().riddlesAnswered == count, "A riddle resolves only once");
            check(after[Strength] < before[Strength], "Failure applies a stat penalty");
            const int room = game.roomNumber();
            game.advance();
            check(game.roomNumber() == room + 1 && game.player().stats == after, "Locked chest cannot award treasure");
        }
        game.start(Hero::Mage, Biome::Jungle, 12);
        while (game.room() != Room::Chest) playRoom(game);
        game.choose(0); game.tick(-5); game.tick(NAN);
        check(game.timeLeft() == game.timeLimit(), "Invalid deltas do not alter timers");
        game.answer(game.riddle().correct); game.advance();
        check(game.phase() == Phase::Loot, "Correct chest answer unlocks treasure");
        const auto beforeLoot = game.player().stats;
        game.advance();
        check(std::abs(game.player().stats[Health] - beforeLoot[Health] - 2.f * 0.95f * 1.5f) < .001f, "Chest health growth multiplier");
        const auto afterLoot = game.player().stats;
        game.advance();
        check(game.player().stats == afterLoot, "Chest reward is claimed once");

        // A losing run is terminal; extra input cannot revive or reset it.
        bool sawDefeat = false;
        game.start(Hero::Warrior, Biome::Jungle, 3);
        for (int i = 0; i < 9 && game.phase() != Phase::Defeat; ++i) playRoom(game, false);
        sawDefeat = game.phase() == Phase::Defeat;
        check(sawDefeat, "A losing run reaches defeat");
        const auto failedPlayer = game.player();
        game.advance(); check(game.phase() == Phase::Defeat, "Defeat cannot advance to another floor");
        game.choose(0); game.attack(); game.answer(0);
        check(!game.inProgress() && !game.descend(Biome::Desert) && game.player().stats == failedPlayer.stats, "Game over cannot resume a failed descent");

        // Floor 2 must be reached through a real first-floor victory, with all
        // player state preserved. Cover every hero and both choices on each floor.
        int threeFloorRuns = 0, hints = 0;
        std::set<std::array<Room, 3>> secondFloorOrders, thirdFloorOrders;
        game.start(Hero::Warrior, Biome::Ice, 1);
        check(!game.descend(Biome::Desert) && game.floorNumber() == 1, "Cannot skip the first guardian");
        for (int hero = 0; hero < 4; ++hero) for (int first = 0; first < 2; ++first)
            for (int second = 2; second < 4; ++second) for (unsigned seed = 0; seed < 100; ++seed) {
                game.start(static_cast<Hero>(hero), static_cast<Biome>(first), seed);
                finishFloor(game);
                const Player carried = game.player();
                check(game.canDescend(), "First guardian unlocks descent");
                check(!game.descend(Biome::Ice) && game.player().stats == carried.stats, "Reject invalid next biome without changing player");
                check(game.descend(static_cast<Biome>(second)), "Enter floor 2");
                check(game.floorNumber() == 2 && game.roomNumber() == 1, "Second floor resets local room progress");
                check(game.player().stats == carried.stats && game.player().hero == carried.hero &&
                      game.player().reputation == carried.reputation && game.player().riddlesAnswered == 8 &&
                      game.player().battlesFought == carried.battlesFought, "Stats, health, class and counters carry unchanged");
                check(game.riddles().size() == 350, "Load all 350 medium riddles");
                for (const std::size_t idx : game.riddleOrder()) {
                    const auto& r = game.riddles()[idx];
                    check(r.question.empty() || r.question[0] != '[', "Riddle route tag prefix is stripped");
                    check(!r.requiredBiome.has_value() || *r.requiredBiome == game.firstBiome() || *r.requiredBiome == game.biome(),
                          "Floor 2 riddle pool excludes unchosen Floor 1 biome");
                }
                check(!game.descend(Biome::Ghost), "A second descent cannot reset floor 2");
                const std::array<Room, 6> tail = {Room::Shop, Room::Chest, Room::Encounter, Room::Respite, Room::Battle, Room::Boss};
                check(std::equal(tail.begin(), tail.end(), game.route().begin() + 3), "Original second-floor route");
                secondFloorOrders.insert({game.route()[0], game.route()[1], game.route()[2]});
                std::set<std::string> questions;
                while (game.phase() != Phase::Complete && game.phase() != Phase::Defeat) {
                    check(std::filesystem::exists(assets / game.image()), "Floor 2 artwork exists: " + game.image());
                    check(!DungeonRun::readText(assets / game.storyFile()).empty(), "Floor 2 story exists");
                    if (game.biome() == Biome::Desert && game.room() == Room::Battle) {
                        const auto story = DungeonRun::readText(assets / game.storyFile());
                        check(game.roomNumber() == 8 ? story.find("scorpion") != std::string::npos : story.find("Sandwyrm") != std::string::npos,
                              "Desert enemy dialogue matches the scorpion/Sandwyrm artwork");
                    }
                    check(std::filesystem::exists(assets / "music" / game.musicFile()), "Biome music exists");
                    check(std::filesystem::exists(assets / game.mapImage()), "Second-floor map exists");
                    if (game.room() == Room::Boss) check(game.enemyMaxHealth() == 190.f, "Easy floor 2 guardian health");
                    else check(game.enemyMaxHealth() == 50.f, "Easy floor 2 ordinary enemy health");
                    if (game.roomNumber() < 9) questions.insert(game.riddle().question);
                    // Inspect actual riddle hints before resolving this room.
                    const int room = game.roomNumber();
                    while (game.roomNumber() == room && game.phase() != Phase::Complete && game.phase() != Phase::Defeat) {
                        if (game.phase() == Phase::Riddle) {
                            check(game.timeLimit() == 15 + std::floor(game.player().stats[Wisdom] / 2), "Floor 2 timer uses medium base time");
                            check(game.answerAvailable(game.riddle().correct), "Observation never hides the correct answer");
                            if (game.hasObservationHint()) {
                                ++hints;
                                int available = 0;
                                for (std::size_t i = 0; i < 3; ++i) {
                                    if (game.answerAvailable(i)) ++available;
                                    else { const int answered = game.player().riddlesAnswered; game.answer(i); check(game.player().riddlesAnswered == answered, "Hidden answer cannot be selected"); }
                                }
                                check(available == 2, "Observation removes exactly one false answer");
                            }
                            game.answer(game.riddle().correct);
                        } else if (game.phase() == Phase::Room) {
                            std::size_t choice = game.room() == Room::Respite || game.room() == Room::Shop ? 1 : 0;
                            if (game.room() == Room::Library && game.player().hero == Hero::Mage) choice = 2;
                            if (game.room() == Room::Library && game.player().hero == Hero::Rogue) choice = 1;
                            game.choose(game.displayChoiceFor(choice));
                        } else if (game.phase() == Phase::Combat) tacticalAttack(game);
                        else game.advance();
                    }
                }
                check(game.phase() == Phase::Complete, "Two-floor strategy failed: hero " + std::to_string(hero) + " second " + std::to_string(second) + " seed " + std::to_string(seed));
                check(questions.size() == 8 && game.player().riddlesAnswered == 16 && game.player().riddlesCorrect == 16, "Sixteen unique-per-floor riddles answered");
                check(game.player().battlesFought == 6 && game.player().reputation == carried.reputation + 3, "Second-floor battles and three reputation sources");
                check(game.message().find("Malvel") != std::string::npos, "Original guardian revelation is presented");
                check(game.canDescend() && game.inProgress(), "Second guardian opens the final floor without ending the run");
                const Player carriedToLava = game.player();
                check(!game.descend(Biome::Desert) && !game.descend(Biome::Ice), "Only Malvel's domain follows floor 2");
                check(game.descend(Biome::Lava), "Enter the third floor");
                check(game.player().stats == carriedToLava.stats && game.player().reputation == carriedToLava.reputation &&
                      game.player().battlesWon == carriedToLava.battlesWon && game.player().battlesFought == carriedToLava.battlesFought &&
                      game.player().riddlesAnswered == 16 && game.player().hero == carriedToLava.hero,
                      "The final floor carries the exact existing player");
                check(game.riddles().size() == 350 && game.floorNumber() == 3 && game.biome() == Biome::Lava, "Load all 350 hard riddles on floor 3");
                for (const std::size_t idx : game.riddleOrder()) {
                    const auto& r = game.riddles()[idx];
                    check(r.question.empty() || r.question[0] != '[', "Floor 3 riddle route tag prefix is stripped");
                    check(!r.requiredBiome.has_value() || *r.requiredBiome == game.firstBiome() ||
                          (game.secondBiome().has_value() && *r.requiredBiome == *game.secondBiome()) ||
                          *r.requiredBiome == Biome::Lava,
                          "Floor 3 riddle pool excludes unchosen Floor 2 biome");
                }
                check(!game.canDescend() && !game.descend(Biome::Lava), "Cannot reenter or skip the final floor");
                const std::array<Room, 6> thirdTail = {Room::Chest, Room::Battle, Room::Shop, Room::Encounter, Room::Respite, Room::Boss};
                check(std::equal(thirdTail.begin(), thirdTail.end(), game.route().begin() + 3), "Original third-floor route");
                thirdFloorOrders.insert({game.route()[0], game.route()[1], game.route()[2]});
                questions.clear();
                while (game.inProgress()) {
                    check(std::filesystem::exists(assets / game.image()), "Floor 3 artwork exists: " + game.image());
                    check(!DungeonRun::readText(assets / game.storyFile()).empty(), "Floor 3 story exists");
                    check(std::filesystem::exists(assets / "music" / game.musicFile()) && std::filesystem::exists(assets / game.mapImage()), "Lava map and music exist");
                    check(game.enemyMaxHealth() == (game.room() == Room::Boss ? 750.f : (game.roomNumber() <= 3 ? 195.f : 270.f)), "Easy third-floor enemy health");
                    if (game.room() == Room::Battle) {
                        const auto story = DungeonRun::readText(assets / game.storyFile());
                        check(story.find(game.roomNumber() == 5 ? "knight" : "dragon") != std::string::npos, "Lava enemy artwork matches its story");
                    }
                    if (game.phase() == Phase::Riddle) {
                        questions.insert(game.riddle().question);
                        check(game.timeLimit() == 10 + std::floor(game.player().stats[Wisdom] / 2), "Floor 3 uses the hard timer base");
                        const float health = game.player().stats[Health];
                        const int nextStreak = game.player().riddleStreak + 1;
                        const float streakMult = nextStreak >= 5 ? 1.05f : 1.f;
                        game.answer(game.riddle().correct);
                        check(std::abs(game.player().stats[Health] - health - 2.25f * 0.95f * 1.5f * streakMult) < .001f, "Hard-riddle rewards use floor, class and streak scaling");
                    } else if (game.phase() == Phase::Room) {
                        std::size_t choice = game.room() == Room::Respite ? 1 : game.room() == Room::Shop ? 2 : 0;
                        if (game.room() == Room::Library && game.player().hero == Hero::Mage) choice = 2;
                        if (game.room() == Room::Library && game.player().hero == Hero::Rogue) choice = 1;
                        game.choose(game.displayChoiceFor(choice));
                    } else if (game.phase() == Phase::Combat) {
                        const float health = game.player().stats[Health];
                        const float baseRetaliation = (game.room() == Room::Boss ? 6.5f : (game.roomNumber() <= 3 ? 4.5f : 5.f)) * game.bossIntent().counterMultiplier;
                        game.attack();
                        if (game.phase() == Phase::Combat)
                            check(std::abs(health - game.player().stats[Health] - baseRetaliation) < .001f,
                                  "Lava enemies retaliate with floor-scaled damage and boss/monster intents");
                    } else game.advance();
                }
                check(game.phase() == Phase::Ending && game.ending() == Ending::True, "Complete all three floors and earn the true ending");
                check(questions.size() == 8 && game.player().riddlesAnswered == 24 && game.player().riddlesCorrect == 24 && game.player().battlesFought == 9,
                      "Final results contain 24 riddles and nine attempted battles");
                check(game.enemyHealth() == 0 && game.player().battlesWon > carriedToLava.battlesWon, "Malvel's actual defeat counts as a battle victory");
                check(game.message() == DungeonRun::readText(assets / "textfiles/ending/trueending.txt") && std::filesystem::exists(assets / game.image()), "Original true ending text and art");
                const auto finished = game.player();
                game.attack(); game.advance(); game.answer(0); game.choose(0); game.tick(10000);
                check(!game.canDescend() && !game.descend(Biome::Lava) && game.player().stats == finished.stats && game.player().battlesWon == finished.battlesWon,
                      "Ending is terminal and cannot grant duplicate rewards");
                ++threeFloorRuns;
            }
        check(secondFloorOrders.size() == 6 && thirdFloorOrders.size() == 6 && hints > 0, "Exercise every opening order on every floor and observation hints");

        // Both second-floor chests need a solved seal. The vision and its
        // reputation reward are granted once, only by room five's chest.
        for (const bool timeout : {false, true}) {
            game.start(Hero::Mage, Biome::Jungle, 5); finishFloor(game);
            check(game.descend(Biome::Ghost), "Reach floor 2 for penalty checks");
            while (game.roomNumber() < 5) playRoom(game);
            game.choose(0);
            const auto before = game.player();
            if (timeout) game.tick(10000);
            else for (std::size_t i = 0; i < 3; ++i) if (i != game.riddle().correct && game.answerAvailable(i)) { game.answer(i); break; }
            check(std::abs(game.player().stats[Health] - (before.stats[Health] - (timeout ? 1.f : 3.f))) < .001f, "Floor 2 failure penalty doubles");
            game.advance();
            check(game.roomNumber() == 6 && game.player().reputation == before.reputation, "Failed seal denies vision and reputation");
        }
        game.start(Hero::Mage, Biome::Ice, 9); finishFloor(game);
        game.descend(Biome::Desert);
        while (game.roomNumber() < 5) playRoom(game);
        game.choose(0); game.answer(game.riddle().correct); game.advance();
        const auto beforeVision = game.player();
        game.advance();
        check(game.player().reputation == beforeVision.reputation + 1 &&
              std::abs(game.player().stats[Health] - beforeVision.stats[Health] - 4.f * 0.95f * 1.5f) < .001f &&
              game.message().find("Sophie") != std::string::npos, "Vision chest applies scaled reward and original revelation");
        const auto visionStats = game.player().stats;
        game.choose(0); game.answer(0); game.advance();
        check(game.roomNumber() == 6 && game.player().stats == visionStats, "Vision cannot be claimed twice");
        game.choose(1); // Take the vial rather than saving the butler.
        check(game.player().reputation == beforeVision.reputation + 1, "Selfish encounter grants no reputation");
        game.advance(); game.tick(10000); game.advance();
        while (game.phase() != Phase::Defeat && game.phase() != Phase::Complete) playRoom(game, false);
        // If this strong hero survives, repeat with poor answers to reach defeat.
        if (game.phase() == Phase::Complete) {
            game.start(Hero::Warrior, Biome::Ice, 3); finishFloor(game);
            game.descend(Biome::Desert);
            while (game.phase() != Phase::Defeat && game.phase() != Phase::Complete) playRoom(game, false);
        }
        check(game.phase() == Phase::Defeat, "A failed second-floor route reaches defeat");
        check(!game.inProgress() && !game.canDescend(), "Failed second-floor descent ends the run");
        game.start(Hero::Warrior, Biome::Jungle, 1);
        check(game.player().stats == DungeonRun::makePlayer(Hero::Warrior).stats && game.floorNumber() == 1 && game.player().reputation == 0, "New descent resets class ability exactly once");

        game.start(Hero::Mage, Biome::Ice, 9); finishFloor(game);
        game.descend(Biome::Ghost); finishFloor(game); game.descend(Biome::Lava);
        const DungeonRun lavaEntry = game;

        // Story choices and both sealed chests on the final floor award once.
        while (game.room() != Room::Library) playRoom(game);
        const auto beforeDiary = game.player();
        const std::size_t diaryIdx = game.displayChoiceFor(0);
        check(game.choices().at(diaryIdx) == "The Princess Diary", "displayChoiceFor(0) locates The Princess Diary after shuffling");
        game.choose(diaryIdx); game.choose(diaryIdx);
        check(game.player().reputation == beforeDiary.reputation + 1 &&
              std::abs(game.player().stats[Strength] - beforeDiary.stats[Strength] - 2.f) < .001f &&
              game.message().find(DungeonRun::readText(assets / "textfiles/biomes/lava/library/lavalibrarydiary.txt")) != std::string::npos,
              "The Princess Diary gives its original story, fixed stat reward and one reputation");
        for (const bool timeout : {false, true}) {
            game = lavaEntry;
            while (game.room() != Room::Chest) playRoom(game);
            game.choose(0);
            const auto before = game.player();
            if (timeout) game.tick(10000);
            else for (std::size_t i = 0; i < 3; ++i) if (i != game.riddle().correct && game.answerAvailable(i)) { game.answer(i); break; }
            check(std::abs(before.stats[Health] - game.player().stats[Health] - (timeout ? 1.5f : 4.5f)) < .001f, "Hard-riddle failure and timeout penalties");
            game.advance();
            check(game.player().reputation == before.reputation && game.phase() == Phase::Room, "Failed lava seal grants no orb or reputation");
        }
        game = lavaEntry;
        for (int target : {0, 4}) {
            while (target == 0 ? game.room() != Room::Chest : game.roomNumber() < target) playRoom(game);
            game.choose(0); game.answer(game.riddle().correct); game.advance();
            const auto before = game.player();
            const bool opening = game.roomNumber() <= 3;
            game.advance();
            check(std::abs(game.player().stats[Health] - before.stats[Health] - 6.f * 0.95f * 1.5f) < .001f &&
                  game.player().reputation == before.reputation + (opening ? 1 : 0), "Both lava chests give scaled loot; only the opening orb gives reputation");
            if (opening) check(game.message().find("Malvel") != std::string::npos, "Orb reveals Malvel's presence");
            const auto claimed = game.player();
            game.advance();
            check(game.player().stats == claimed.stats && game.player().reputation == claimed.reputation, "Lava loot cannot be claimed twice");
        }
        while (game.roomNumber() < 6) playRoom(game);
        for (std::size_t choice = 0; choice < 3; ++choice) {
            auto shop = game;
            const auto before = shop.player();
            const std::size_t displayed = shop.displayChoiceFor(choice);
            shop.choose(displayed);
            if (choice == 0) check(std::abs(shop.player().stats[Health] - before.stats[Health] - 5.f) < .001f, "Emberheart retains its fixed individual reward");
            if (choice == 1) check(std::abs(shop.player().stats[Strength] - before.stats[Strength] - 2.f) < .001f, "Corebound retains its fixed individual reward");
            if (choice == 2) check(std::abs(shop.player().stats[Health] - before.stats[Health] - 6.f * 0.95f * 1.5f) < .001f, "Inferno grants scaled all-stat rewards");
        }
        playRoom(game);
        for (std::size_t choice = 0; choice < 2; ++choice) {
            auto encounter = game;
            const auto before = encounter.player();
            encounter.choose(choice);
            check(encounter.player().reputation == before.reputation + (choice == 0 ? 1 : 0), "Threatening minions is the reputation choice");
            if (choice == 0) check(encounter.message().find(DungeonRun::readText(assets / "textfiles/biomes/lava/encounter/lavaminionfree.txt")) != std::string::npos, "Threatened minions reveal their original story");
            else check(std::abs(encounter.player().stats[Health] - before.stats[Health] - 6.f * 0.95f * 1.5f) < .001f, "Killing minions awards scaled stats");
        }

        // All three endings are reachable through real runs, without test-only
        // player mutation. Low reputation still wins, but misses the true ending.
        game.start(Hero::Mage, Biome::Jungle, 15); finishFloor(game, false, false);
        game.descend(Biome::Ghost); finishFloor(game, false, false);
        game.descend(Biome::Lava); finishFloor(game, false, false);
        check(game.phase() == Phase::Ending && game.ending() == Ending::Good && game.player().reputation < 5 &&
              game.message() == DungeonRun::readText(assets / "textfiles/ending/goodending.txt") && std::filesystem::exists(assets / game.image()),
              "A real low-reputation victory produces the original good ending");
        game.start(Hero::Mage, Biome::Ice, 9);
        for (int floor = 1; floor <= 2; ++floor) {
            while (game.inProgress() && game.phase() != Phase::Complete) {
                if (game.phase() == Phase::Room) {
                    const std::size_t choice = game.room() == Room::Battle ? 1 : game.room() == Room::Library ? 2 : 0;
                    game.choose(game.displayChoiceFor(choice));
                } else if (game.phase() == Phase::Riddle) game.answer(game.riddle().correct);
                else if (game.phase() == Phase::Combat) game.attack();
                else game.advance();
            }
            check(game.phase() == Phase::Complete, "Cautious route reaches the final floor");
            check(game.descend(floor == 1 ? Biome::Ghost : Biome::Lava), "Continue the cautious route");
        }
        while (game.inProgress()) {
            if (game.phase() == Phase::Room) {
                std::size_t choice = game.room() == Room::Battle ? 1 : game.room() == Room::Library ? 3 : 0;
                game.choose(game.displayChoiceFor(choice));
            } else if (game.phase() == Phase::Riddle) {
                for (std::size_t i = 0; i < 3; ++i) if (i != game.riddle().correct && game.answerAvailable(i)) { game.answer(i); break; }
            } else if (game.phase() == Phase::Combat) game.attack();
            else game.advance();
        }
        check(game.phase() == Phase::Ending && game.ending() == Ending::Bad && game.enemyHealth() > 0 &&
              game.message() == DungeonRun::readText(assets / "textfiles/ending/badending.txt") && std::filesystem::exists(assets / game.image()),
              "Losing the final battle produces the original bad ending (phase " + std::to_string(static_cast<int>(game.phase())) + ")");
        Player thresholds;
        thresholds.reputation = 5; thresholds.riddlesCorrect = 14; thresholds.battlesWon = 4;
        check(DungeonRun::resolveEnding(true, thresholds) == Ending::True, "Fourteen riddles meets the original true-ending threshold");
        thresholds.riddlesCorrect = 13; thresholds.battlesWon = 5;
        check(DungeonRun::resolveEnding(true, thresholds) == Ending::True, "Five battles is an alternative true-ending threshold");
        thresholds.battlesWon = 4;
        check(DungeonRun::resolveEnding(true, thresholds) == Ending::Good, "Thirteen riddles and four battles is below the threshold");
        thresholds.reputation = 4; thresholds.riddlesCorrect = 24; thresholds.battlesWon = 9;
        check(DungeonRun::resolveEnding(true, thresholds) == Ending::Good, "High performance cannot replace reputation");
        check(DungeonRun::resolveEnding(false, thresholds) == Ending::Bad, "Losing Malvel always gives the bad ending");

        Player perfect;
        perfect.battlesFought = perfect.battlesWon = 9;
        perfect.riddlesAnswered = perfect.riddlesCorrect = 24;
        perfect.reputation = 9;
        check(DungeonRun::resolveEnding(true, perfect) == Ending::Perfect, "A 100% run takes priority over the true ending");
        check(DungeonRun::resolveEnding(false, perfect) == Ending::Bad, "Perfect counters cannot replace defeating Malvel");
        for (int missed = 0; missed < 5; ++missed) {
            auto incomplete = perfect;
            if (missed == 0) incomplete.battlesFought = incomplete.battlesWon = 8;
            if (missed == 1) incomplete.battlesWon = 8;
            if (missed == 2) incomplete.riddlesAnswered = incomplete.riddlesCorrect = 23;
            if (missed == 3) incomplete.riddlesCorrect = 23;
            if (missed == 4) incomplete.reputation = 8;
            check(DungeonRun::resolveEnding(true, incomplete) == Ending::True,
                  "Skipping/losing a fight, missing/failing a riddle, or missing reputation keeps the true ending");
        }

        // Prove that the unlock can actually be earned with every hero and
        // biome pairing; no counters or stats are injected into these runs.
        int perfectRuns = 0;
        for (int hero = 0; hero < 4; ++hero) for (int first = 0; first < 2; ++first) for (int second = 2; second < 4; ++second) {
            bool unlocked = false;
            for (unsigned seed = 0; seed < 200 && !unlocked; ++seed)
                unlocked = playPerfectRun(game, static_cast<Hero>(hero), static_cast<Biome>(first), static_cast<Biome>(second), seed);
            check(unlocked, "Perfect ending must be reachable: hero " + std::to_string(hero) + " first " + std::to_string(first) + " second " + std::to_string(second));
            check(game.player().battlesFought == 9 && game.player().battlesWon == 9 && game.player().riddlesAnswered == 24 &&
                  game.player().riddlesCorrect == 24 && game.player().reputation == 9, "Perfect runs earn all required totals");
            check(game.endingName() == "A Crown in Ashes" && game.image() == "images/ending/perfectending.jpg" &&
                  game.storyFile() == "textfiles/ending/perfectending.txt" && std::filesystem::exists(assets / game.image()), "Perfect ending uses its named artwork and story");
            check(game.message() == DungeonRun::readText(assets / game.storyFile()) && game.message().find("The princess is dead.") != std::string::npos,
                  "The new ending's full story resolves Sophie's death");
            const auto finished = game.player();
            game.attack(); game.advance(); game.choose(0); game.answer(0); game.tick(10000);
            check(!game.inProgress() && !game.canDescend() && !game.descend(Biome::Lava) &&
                  game.ending() == Ending::Perfect && game.player().stats == finished.stats && game.player().battlesWon == 9,
                  "Perfect ending is terminal and cannot award a tenth victory");
            ++perfectRuns;
        }

        // Feature #7: Choice buttons omit all reward previews ("/ ..." suffixes).
        for (int floor = 1; floor <= 3; ++floor) {
            const Biome b = floor == 1 ? Biome::Ice : floor == 2 ? Biome::Desert : Biome::Lava;
            for (int seed = 0; seed < 10; ++seed) {
                if (floor == 1) game.start(Hero::Warrior, b, seed);
                else {
                    game.start(Hero::Mage, Biome::Ice, seed);
                    finishFloor(game);
                    game.descend(b);
                    if (floor == 3) { finishFloor(game); game.descend(Biome::Lava); }
                }
                while (game.inProgress() && game.phase() != Phase::Complete) {
                    if (game.phase() == Phase::Room) {
                        for (const auto& label : game.choices()) {
                            check(label.find(" / ") == std::string::npos, "Choice label must not contain reward preview: " + label);
                            check(label.find('+') == std::string::npos, "Choice label must not reveal numeric stat reward: " + label);
                        }
                        game.choose(game.room() == Room::Library ? 2 : 0);
                    } else if (game.phase() == Phase::Combat) game.attack();
                    else if (game.phase() == Phase::Riddle) game.answer(game.riddle().correct);
                    else game.advance();
                }
                if (floor == 2 && game.biome() == Biome::Desert) {
                    game.start(Hero::Mage, Biome::Ice, seed);
                    finishFloor(game);
                    game.descend(Biome::Ghost);
                    while (game.inProgress() && game.phase() != Phase::Complete) {
                        if (game.phase() == Phase::Room) {
                            for (const auto& label : game.choices()) {
                                check(label.find(" / ") == std::string::npos && label.find('+') == std::string::npos,
                                      "Ghost choice label must not contain reward preview: " + label);
                            }
                            game.choose(game.room() == Room::Library ? 2 : 0);
                        } else if (game.phase() == Phase::Combat) game.attack();
                        else if (game.phase() == Phase::Riddle) game.answer(game.riddle().correct);
                        else game.advance();
                    }
                }
                break;
            }
        }

        // Feature #6: Balanced class growth (flat 1.0x primary/non-health stats, uniform 1.5x Health on all-stat rewards).
        {
            game.start(Hero::Mage, Biome::Ice, 5);
            while (game.room() != Room::Library) playRoom(game);
            const auto beforeStrBook = game.player().stats;
            game.choose(game.displayChoiceFor(0));
            check(std::abs(game.player().stats[Strength] - beforeStrBook[Strength] - 2.f) < .001f,
                  "Mage does not get extra multiplier on off-class Strength book");
            game.start(Hero::Mage, Biome::Ice, 5);
            while (game.room() != Room::Library) playRoom(game);
            const auto beforeWisBook = game.player().stats;
            game.choose(game.displayChoiceFor(2));
            check(std::abs(game.player().stats[Wisdom] - beforeWisBook[Wisdom] - 2.f) < .001f,
                  "Mage uses flat 1.0x growth on primary stat Wisdom");
        }

        // Feature #8, #2, #10: Tactical combat choices, CombatMathSummary, Stat Tooltips, and Stat Deltas.
        {
            const auto tooltips = DungeonRun::statTooltips();
            for (std::size_t s = 0; s < 6; ++s) {
                check(!tooltips[s].empty() && tooltips[s] == DungeonRun::statTooltip(static_cast<Stat>(s)),
                      "Each stat provides a non-empty descriptive tooltip");
            }
            check(DungeonRun::statTooltip(Accuracy).find("50") != std::string::npos, "Accuracy tooltip documents crit denominator");
            check(DungeonRun::statTooltip(Agility).find("10") != std::string::npos, "Agility tooltip documents strike scaling");
            check(DungeonRun::statTooltip(Wisdom).find("2") != std::string::npos, "Wisdom tooltip documents timer scaling");

            for (int h = 0; h < 4; ++h) {
                const Hero hero = static_cast<Hero>(h);
                game.start(hero, Biome::Ice, 42, Difficulty::Medium);
                while (game.room() != Room::Battle) playRoom(game);
                const auto preBattleSummary = game.combatSummary();
                check(preBattleSummary.baseDamage >= 1.f &&
                      preBattleSummary.heavyDamage > preBattleSummary.baseDamage &&
                      preBattleSummary.guardDamage <= preBattleSummary.baseDamage &&
                      preBattleSummary.guardCounterDamage < preBattleSummary.enemyCounterDamage &&
                      preBattleSummary.minStrikes >= 3 && preBattleSummary.maxStrikes >= preBattleSummary.minStrikes,
                      "Pre-battle combat math summary exposes valid bounds and tactical previews");

                game.choose(0);
                check(game.phase() == Phase::Combat, "Entering battle switches to Combat phase");
                const auto combatChoices = game.choices();
                check(combatChoices.size() == 4, "Combat phase offers four tactical choices");
                check(game.classAbilityAvailable() && game.combatChoiceAvailable(3), "Class ability starts available once per battle");

                // Exercise Guard Strike (index 2).
                const float hpBeforeGuard = game.player().stats[Health];
                const float enemyBeforeGuard = game.enemyHealth();
                game.choose(2);
                const auto guardEx = game.lastCombatExchange();
                check(guardEx.valid && guardEx.action == CombatAction::GuardStrike && guardEx.guarded && guardEx.strikesSpent == 1,
                      "Guard strike records guarded exchange metadata");
                if (game.phase() == Phase::Combat) {
                    check(guardEx.counterattacked &&
                          std::abs(guardEx.counterDamage - preBattleSummary.guardCounterDamage) < .001f &&
                          std::abs((hpBeforeGuard - game.player().stats[Health]) - guardEx.counterDamage) < .001f,
                          "Guard strike reduces counterattack damage to 25%");
                    check(enemyBeforeGuard > game.enemyHealth(), "Guard strike deals damage to enemy");
                }

                // Exercise Heavy Strike (index 1) and Class Ability (index 3) in a Guardian fight with plenty of strikes.
                game.start(hero, Biome::Ice, 42, Difficulty::Hard);
                while (game.room() != Room::Boss) playRoom(game);
                game.choose(0);
                const int strikesBeforeAbility = game.strikesLeft();
                const float hpBeforeAbility = game.player().stats[Health];
                game.choose(3);
                const auto abilityEx = game.lastCombatExchange();
                check(abilityEx.valid && abilityEx.action == CombatAction::ClassAbility && !game.classAbilityAvailable() &&
                      !game.combatChoiceAvailable(3), "Class ability marks itself used for the rest of this battle");
                if (hero == Hero::Warrior) {
                    check(!abilityEx.counterattacked && game.player().stats[Health] == hpBeforeAbility,
                          "Warrior Shield Bash blocks enemy counterattack");
                } else if (hero == Hero::Ranger) {
                    check(abilityEx.critical, "Ranger Precision Shot guarantees critical strike");
                } else if (hero == Hero::Mage) {
                    check(game.player().stats[Health] > hpBeforeAbility - game.enemyDamage(),
                          "Mage Arcane Surge restores health during the strike");
                } else if (hero == Hero::Rogue) {
                    check(!abilityEx.counterattacked && game.strikesLeft() == strikesBeforeAbility,
                          "Rogue Shadow Step evades counterattack and refunds its strike");
                }
                const int strikesBeforeHeavy = game.strikesLeft();
                if (strikesBeforeHeavy >= 2 && game.phase() == Phase::Combat) {
                    game.choose(1);
                    const auto heavyEx = game.lastCombatExchange();
                    check(heavyEx.valid && heavyEx.action == CombatAction::HeavyStrike && heavyEx.strikesSpent == 2 &&
                          game.strikesLeft() == strikesBeforeHeavy - 2,
                          "Heavy strike spends 2 strikes");
                }
            }

            // Verify stat change deltas across Outcome, RiddleOutcome, and Loot, and clearing on advance.
            game.start(Hero::Warrior, Biome::Ice, 12, Difficulty::Easy);
            while (game.room() != Room::Library) playRoom(game);
            game.choose(game.displayChoiceFor(0));
            check(game.phase() == Phase::Outcome && std::abs(game.lastStatDeltas()[Strength] - 2.f) < .001f &&
                  game.lastStatDeltas()[Wisdom] == 0.f, "Outcome tracks exact per-stat deltas");
            game.advance();
            check(game.phase() == Phase::Riddle && game.lastStatDeltas()[Strength] == 0.f,
                  "Entering Riddle clears prior stat deltas");
            const int nextStreak = game.player().riddleStreak + 1;
            const float streakMult = nextStreak >= 5 ? 1.05f : 1.f;
            game.answer(game.riddle().correct);
            check(game.phase() == Phase::RiddleOutcome && std::abs(game.lastStatDeltas()[Health] - 0.75f * 0.95f * 1.5f * streakMult) < .001f &&
                  std::abs(game.lastStatDeltas()[Strength] - 0.75f * 0.95f * streakMult) < .001f,
                  "RiddleOutcome tracks positive stat deltas");
            game.advance();
            check(game.phase() == Phase::Room && game.lastStatDeltas()[Health] == 0.f, "Advancing to next room clears deltas");
        }

        // Feature #4: Custom Seed parsing, Daily Run seed determinism, and seed exposure.
        {
            check(DungeonRun::parseSeed("42") == 42u, "Numeric seed parses directly");
            check(DungeonRun::parseSeed("  007 ") == 7u, "Trimmed numeric seed parses directly");
            const auto alpha1 = DungeonRun::parseSeed("Aethoria-Race-1");
            const auto alpha2 = DungeonRun::parseSeed("Aethoria-Race-1");
            const auto alpha3 = DungeonRun::parseSeed("Aethoria-Race-2");
            check(alpha1 == alpha2 && alpha1 != alpha3 && alpha1 != 0, "Alphanumeric seeds hash deterministically");
            const auto d1 = DungeonRun::dailyRunSeed(2026, 11, 21);
            const auto d2 = DungeonRun::dailyRunSeed(2026, 11, 21);
            const auto d3 = DungeonRun::dailyRunSeed(2026, 11, 22);
            check(d1 == d2 && d1 != d3 && d1 != 0, "Daily run seed is deterministic per date");
            const auto todayStr = DungeonRun::dailyRunDateString();
            check(todayStr.size() == 10 && todayStr[4] == '-' && todayStr[7] == '-' && DungeonRun::dailyRunSeedForToday() != 0,
                  "Today daily seed and formatted date are valid");

            DungeonRun runA(assets), runB(assets);
            runA.start(Hero::Ranger, Biome::Ice, alpha1, Difficulty::Medium);
            runB.start(Hero::Ranger, Biome::Ice, alpha1, Difficulty::Medium);
            check(runA.seed() == alpha1 && runA.route() == runB.route() &&
                  runA.riddle().question == runB.riddle().question,
                  "Matching custom seed produces identical shuffle and riddles");
        }

        // Riddle Streak Bonus and sourceRiddles (1,050 total).
        {
            check(game.sourceRiddles()[0].size() == 350 &&
                  game.sourceRiddles()[1].size() == 350 &&
                  game.sourceRiddles()[2].size() == 350,
                  "sourceRiddles exposes all 1,050 riddles across Easy/Medium/Hard");

            game.start(Hero::Warrior, Biome::Ice, 12, Difficulty::Easy);
            int streakChecked = 0;
            for (int step = 0; step < 120 && streakChecked < 6 && game.inProgress(); ++step) {
                if (game.phase() == Phase::Riddle) {
                    const float before = game.player().stats[Health];
                    if (streakChecked == 5) {
                        // Wrong answer resets streak while preserving bestRiddleStreak.
                        game.answer((game.riddle().correct + 1) % 3);
                        check(game.player().riddleStreak == 0 && game.player().bestRiddleStreak == 5,
                              "Wrong answer resets current streak while retaining bestRiddleStreak");
                    } else {
                        game.answer(game.riddle().correct);
                        const int s = game.player().riddleStreak;
                        const float mult = s >= 5 ? 1.05f : 1.f;
                        check(std::abs(game.player().stats[Health] - before - 0.75f * 0.95f * 1.5f * mult) < .001f,
                              "Riddle streak applies exact +5% (5+) stat bonus");
                    }
                    ++streakChecked;
                } else if (game.phase() == Phase::Room) {
                    game.choose(0);
                } else if (game.phase() == Phase::Combat) {
                    game.attack();
                } else {
                    game.advance();
                }
            }
            check(streakChecked == 6, "Exercised riddle streak tiers 1..5 and reset");
        }

        // Seeded Library book & Shop item shuffling: deterministic per seed/room, exact label-to-reward mapping, and suspend-save invariant.
        {
            std::set<std::vector<std::string>> libOrders;
            std::set<std::vector<std::string>> shopOrders;
            for (unsigned seed = 1; seed <= 40; ++seed) {
                game.start(Hero::Warrior, Biome::Ice, seed, Difficulty::Easy);
                while (game.room() != Room::Library) playRoom(game);
                const auto firstLib = game.choices();
                libOrders.insert(firstLib);
                // Exact same seed produces exact same order; serialize/deserialize preserves order too.
                DungeonRun replay(assets);
                replay.start(Hero::Warrior, Biome::Ice, seed, Difficulty::Easy);
                while (replay.room() != Room::Library) playRoom(replay);
                check(replay.choices() == firstLib, "Same seed reproduces identical shuffled Library book order");
                DungeonRun restored(assets);
                restored.deserializeState(game.serializeState());
                check(restored.choices() == firstLib, "Suspend save reload preserves exact shuffled Library book order");

                // Every displayed Library book awards the exact stat matching its title.
                for (std::size_t idx = 0; idx < firstLib.size(); ++idx) {
                    auto copy = game;
                    const auto before = copy.player().stats;
                    copy.choose(idx);
                    const auto& label = firstLib[idx];
                    if (label == "The Art of Warfare") check(copy.player().stats[Strength] > before[Strength], "The Art of Warfare boosts Strength regardless of slot");
                    else if (label == "The Whispering Winds") check(copy.player().stats[Agility] > before[Agility], "The Whispering Winds boosts Agility regardless of slot");
                    else if (label == "The Ancient Lore") check(copy.player().stats[Wisdom] > before[Wisdom], "The Ancient Lore boosts Wisdom regardless of slot");
                    else if (label == "The Heart of the Forest") check(copy.player().stats[Observation] > before[Observation], "The Heart of the Forest boosts Observation regardless of slot");
                    else check(false, "Unexpected Library book label: " + label);
                }

                while (game.room() != Room::Shop) playRoom(game);
                const auto shopList = game.choices();
                shopOrders.insert(shopList);
                DungeonRun restoredShop(assets);
                restoredShop.deserializeState(game.serializeState());
                check(restoredShop.choices() == shopList, "Suspend save reload preserves exact shuffled Shop item order");
                for (std::size_t idx = 0; idx < shopList.size(); ++idx) {
                    auto copy = game;
                    const auto before = copy.player();
                    copy.choose(idx);
                    const auto& label = shopList[idx];
                    if (label == "Health Potion") check(copy.player().stats[Health] > before.stats[Health] && copy.player().stats[Wisdom] == before.stats[Wisdom], "Health Potion boosts Health only regardless of slot");
                    else if (label == "Stat Increase Potion") check(copy.player().stats[Wisdom] > before.stats[Wisdom] && copy.player().stats[Strength] > before.stats[Strength], "Stat Increase Potion boosts all stats regardless of slot");
                    else if (label == "Book of Knowledge") check(copy.player().reputation == before.reputation + 1, "Book of Knowledge grants Reputation regardless of slot");
                    else check(false, "Unexpected Shop item label: " + label);
                }
            }
            check(libOrders.size() >= 10, "Library book order shuffles broadly across seeds");
            check(shopOrders.size() == 6, "Shop item order hits all 6 permutations across seeds");
        }

        // Verify all 10 unique ordinary monster battle traits & canonical names across all 5 biomes.
        {
            auto reachBattle = [&](Biome firstBio, Biome secondBio, int targetFloor, bool secondBattle, Difficulty diff) {
                for (unsigned seed = 42u; seed < 80u; ++seed) {
                    DungeonRun r(assets);
                    r.start(Hero::Warrior, firstBio, seed, diff);
                    for (int step = 0; step < 900 && r.inProgress(); ++step) {
                        if (r.floorNumber() == targetFloor && r.phase() == Phase::Room && r.room() == Room::Battle) {
                            const bool isSecond = (targetFloor == 2) ? (r.roomNumber() == 8) : (r.roomNumber() == 5);
                            if (isSecond == secondBattle) return r;
                        }
                        if (r.phase() == Phase::Complete) {
                            r.descend(r.floorNumber() == 1 ? secondBio : Biome::Lava);
                        } else if (r.phase() == Phase::Room) {
                            if (r.room() == Room::Battle) r.choose(0);
                            else if (r.room() == Room::Respite) r.choose(1);
                            else if (r.room() == Room::Shop) r.choose(r.displayChoiceFor(r.floorNumber() == 3 ? 2 : 1));
                            else if (r.room() == Room::Library) r.choose(r.displayChoiceFor(0));
                            else if (r.room() == Room::Encounter) r.choose(1);
                            else r.choose(0);
                        } else if (r.phase() == Phase::Combat) {
                            const auto intent = r.bossIntent();
                            if (r.classAbilityAvailable()) r.attack(CombatAction::ClassAbility);
                            else if (intent.telegraphed && (intent.counterMultiplier > 1.f || intent.drainsStrike)) r.attack(CombatAction::GuardStrike);
                            else if (intent.heavyPierces && intent.damageTakenMultiplier < 1.f && !intent.heavyBacklash && r.strikesLeft() >= 2) r.attack(CombatAction::HeavyStrike);
                            else r.attack(CombatAction::StandardStrike);
                        } else if (r.phase() == Phase::Riddle) {
                            r.answer(r.riddle().correct);
                        } else {
                            r.advance();
                        }
                    }
                }
                throw std::runtime_error("Failed to reach monster battle for trait verification");
            };

            // 1. Glacier Troll: Runic Frost Club
            {
                auto r = reachBattle(Biome::Ice, Biome::Desert, 1, false, Difficulty::Impossible);
                check(r.enemyName() == "Glacier Troll" && r.enemyTraitName() == "Runic Frost Club", "Glacier Troll name and trait");
                r.choose(0);
                check(!r.bossIntent().isBoss && r.bossIntent().counterMultiplier == 1.f, "Glacier Troll turn 1 is normal");
                r.attack(CombatAction::GuardStrike);
                check(r.bossTurn() == 2 && r.bossIntent().telegraphed && std::abs(r.bossIntent().counterMultiplier - 1.5f) < .001f,
                      "Glacier Troll even turns trigger 1.5x Runic Frost Club");
            }
            // 2. Ice Golem: Glacial Shell
            {
                auto r = reachBattle(Biome::Ice, Biome::Desert, 1, true, Difficulty::Impossible);
                check(r.enemyName() == "Ice Golem" && r.enemyTraitName() == "Glacial Shell", "Ice Golem name and trait");
                r.choose(0);
                check(std::abs(r.bossIntent().damageTakenMultiplier - 0.70f) < .001f && r.bossIntent().shattersOnPierce,
                      "Ice Golem starts with 30% Glacial Shell");
                r.attack(CombatAction::HeavyStrike);
                check(r.enemyShellBroken() && r.lastCombatExchange().shellShattered && r.bossIntent().damageTakenMultiplier == 1.f,
                      "Heavy Strike shatters Glacial Shell permanently");
            }
            // 3. Jungle Troll: Moss Regeneration
            {
                auto r = reachBattle(Biome::Jungle, Biome::Desert, 1, false, Difficulty::Impossible);
                check(r.enemyName() == "Jungle Troll" && r.enemyTraitName() == "Moss Regeneration", "Jungle Troll name and trait");
                r.choose(0);
                check(std::abs(r.bossIntent().regenRatio - 0.10f) < .001f, "Jungle Troll has 10% Moss Regeneration");
                r.attack(CombatAction::GuardStrike);
                check(r.lastCombatExchange().enemyHealed > 0.f, "Jungle Troll heals after surviving exchange");
            }
            // 4. Jungle Golem: Tangled Vines
            {
                auto r = reachBattle(Biome::Jungle, Biome::Desert, 1, true, Difficulty::Impossible);
                check(r.enemyName() == "Jungle Golem" && r.enemyTraitName() == "Tangled Vines", "Jungle Golem name and trait");
                r.choose(0);
                check(!r.bossIntent().drainsStrike, "Jungle Golem turn 1 does not drain strike");
                r.attack(CombatAction::GuardStrike);
                check(r.bossIntent().drainsStrike, "Jungle Golem turn 2 telegraphs Tangled Vines strike drain");
                const int beforeStrikes = r.strikesLeft();
                r.attack(CombatAction::StandardStrike);
                check(r.lastCombatExchange().strikesDrained == 1 && r.strikesLeft() == beforeStrikes - 2,
                      "Unguarded strike against Tangled Vines drains 1 extra strike");
            }
            // 5. The Sandwyrm: Sandstone Ambush & Armored Scales
            {
                auto r = reachBattle(Biome::Ice, Biome::Desert, 2, false, Difficulty::Hard);
                check(r.enemyName() == "The Sandwyrm" && r.enemyTraitName() == "Sandstone Ambush", "Sandwyrm name and trait");
                r.choose(0);
                check(std::abs(r.bossIntent().counterMultiplier - 1.35f) < .001f &&
                      std::abs(r.bossIntent().damageTakenMultiplier - 0.75f) < .001f,
                      "Sandwyrm turn 1 has 1.35x Sandstone Ambush + 25% Armored Scales");
                r.attack(CombatAction::GuardStrike);
                check(r.bossIntent().counterMultiplier == 1.f &&
                      std::abs(r.bossIntent().damageTakenMultiplier - 0.75f) < .001f,
                      "Sandwyrm turn 2 keeps 25% Armored Scales without ambush");
            }
            // 6. Giant Scorpion: Venomous Stinger
            {
                auto r = reachBattle(Biome::Ice, Biome::Desert, 2, true, Difficulty::Hard);
                check(r.enemyName() == "Giant Scorpion" && r.enemyTraitName() == "Venomous Stinger", "Giant Scorpion name and trait");
                r.choose(0);
                check(r.bossIntent().appliesVenom && r.playerVenomStacks() == 0, "Giant Scorpion starts with Venomous Stinger");
                const float hpBefore = r.player().stats[Health];
                const auto prev = r.previewCombatAction(CombatAction::StandardStrike);
                r.attack(CombatAction::StandardStrike);
                if (r.phase() == Phase::Combat) {
                    check(r.playerVenomStacks() == 1 && r.lastCombatExchange().venomDamage > 0.f &&
                          std::abs((hpBefore - r.player().stats[Health]) - prev.expectedCounter) < .001f,
                          "Unguarded Scorpion counter injects Venom x1 and matches preview");
                    const float hpBeforeGuard = r.player().stats[Health];
                    const auto prevGuard = r.previewCombatAction(CombatAction::GuardStrike);
                    r.attack(CombatAction::GuardStrike);
                    if (r.phase() == Phase::Combat) {
                        check(r.playerVenomStacks() == 1 &&
                              std::abs((hpBeforeGuard - r.player().stats[Health]) - prevGuard.expectedCounter) < .001f,
                              "Guard blocks additional Venom stacks while existing Venom ticks");
                    }
                }
            }
            // 7. Restless Zombie: Undying Resilience
            {
                auto r = reachBattle(Biome::Ice, Biome::Ghost, 2, false, Difficulty::Hard);
                check(r.enemyName() == "Restless Zombie" && r.enemyTraitName() == "Undying Resilience", "Restless Zombie name and trait");
                r.choose(0);
                check(r.bossIntent().undyingActive && !r.enemyUndyingUsed(), "Restless Zombie starts with Undying Resilience");
                check(r.previewCombatAction(CombatAction::HeavyStrike).effect.find("Undying") != std::string::npos,
                      "Heavy Strike preview notes Undying bypass");
            }
            // 8. The Werewolf: Blood Frenzy
            {
                auto r = reachBattle(Biome::Ice, Biome::Ghost, 2, true, Difficulty::Hard);
                check(r.enemyName() == "The Werewolf" && r.enemyTraitName() == "Blood Frenzy", "Werewolf name and trait");
                r.choose(0);
                check(r.bossIntent().counterMultiplier == 1.f && r.bossIntent().lifestealRatio == 0.f,
                      "Werewolf starts with Blood Frenzy dormant above 50% HP");
                while (r.phase() == Phase::Combat && r.enemyHealth() > r.enemyMaxHealth() * 0.5f && r.strikesLeft() > 1) {
                    r.attack(CombatAction::StandardStrike);
                }
                if (r.phase() == Phase::Combat && r.enemyHealth() <= r.enemyMaxHealth() * 0.5f) {
                    check(r.bossIntent().telegraphed &&
                          std::abs(r.bossIntent().counterMultiplier - 1.45f) < .001f &&
                          std::abs(r.bossIntent().lifestealRatio - 1.0f) < .001f,
                          "Werewolf below 50% HP activates Blood Frenzy (1.45x counter + 100% lifesteal)");
                }
            }
            // 9. Lava Mini Dragon: Searing Scales
            {
                auto r = reachBattle(Biome::Ice, Biome::Ghost, 3, false, Difficulty::Hard);
                check(r.enemyName() == "Lava Mini Dragon" && r.enemyTraitName() == "Searing Scales", "Lava Mini Dragon name and trait");
                r.choose(0);
                check(r.bossIntent().heavyBacklash && std::abs(r.bossIntent().heavyCounterBonus - 1.30f) < .001f,
                      "Lava Mini Dragon has +30% Searing Scales Heavy backlash");
                const auto prevHeavy = r.previewCombatAction(CombatAction::HeavyStrike);
                check(std::abs(prevHeavy.expectedCounter - r.enemyDamage() * 1.25f * 1.30f) < .001f,
                      "Lava Mini Dragon Heavy Strike preview includes Searing Scales backlash");
            }
            // 10. The Lava Knight: Volcanic Stance
            {
                auto r = reachBattle(Biome::Ice, Biome::Ghost, 3, true, Difficulty::Hard);
                check(r.enemyName() == "The Lava Knight" && r.enemyTraitName() == "Volcanic Stance", "Lava Knight name and trait");
                r.choose(0);
                check(r.bossIntent().name == "Volcanic Plate" &&
                      std::abs(r.bossIntent().damageTakenMultiplier - 0.65f) < .001f && r.bossIntent().heavyPierces,
                      "Lava Knight odd turns use Volcanic Plate (35% reduction, Heavy pierces)");
                r.attack(CombatAction::GuardStrike);
                if (r.phase() == Phase::Combat) {
                    check(r.bossIntent().name == "Molten Cleave" &&
                          std::abs(r.bossIntent().counterMultiplier - 1.65f) < .001f && r.bossIntent().damageTakenMultiplier == 1.f,
                          "Lava Knight even turns use Molten Cleave (1.65x counterattack)");
                }
            }
        }

        std::cout << completed << " first-floor runs, " << threeFloorRuns << " complete three-floor runs and " << perfectRuns
                  << " earned perfect endings; all four endings, carryover, routes, rewards, hints, timeouts, tactical combat, 10 unique monster traits, streaks, seeds, shuffled Library/Shop choices and assets passed.\n";
        return 0;
    } catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
}
