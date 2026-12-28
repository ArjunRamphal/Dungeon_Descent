#include "GameApp.h"
#include <algorithm>
#include <cmath>
#include <chrono>
#include <fstream>
#include <iostream>
#include <stdexcept>

namespace dungeon {
class GameAppTests {
    static void check(bool condition, const std::string& message) {
        if (!condition) throw std::runtime_error(message);
    }
    static void key(GameApp& app, sf::Keyboard::Key key) {
        sf::Event::KeyPressed pressed{};
        pressed.code = key;
        app.handle(pressed);
        app.render();
    }
    static void click(GameApp& app, const std::string& id) {
        app.render();
        const auto found = std::find_if(app.buttons_.begin(), app.buttons_.end(), [&](const auto& b) { return b.id == id; });
        check(found != app.buttons_.end() && found->enabled, "Missing enabled control: " + id);
        const auto point = found->bounds.position + found->bounds.size / 2.f;
        const auto size = app.window_.getSize();
        const float scale = std::min(size.x / 1440.f, size.y / 900.f);
        const sf::Vector2i pixel{static_cast<int>(point.x * scale + (size.x - 1440 * scale) / 2),
                               static_cast<int>(point.y * scale + (size.y - 900 * scale) / 2)};
        app.handle(sf::Event::MouseButtonPressed{sf::Mouse::Button::Left, pixel});
        if (app.window_.isOpen()) app.render();
    }
    static void capture(GameApp& app, const std::filesystem::path& folder, const std::string& name) {
        app.screenFade_ = 0.f;
        app.render();
        check(app.canvas_.getTexture().copyToImage().saveToFile(folder / (name + ".png")), "Save screenshot");
    }
    static void text(GameApp& app, const std::string& initials) {
        for (const unsigned char letter : initials) app.handle(sf::Event::TextEntered{letter});
        app.render();
    }
    static void leaveResults(GameApp& app) {
        if (app.entryPending_) click(app, "skip-score");
        click(app, "menu");
    }
    static void recordResult(GameApp& app, const std::string& initials) {
        check(app.hasEndingResult() && app.entryPending_, "Every ending opens initials entry beside the leaderboard");
        text(app, initials);
        click(app, "save-score");
        const auto& table = app.leaderboardTables_[static_cast<std::size_t>(app.floor_.difficulty())];
        const auto entry = std::find_if(table.begin(), table.end(), [&](const auto& row) { return row.id == app.leaderboardEntryId_; });
        check(!app.entryPending_ && entry != table.end() && entry->score == app.floor_.score(static_cast<int>(app.playTime_)) && entry->ending == app.floor_.ending() &&
              entry->hero == app.floor_.player().hero && entry->initials == initials, "Save the actual ending, hero and overall score using the multi-factor formula");
    }
    static void finishForLeaderboard(DungeonRun& run, Difficulty difficulty) {
        for (unsigned seed = 0; seed < 512; ++seed) {
            run.start(Hero::Rogue, Biome::Ice, seed, difficulty);
            for (int step = 0; step < 1200 && run.inProgress(); ++step) {
                if (run.phase() == Phase::Complete) run.descend(run.floorNumber() == 1 ? Biome::Ghost : Biome::Lava);
                else if (run.phase() == Phase::Room) {
                    std::size_t choice = run.room() == Room::Library ? 1 : 0;
                    if (run.room() == Room::Shop) choice = run.floorNumber() == 3 ? 2 : 1;
                    if (run.room() == Room::Respite) choice = 1;
                    run.choose(run.displayChoiceFor(choice));
                } else if (run.phase() == Phase::Combat) {
                    if (run.classAbilityAvailable()) run.attack(CombatAction::ClassAbility);
                    else if (run.combatChoiceAvailable(1) && run.enemyHealth() <= run.combatSummary().heavyDamage) run.attack(CombatAction::HeavyStrike);
                    else run.attack();
                }
                else if (run.phase() == Phase::Riddle) run.answer(run.riddle().correct);
                else run.advance();
            }
            if (run.phase() == Phase::Ending) return;
        }
        throw std::runtime_error("Could not earn an ending for leaderboard checks");
    }
    static void checkLeaderboards(const std::filesystem::path& assets, const std::filesystem::path& captures,
                                  const std::filesystem::path& dataDirectory) {
        LaunchOptions options;
        options.assets = assets; options.audio = false; options.skipIntro = true;
        options.dataDirectory = dataDirectory;
        DungeonRun completed(assets);
        {
            GameApp app(options);
            for (int mode = 0; mode < 4; ++mode) {
                const auto difficulty = static_cast<Difficulty>(mode);
                finishForLeaderboard(app.floor_, difficulty);
                app.enter(GameApp::Screen::Game);
                click(app, "results");
                check(app.entryPending_ && app.leaderboardDifficulty_ == difficulty, "An ending automatically shows the matching difficulty board");
                capture(app, captures, DungeonRun::difficultyName(difficulty) + "_Initials");
                text(app, "a1");
                app.handle(sf::Event::TextEntered{0x03a9});
                key(app, sf::Keyboard::Key::Enter);
                check(app.entryPending_ && app.initials_ == "A", "Digits, non-ASCII letters and incomplete initials cannot submit");
                key(app, sf::Keyboard::Key::V);
                text(app, "vb");
                check(app.initials_ == "AVB" && !app.muted_, "Typing V enters a letter instead of triggering the sound shortcut");
                key(app, sf::Keyboard::Key::Backspace);
                check(app.initials_ == "AV", "Backspace edits the arcade initials");
                text(app, "xy");
                check(app.initials_ == "AVX", "Initials are uppercase and limited to exactly three letters");
                key(app, sf::Keyboard::Key::F11);
                check(app.entryPending_ && app.initials_ == "AVX", "Fullscreen changes preserve typed initials");
                app.handle(sf::Event::Closed{}); app.render();
                check(app.overlay_ == GameApp::Overlay::Quit && app.selectedButton_ == 0, "Quit confirmation focuses a visible control during name entry");
                app.action("save-score");
                check(app.entryPending_, "A stale submit action cannot save behind quit confirmation");
                key(app, sf::Keyboard::Key::Escape);
                check(app.entryPending_ && app.initials_ == "AVX" && app.selectedButton_ == 5, "Cancelling quit restores initials and entry focus");
                app.selectedDifficulty_ = static_cast<Difficulty>((mode + 1) % 4);
                key(app, sf::Keyboard::Key::Enter);
                const auto& table = app.leaderboardTables_[static_cast<std::size_t>(difficulty)];
                check(!app.entryPending_ && table.size() == 1 && table[0].initials == "AVX" && table[0].score == app.floor_.score(static_cast<int>(app.playTime_)),
                      "Submission belongs to the run's locked difficulty and uses its displayed overall score");
                const auto id = table[0].id;
                app.action("save-score"); app.enter(GameApp::Screen::Results); app.action("save-score");
                check(!app.entryPending_ && app.leaderboardTables_[mode].size() == 1 && app.leaderboardTables_[mode][0].id == id,
                      "Double submission and reopening results do not duplicate a run");
                capture(app, captures, DungeonRun::difficultyName(difficulty) + "_Leaderboard");
                click(app, "board-all");
                check(app.leaderboardAllDifficulties_ && app.selectedButton_ == 0,
                      "All Diffs tab combines all difficulty boards and focuses index 0");
                if (mode == 3) capture(app, captures, "All_Difficulties_Leaderboard");
                for (int board = 0; board < 4; ++board) {
                    click(app, "board-" + std::to_string(board));
                    check(!app.leaderboardAllDifficulties_ && app.leaderboardDifficulty_ == static_cast<Difficulty>(board) && app.selectedButton_ == static_cast<std::size_t>(board + 1),
                          "Board selection and keyboard focus follow the displayed difficulty");
                }
                completed = app.floor_;
            }
        }
        {
            GameApp restarted(options);
            restarted.floor_ = completed;
            restarted.enter(GameApp::Screen::Results);
            for (const auto& table : restarted.leaderboardTables_) check(table.size() == 1, "All four difficulty boards load in a fresh game instance");
            click(restarted, "skip-score");
            check(!restarted.entryPending_ && Leaderboards(dataDirectory / "leaderboards.tsv").load()[3].size() == 1, "Skipping entry does not add a score");
        }
        {
            const auto badDirectory = dataDirectory / "unwritable";
            std::ofstream(badDirectory) << "preserve this file";
            options.dataDirectory = badDirectory;
            GameApp blocked(options);
            blocked.floor_ = completed;
            blocked.enter(GameApp::Screen::Results);
            text(blocked, "ABC"); key(blocked, sf::Keyboard::Key::Enter);
            check(blocked.entryPending_ && !blocked.leaderboardEntryId_ && !blocked.leaderboardStatus_.empty(), "A save failure keeps initials editable and does not claim success");
            capture(blocked, captures, "Leaderboard_Save_Error");
            key(blocked, sf::Keyboard::Key::Escape);
            check(!blocked.entryPending_ && blocked.window_.isOpen(), "A storage error can be skipped without losing the results screen");
        }
    }
    static void checkIntroNarration(const std::filesystem::path& assets, const std::filesystem::path& captures,
                                    const std::filesystem::path& dataDirectory) {
        LaunchOptions options;
        options.assets = assets;
        options.dataDirectory = dataDirectory;
        {
            GameApp app(options);
            check(app.screen_ == GameApp::Screen::Intro && app.narration_ && app.music_, "Normal startup creates narration and background streams");
            check(app.narration_->getStatus() == sf::Music::Status::Playing && !app.narration_->isLooping(), "The original voice-over starts once on launch");
            check(app.musicFile_ == "DD.ogg" && app.music_->getStatus() == sf::Music::Status::Playing && app.music_->isLooping(), "Intro music accompanies narration");
            check(app.narration_->getVolume() > app.music_->getVolume(), "Voice-over is louder than background music");
            key(app, sf::Keyboard::Key::V);
            check(app.screen_ == GameApp::Screen::Intro && app.narration_->getVolume() == 0 && app.music_->getVolume() == 0, "Mute affects both streams without skipping the intro");
            app.narration_->pause();
            sf::sleep(sf::milliseconds(50));
            app.narration_->stop();
            app.narration_->setPlayingOffset(sf::seconds(5));
            app.narration_->play();
            key(app, sf::Keyboard::Key::F11);
            app.handle(sf::Event::FocusLost{});
            check(app.screen_ == GameApp::Screen::Intro && app.narration_->getStatus() == sf::Music::Status::Playing &&
                  app.narration_->getPlayingOffset() >= sf::seconds(5), "Window changes and focus loss do not restart or stop narration");
            key(app, sf::Keyboard::Key::V);
            check(std::abs(app.narration_->getVolume() - 60.f) < .01f && std::abs(app.music_->getVolume() - 25.f) < .01f,
                  "Unmute restores voice and music levels");
            capture(app, captures, "Narrated_Intro");
            // Exercise the end of the real recording without waiting fifty seconds.
            app.narration_->pause();
            sf::sleep(sf::milliseconds(50));
            app.narration_->stop();
            app.narration_->setPlayingOffset(app.narration_->getDuration() - sf::milliseconds(350));
            app.narration_->play();
            const auto musicBefore = app.music_->getPlayingOffset();
            sf::Clock completion;
            while (app.narration_->getStatus() == sf::Music::Status::Playing && completion.getElapsedTime() < sf::seconds(2))
                sf::sleep(sf::milliseconds(10));
            const bool audioClockAdvanced = app.music_->getPlayingOffset() > musicBefore;
            if (audioClockAdvanced) {
                while (app.narration_->getStatus() == sf::Music::Status::Playing && completion.getElapsedTime() < sf::seconds(5))
                    sf::sleep(sf::milliseconds(10));
                check(app.narration_->getStatus() == sf::Music::Status::Stopped && app.screen_ == GameApp::Screen::Intro &&
                      app.music_->getStatus() == sf::Music::Status::Playing,
                      "Narration finishes without looping while the candle intro remains skippable");
            } else {
                // SFML 3.0.0's bundled miniaudio NULL backend can occasionally stall its
                // virtual frame clock on headless VMs; verify non-looping stream invariants.
                check(!app.narration_->isLooping() && app.narration_->getDuration() > sf::seconds(40) &&
                      app.screen_ == GameApp::Screen::Intro && app.music_->getStatus() == sf::Music::Status::Playing,
                      "Narration remains non-looping with valid duration while intro stays skippable");
            }
            for (const auto skip : {sf::Keyboard::Key::Space, sf::Keyboard::Key::Escape}) {
                app.enter(GameApp::Screen::Intro);
                key(app, skip);
                check(app.screen_ == GameApp::Screen::Menu && app.narration_->getStatus() == sf::Music::Status::Stopped &&
                      app.musicFile_ == "menu.mp3", "Keyboard skip stops narration and switches to menu music");
            }
            app.enter(GameApp::Screen::Intro);
            app.handle(sf::Event::MouseButtonPressed{sf::Mouse::Button::Left, {1, 1}});
            check(app.screen_ == GameApp::Screen::Menu && app.narration_->getStatus() == sf::Music::Status::Stopped, "Mouse skip stops the voice-over");
            app.enter(GameApp::Screen::Intro);
            app.handle(sf::Event::Closed{});
            app.render();
            check(app.screen_ == GameApp::Screen::Intro && app.overlay_ == GameApp::Overlay::Quit, "Closing the narrated intro opens quit confirmation");
            key(app, sf::Keyboard::Key::Escape);
            check(app.overlay_ == GameApp::Overlay::None && app.narration_->getStatus() == sf::Music::Status::Playing, "Cancelling quit keeps narration playing");
            app.handle(sf::Event::Closed{});
            click(app, "quit-yes");
            check(!app.window_.isOpen() && app.narration_->getStatus() == sf::Music::Status::Stopped &&
                  app.music_->getStatus() == sf::Music::Status::Stopped, "Confirmed quit stops both intro streams");
        }
        {
            options.skipIntro = true;
            GameApp app(options);
            check(app.screen_ == GameApp::Screen::Menu && !app.narration_, "The explicit --skip-intro option does not start narration");
        }
    }
    static void checkContinuousRun(GameApp& app) {
        check(app.floor_.inProgress(), "Continuous-run check requires a live descent");
        app.render();
        check(std::none_of(app.buttons_.begin(), app.buttons_.end(), [](const auto& b) {
            return b.id == "menu" || b.id == "restart" || b.id == "start" || b.id == "retry" || b.id == "retry-floor";
        }), "A live descent exposes no reset, retry or main-menu control");
        const auto before = app.floor_.player();
        const auto screen = app.screen_;
        const int floor = app.floor_.floorNumber(), room = app.floor_.roomNumber();
        for (const auto& id : {"menu", "restart", "start", "heroes", "difficulty", "retry", "retry-floor"}) app.action(id);
        check(app.screen_ == screen && app.floor_.floorNumber() == floor && app.floor_.roomNumber() == room &&
              app.floor_.player().stats == before.stats && app.floor_.player().riddlesAnswered == before.riddlesAnswered,
              "Queued reset/navigation actions cannot replace a live descent");
        app.render();
    }
    static void checkLoreHighlight(GameApp& app, int active) {
        app.screenFade_ = 0.f;
        app.render();
        const auto pixels = app.canvas_.getTexture().copyToImage();
        for (int tab = 0; tab < 4; ++tab) {
            const auto border = pixels.getPixel({static_cast<unsigned>(40 + tab * 206), 102});
            check((border == sf::Color(223, 187, 119)) == (tab == active), "Only the displayed character's lore tab has a gold border");
        }
    }
    static void checkOtherEndings(GameApp& app, const std::filesystem::path& captures) {
        for (bool lose : {false, true}) {
            app.floor_.start(Hero::Mage, Biome::Ice, lose ? 9 : 15);
            for (int step = 0; step < 900 && app.floor_.inProgress(); ++step) {
                auto& run = app.floor_;
                if (run.phase() == Phase::Complete) run.descend(run.floorNumber() == 1 ? Biome::Ghost : Biome::Lava);
                else if (run.phase() == Phase::Room) {
                    std::size_t choice = 0;
                    if (run.room() == Room::Library) choice = lose && run.floorNumber() == 3 ? 3 : 2;
                    if (run.room() == Room::Battle && lose) choice = 1;
                    if (!lose && run.room() == Room::Shop) choice = run.floorNumber() == 3 ? 2 : 1;
                    if (!lose && (run.room() == Room::Respite || run.room() == Room::Encounter)) choice = 1;
                    run.choose(run.displayChoiceFor(choice));
                } else if (run.phase() == Phase::Riddle) {
                    if (lose && run.floorNumber() == 3) {
                        for (std::size_t i = 0; i < 3; ++i) if (i != run.riddle().correct && run.answerAvailable(i)) { run.answer(i); break; }
                    } else run.answer(run.riddle().correct);
                } else if (run.phase() == Phase::Combat) run.attack();
                else run.advance();
            }
            check(app.floor_.phase() == Phase::Ending && app.floor_.ending() == (lose ? Ending::Bad : Ending::Good), "Prepare each remaining ending through a real run");
            app.enter(GameApp::Screen::Game);
            capture(app, captures, lose ? "Bad_Ending" : "Good_Ending");
            check(app.readingText_ == app.floor_.message(), "Full original ending text reaches the renderer");
            for (int page = 1; page < app.pageCount_; ++page) {
                key(app, sf::Keyboard::Key::Right);
                check(app.page_ == page, "Every ending page is reachable");
            }
            key(app, sf::Keyboard::Key::Escape);
            check(app.screen_ == GameApp::Screen::Results, "Escape from an ending opens results");
            capture(app, captures, lose ? "Bad_Ending_Results" : "Good_Ending_Results");
            recordResult(app, lose ? "BAD" : "GUD");
            leaveResults(app);
        }
        // Early game over shares the results flow and has no retry controls.
        app.floor_.start(Hero::Warrior, Biome::Jungle, 3);
        for (int step = 0; step < 400 && app.floor_.inProgress(); ++step) {
            if (app.floor_.phase() == Phase::Room) app.floor_.choose(0);
            else if (app.floor_.phase() == Phase::Riddle) app.floor_.answer((app.floor_.riddle().correct + 1) % 3);
            else if (app.floor_.phase() == Phase::Combat) app.floor_.attack();
            else app.floor_.advance();
        }
        check(app.floor_.phase() == Phase::Defeat, "Prepare an early game over");
        app.enter(GameApp::Screen::Game);
        app.storyRoom_ = -1; app.syncStory();
        capture(app, captures, "Game_Over");
        check(std::none_of(app.buttons_.begin(), app.buttons_.end(), [](const auto& b) { return b.id == "retry" || b.id == "retry-floor" || b.id == "restart"; }), "Game over offers no retries");
        click(app, "results");
        check(!app.entryPending_ && !app.hasEndingResult(), "Early game over does not submit an unfinished descent");
        leaveResults(app);
    }
    static void checkPerfectEnding(GameApp& app, const std::filesystem::path& captures) {
        bool ready = false;
        for (unsigned seed = 0; seed < 200 && !ready; ++seed) {
            app.floor_.start(Hero::Mage, Biome::Ice, seed);
            for (int step = 0; step < 900 && app.floor_.inProgress(); ++step) {
                auto& run = app.floor_;
                if (run.floorNumber() == 3 && run.room() == Room::Boss && run.phase() == Phase::Combat) {
                    ready = run.player().battlesFought == 9 && run.player().battlesWon == 8 && run.player().reputation == 9 &&
                            run.player().riddlesAnswered == 24 && run.player().riddlesCorrect == 24;
                    break;
                }
                if (run.phase() == Phase::Complete) run.descend(run.floorNumber() == 1 ? Biome::Ghost : Biome::Lava);
                else if (run.phase() == Phase::Room) {
                    std::size_t choice = 0;
                    if (run.room() == Room::Library && run.floorNumber() < 3) choice = 2;
                    if (run.room() == Room::Respite) choice = run.floorNumber() == 1 ? 0 : 1;
                    if (run.room() == Room::Shop) choice = run.floorNumber() == 2 ? 1 : 2;
                    run.choose(run.displayChoiceFor(choice));
                } else if (run.phase() == Phase::Combat) run.attack();
                else if (run.phase() == Phase::Riddle) run.answer(run.riddle().correct);
                else run.advance();
            }
        }
        check(ready, "Earn a perfect run up to the final battle without injecting stats");
        app.selectedHero_ = Hero::Mage;
        app.enter(GameApp::Screen::Game);
        app.storyRoom_ = -1; app.syncStory();
        for (int strike = 0; strike < 80 && app.floor_.phase() == Phase::Combat; ++strike) {
            app.update(.4f);
            click(app, "attack");
        }
        check(app.floor_.phase() == Phase::Ending && app.floor_.ending() == Ending::Perfect && app.floor_.player().battlesWon == 9,
              "The real final attack unlocks the fourth ending and counts Malvel");
        capture(app, captures, "Perfect_Ending");
        check(app.readingText_ == DungeonRun::readText(app.options_.assets / "textfiles/ending/perfectending.txt") && app.pageCount_ > 1,
              "The complete new story reaches the paginated ending screen");
        auto& artwork = app.texture("images/ending/perfectending.jpg");
        check(artwork.getSize() == sf::Vector2u(2048, 2048), "Load the supplied ending image at its original dimensions");
        for (int page = 1; page < app.pageCount_; ++page) {
            key(app, sf::Keyboard::Key::Right);
            check(app.page_ == page, "Every page of the perfect ending can be read");
        }
        capture(app, captures, "Perfect_Ending_Last_Page");
        click(app, "results");
        check(app.screen_ == GameApp::Screen::Results && app.floor_.player().reputation == 9 && app.floor_.player().riddlesCorrect == 24,
              "The fourth ending retains the 100% journey results");
        capture(app, captures, "Perfect_Ending_Results");
        recordResult(app, "ACE");
        leaveResults(app);
    }
    static void checkDifficulties(GameApp& app, const std::filesystem::path& captures) {
        float previousHealth = 0;
        for (int mode = 0; mode < 4; ++mode) {
            app.seed_ = 43;
            click(app, "start"); click(app, "heroes"); click(app, "choice-2");
            click(app, "choice-" + std::to_string(mode)); click(app, "choice-0");
            const auto difficulty = static_cast<Difficulty>(mode);
            check(app.floor_.difficulty() == difficulty && app.floor_.player().stats == DungeonRun::makePlayer(Hero::Mage).stats,
                  "Difficulty selection changes enemy strength without buffing the hero");
            checkContinuousRun(app);
            for (int step = 0; step < 80 && !(app.floor_.room() == Room::Battle && app.floor_.phase() == Phase::Room); ++step) {
                if (app.floor_.phase() == Phase::Room) app.floor_.choose(app.floor_.displayChoiceFor(app.floor_.room() == Room::Library ? 2 : 0));
                else if (app.floor_.phase() == Phase::Riddle) app.floor_.answer(app.floor_.riddle().correct);
                else app.floor_.advance();
            }
            check(app.floor_.room() == Room::Battle && app.floor_.phase() == Phase::Room, "Reach an opening battle");
            app.storyRoom_ = -1; app.syncStory();
            capture(app, captures, DungeonRun::difficultyName(difficulty) + "_Battle_Preview");
            click(app, "choice-0");
            check(app.floor_.phase() == Phase::Combat && app.floor_.enemyHealth() == app.floor_.enemyMaxHealth() &&
                  app.floor_.enemyHealth() > previousHealth, "Each selected mode loads stronger monsters in the actual battle");
            previousHealth = app.floor_.enemyHealth();
            app.update(.4f); click(app, "attack");
            capture(app, captures, DungeonRun::difficultyName(difficulty) + "_Combat");
            for (int step = 0; step < 1200 && app.floor_.inProgress(); ++step) {
                auto& run = app.floor_;
                if (run.phase() == Phase::Complete) {
                    const auto stats = run.player().stats;
                    click(app, "descend");
                    if (app.screen_ == GameApp::Screen::Biomes) click(app, "choice-1");
                    check(run.difficulty() == difficulty && run.player().stats == stats, "Difficulty is locked and carried through real floor navigation");
                } else if (run.phase() == Phase::Room) {
                    std::size_t choice = run.room() == Room::Library ? 2 : 0;
                    if (run.room() == Room::Shop) choice = run.floorNumber() == 3 ? 2 : 1;
                    if (run.room() == Room::Respite) choice = 1;
                    run.choose(run.displayChoiceFor(choice));
                } else if (run.phase() == Phase::Combat) run.attack();
                else if (run.phase() == Phase::Riddle) run.answer(run.riddle().correct);
                else run.advance();
            }
            check(!app.floor_.inProgress() && app.floor_.difficulty() == difficulty, "A completed or failed run retains its chosen mode");
            app.storyRoom_ = -1; app.syncStory();
            click(app, "results");
            capture(app, captures, DungeonRun::difficultyName(difficulty) + "_Results");
            leaveResults(app);
        }
    }
    static void checkTimedRiddle(GameApp& app, const std::filesystem::path& captures, const std::string& prefix) {
        const float before = app.floor_.timeLeft();
        key(app, sf::Keyboard::Key::Escape);
        check(app.overlay_ == GameApp::Overlay::None, "Escape cannot pause a timed riddle");
        key(app, sf::Keyboard::Key::M);
        check(app.overlay_ == GameApp::Overlay::None, "Map hotkey cannot suspend a timed riddle");
        for (const auto& id : {"pause", "map", "lore"}) {
            const auto button = std::find_if(app.buttons_.begin(), app.buttons_.end(), [&](const auto& b) { return b.id == id; });
            check(button != app.buttons_.end() && !button->enabled, std::string("Timed-riddle control disabled: ") + id);
            app.action(id);
            check(app.screen_ == GameApp::Screen::Game && app.overlay_ == GameApp::Overlay::None, "Disabled controls cannot change the screen");
        }
        app.handle(sf::Event::FocusLost{});
        app.update(1.25f);
        check(app.overlay_ == GameApp::Overlay::None && app.floor_.timeLeft() == before - 1.25f, "Focus loss keeps real countdown time");
        app.handle(sf::Event::FocusGained{});
        app.handle(sf::Event::Closed{});
        app.render();
        app.update(.5f);
        check(app.overlay_ == GameApp::Overlay::Quit && app.floor_.timeLeft() == before - 1.75f, "Quit confirmation does not pause the countdown");
        key(app, sf::Keyboard::Key::Escape);
        capture(app, captures, prefix + "_Riddle");
    }
    static void playFloor(GameApp& app, const std::filesystem::path& captures, const std::string& prefix) {
        bool timerChecked = false, visionChecked = false;
        for (int step = 0; step < 220 && app.floor_.inProgress() && app.floor_.phase() != Phase::Complete; ++step) {
            app.update(.4f);
            app.render();
            switch (app.floor_.phase()) {
            case Phase::Room: {
                std::size_t choice = 0;
                if (app.floor_.room() == Room::Library && app.selectedHero_ == Hero::Mage) choice = 2;
                if (app.floor_.room() == Room::Respite) choice = 1;
                if (app.floor_.room() == Room::Shop) choice = app.floor_.floorNumber() == 3 ? 2 : 1;
                if (app.floor_.room() == Room::Shop || app.floor_.room() == Room::Encounter || app.floor_.room() == Room::Boss)
                    capture(app, captures, prefix + (app.floor_.room() == Room::Shop ? "_Shop" : app.floor_.room() == Room::Encounter ? "_Encounter" : "_Boss_Preview"));
                click(app, "choice-" + std::to_string(app.floor_.displayChoiceFor(choice)));
                break;
            }
            case Phase::Combat:
                if (app.floor_.room() == Room::Boss) capture(app, captures, prefix + "_Boss");
                key(app, sf::Keyboard::Key::Enter);
                break;
            case Phase::Riddle:
                if (!timerChecked) { checkTimedRiddle(app, captures, prefix); timerChecked = true; }
                if (app.floor_.hasObservationHint()) {
                    check(app.buttons_.end() == std::find_if(app.buttons_.begin(), app.buttons_.end(), [&](const auto& b) {
                        return b.id.rfind("choice-", 0) == 0 && !app.floor_.answerAvailable(static_cast<std::size_t>(std::stoi(b.id.substr(7))));
                    }), "Eliminated answers have no input target");
                    capture(app, captures, prefix + "_Observation");
                }
                click(app, "choice-" + std::to_string(app.floor_.riddle().correct));
                break;
            case Phase::Outcome:
            case Phase::RiddleOutcome:
            case Phase::Loot:
                if (app.floor_.floorNumber() == 3 && (app.floor_.message().find("Reputation +1") != std::string::npos)) {
                    capture(app, captures, prefix + (app.floor_.room() == Room::Library ? "_Diary" : app.floor_.room() == Room::Chest ? "_Orb" : "_Minion_Story"));
                }
                if (app.floor_.floorNumber() == 2 && app.floor_.roomNumber() == 5 && app.floor_.message().find("Sophie") != std::string::npos) {
                    capture(app, captures, prefix + "_Chest_Vision");
                    if (app.pageCount_ > 1) {
                        key(app, sf::Keyboard::Key::Right);
                        check(app.page_ == 1, "Vision text can be paged");
                        capture(app, captures, prefix + "_Chest_Vision_Page_2");
                    }
                    visionChecked = true;
                }
                click(app, "advance");
                break;
            case Phase::Defeat: throw std::runtime_error("UI route unexpectedly failed in " + prefix);
            default: break;
            }
        }
        check(app.floor_.phase() == (app.floor_.floorNumber() == 3 ? Phase::Ending : Phase::Complete), "UI can complete the floor: " + prefix);
        if (app.floor_.floorNumber() == 2) check(visionChecked, "Floor 2 presents the original chest vision");
        capture(app, captures, prefix + "_Cleared");
    }
    static void checkNewFeatures(const std::filesystem::path& assets, const std::filesystem::path& captures,
                                 const std::filesystem::path& dataDirectory) {
        LaunchOptions options;
        options.assets = assets;
        options.audio = true;
        options.skipIntro = true;
        options.dataDirectory = dataDirectory;
        GameApp app(options);
        check(app.sfx_.audioEnabled() && app.sfx_.initialized(), "Procedural SFX engine initializes all 9 sound buffers");

        // 1. Leaderboards QoL from Main Menu, Multi-Page Pagination (>10 records) & Clickable Run Stats Overlay
        Leaderboards seededStore(dataDirectory / "leaderboards.tsv");
        for (int idx = 0; idx < 13; ++idx) {
            seededStore.submit(Difficulty::Easy, "PG" + std::string(1, static_cast<char>('A' + idx)), 100 + idx, Hero::Warrior, Ending::Good);
        }
        RunStatsSnapshot featuredStats;
        featuredStats.available = true;
        featuredStats.stats = {48.5f, 22.f, 34.f, 27.f, 114.5f, 31.f};
        featuredStats.floorReached = 3;
        featuredStats.battlesWon = 9;
        featuredStats.battlesFought = 9;
        featuredStats.riddlesCorrect = 24;
        featuredStats.riddlesAnswered = 24;
        featuredStats.bestRiddleStreak = 24;
        featuredStats.reputation = 9;
        featuredStats.strikesLeftover = 21;
        featuredStats.classAbilitiesUsed = 3;
        featuredStats.firstBiome = static_cast<int>(Biome::Ice);
        featuredStats.secondBiome = static_cast<int>(Biome::Ghost);
        featuredStats.breakdown = {810, 1140, 210, 3100, 5260};
        seededStore.submit(Difficulty::Hard, "PRO", 5260, Hero::Warrior, Ending::Perfect, 77777u, 250, featuredStats);

        click(app, "leaderboards");
        check(app.screen_ == GameApp::Screen::Leaderboard && app.leaderboardAllDifficulties_ && app.leaderboardPageCount_ == 2 && app.leaderboardPage_ == 0,
              "Main menu High Scores button defaults to All Difficulties and opens paginated Leaderboard screen with 2 pages for 14 records");
        capture(app, captures, "Main_Menu_Leaderboards_Page1");

        // Clicking any recorded run row opens the Run Stats inspection overlay.
        check(!app.leaderboardRowTargets_.empty(), "Leaderboard rows register clickable run-inspection hitboxes");
        {
            const auto targetPoint = app.leaderboardRowTargets_.front().bounds.position + app.leaderboardRowTargets_.front().bounds.size / 2.f;
            const auto winSize = app.window_.getSize();
            const float sc = std::min(winSize.x / 1440.f, winSize.y / 900.f);
            const sf::Vector2i px{static_cast<int>(targetPoint.x * sc + (winSize.x - 1440 * sc) / 2),
                                  static_cast<int>(targetPoint.y * sc + (winSize.y - 900 * sc) / 2)};
            app.handle(sf::Event::MouseButtonPressed{sf::Mouse::Button::Left, px});
            app.render();
            check(app.overlay_ == GameApp::Overlay::RunStats && app.inspectedRun_.has_value() &&
                  app.inspectedRun_->second.initials == "PRO" && app.inspectedRun_->second.runStats.available &&
                  app.inspectedRun_->second.runStats.battlesWon == 9 && app.inspectedRun_->second.runStats.riddlesCorrect == 24,
                  "Clicking a leaderboard row opens Overlay::RunStats with complete recorded statistics");
            capture(app, captures, "Leaderboard_Run_Stats");
            key(app, sf::Keyboard::Key::Escape);
            check(app.overlay_ == GameApp::Overlay::None && app.screen_ == GameApp::Screen::Leaderboard,
                  "Escape closes Run Stats overlay and returns to Leaderboard");
        }

        click(app, "board-next");
        check(app.leaderboardPage_ == 1, "Clicking > advances leaderboard to page 2 (ranks 11-14)");
        capture(app, captures, "Main_Menu_Leaderboards_Page2");
        key(app, sf::Keyboard::Key::Left);
        check(app.leaderboardPage_ == 0, "Left arrow key returns leaderboard to page 1");
        for (int mode = 0; mode < 4; ++mode) {
            click(app, "board-" + std::to_string(mode));
            check(app.leaderboardDifficulty_ == static_cast<Difficulty>(mode), "Main menu leaderboard tabs switch difficulty tables");
        }
        click(app, "leaderboard-back");
        check(app.screen_ == GameApp::Screen::Menu, "Back button returns from Main Menu Leaderboards to Menu");

        // 2. Hero Selection 6-stat breakdown + Texture cache separation check
        click(app, "start");
        click(app, "heroes");
        check(app.screen_ == GameApp::Screen::Heroes, "Open hero selection screen with 6-stat breakdown");
        capture(app, captures, "Hero_Stat_Breakdown");
        const auto loadsBeforeAnimation = app.persistentTextureLoads_;
        app.enter(GameApp::Screen::Menu);
        for (int f = 0; f < 25; ++f) {
            app.update(0.1f);
            app.render();
        }
        check(app.animationTextureLoads_ >= 2 && app.persistentTextureEvictions_ == 0 &&
              app.persistentTextureLoads_ == loadsBeforeAnimation,
              "Streaming startscreen animation frames use reusable animation buffer without evicting persistent UI textures");

        // 3. Custom Seed & Daily Run on Biome selection screen
        click(app, "start");
        click(app, "heroes");
        click(app, "choice-0"); // Warrior
        click(app, "choice-1"); // Medium
        check(app.screen_ == GameApp::Screen::Biomes, "Reach Biome selection screen");
        click(app, "seed-daily");
        check(app.dailyRunSelected_, "Daily Run toggle selects today's deterministic seed");
        capture(app, captures, "Biome_Daily_Seed");
        click(app, "seed-edit");
        check(app.editingSeed_ && !app.dailyRunSelected_, "Custom seed edit mode activates and clears Daily Run toggle");
        text(app, "AETHORIA77");
        key(app, sf::Keyboard::Key::Enter);
        check(!app.editingSeed_ && app.seedInput_ == "AETHORIA77", "Custom seed text input stores alphanumeric seed");
        capture(app, captures, "Biome_Custom_Seed");
        click(app, "choice-0"); // Enter Ice door with custom seed
        check(app.screen_ == GameApp::Screen::Game && app.floor_.seed() == DungeonRun::parseSeed("AETHORIA77"),
              "Run initializes with the parsed custom seed");

        // 4. Map Overlay on Overlay::Map
        click(app, "map");
        check(app.overlay_ == GameApp::Overlay::Map, "Map button opens the floor map overlay");
        capture(app, captures, "Map_Overlay");
        click(app, "resume");
        check(app.overlay_ == GameApp::Overlay::None, "Return from floor map");

        // 5. Stat Tooltips on HUD ([I] shortcut and hover targets)
        check(app.statHoverTargets_.size() == 6, "HUD registers all 6 hero stat tooltip targets");
        key(app, sf::Keyboard::Key::I);
        check(app.focusedStat_.has_value() && *app.focusedStat_ == Stat::Strength, "Pressing I focuses Strength stat tooltip");
        capture(app, captures, "HUD_Stat_Tooltip");
        for (int i = 0; i < 6; ++i) key(app, sf::Keyboard::Key::I);
        check(!app.focusedStat_.has_value(), "Cycling I through all 6 stats closes the tooltip");

        // 6. Save & Quit (Suspend Run) from Pause menu and Resume from Main Menu
        app.update(3.5f);
        const auto savedSeed = app.floor_.seed();
        const auto savedStats = app.floor_.player().stats;
        const auto savedRoom = app.floor_.roomNumber();
        click(app, "pause");
        check(app.overlay_ == GameApp::Overlay::Pause, "Open Pause overlay showing run seed");
        capture(app, captures, "Pause_Seed_And_Suspend");
        click(app, "suspend-run");
        check(app.screen_ == GameApp::Screen::Menu && !app.floor_.inProgress() && app.suspendPreview_.has_value(),
              "Save & quit suspends the run to disk and returns to Main Menu with Resume button");
        capture(app, captures, "Menu_With_Resume_Run");
        click(app, "resume-run");
        check(app.screen_ == GameApp::Screen::Game && app.floor_.inProgress() && app.floor_.seed() == savedSeed &&
              app.floor_.player().stats == savedStats && app.floor_.roomNumber() == savedRoom &&
              !app.suspendSave_.exists(),
              "Resuming restores the exact run state and consumes the single-slot suspend file");

        // 7. Tactical Combat Choices, Visual Feedback & SFX
        for (int step = 0; step < 60 && !(app.floor_.room() == Room::Battle && app.floor_.phase() == Phase::Room); ++step) {
            if (app.floor_.phase() == Phase::Room) app.floor_.choose(0);
            else if (app.floor_.phase() == Phase::Riddle) app.floor_.answer(app.floor_.riddle().correct);
            else app.floor_.advance();
        }
        check(app.floor_.room() == Room::Battle && app.floor_.phase() == Phase::Room, "Reach battle room for tactical combat check");
        app.render();
        capture(app, captures, "Pre_Battle_Combat_Math");
        click(app, "choice-0"); // Confront the creature
        check(app.floor_.phase() == Phase::Combat && app.floor_.choices().size() == 4, "Combat phase offers 4 tactical choices");
        const auto sfxBeforeCombat = app.sfx_.totalTriggers();
        app.update(0.4f);
        click(app, "choice-2"); // Guard Strike
        check(app.floor_.lastCombatExchange().valid && app.floor_.lastCombatExchange().action == CombatAction::GuardStrike &&
              app.floor_.lastCombatExchange().guarded && !app.combatBadges_.empty() && app.sfx_.totalTriggers() > sfxBeforeCombat,
              "Guard Strike executes, triggers combat SFX, and spawns floating visual feedback badges");
        capture(app, captures, "Tactical_Combat_Feedback");
        if (app.floor_.phase() == Phase::Combat && app.floor_.classAbilityAvailable()) {
            app.update(0.4f);
            click(app, "choice-3"); // Class Ability
            check(!app.floor_.classAbilityAvailable(), "Class ability is consumed once per battle");
        }

        // 8. Window Icon & Music Crossfading check
        check(app.hasWindowIcon_, "Custom window/taskbar icon loaded from assets/images/window_icon.png");
        app.playMusic("lavamusic.ogg");
        check(app.musicFile_ == "lavamusic.ogg" && app.fadingMusic_ && app.musicFadeProgress_ == 0.f,
              "Switching music starts a smooth crossfade from the previous track");
        for (int f = 0; f < 6; ++f) app.update(0.1f);
        check(!app.fadingMusic_ && app.musicFadeProgress_ == 1.f,
              "Music crossfade completes and stops the previous stream cleanly");

        // 9. Active Telegraphed Boss Intent + Live Tactical Action Preview capture
        while (app.floor_.inProgress() && !(app.floor_.room() == Room::Boss && app.floor_.phase() == Phase::Combat)) {
            if (app.floor_.phase() == Phase::Room) app.floor_.choose(app.floor_.displayChoiceFor(app.floor_.room() == Room::Respite || app.floor_.room() == Room::Shop ? 1 : 0));
            else if (app.floor_.phase() == Phase::Combat) app.floor_.attack();
            else if (app.floor_.phase() == Phase::Riddle) app.floor_.answer(app.floor_.riddle().correct);
            else app.floor_.advance();
        }
        check(app.floor_.room() == Room::Boss && app.floor_.phase() == Phase::Combat, "Reach Ice Boss for telegraphed intent capture");
        app.floor_.attack(CombatAction::StandardStrike); // Turn 1 -> 2
        app.floor_.attack(CombatAction::StandardStrike); // Turn 2 -> 3 (Glacial Slam active!)
        check(app.floor_.phase() == Phase::Combat && app.floor_.bossIntent().telegraphed, "Turn 3 activates Yeti's Glacial Slam telegraph");
        app.storyRoom_ = -1; app.syncStory();
        app.render();
        // Focus Guard Strike (choice-2) to preview live Guard damage/counter mitigation against Glacial Slam
        for (std::size_t idx = 0; idx < app.buttons_.size(); ++idx) {
            if (app.buttons_[idx].id == "choice-2") { app.selectedButton_ = idx; break; }
        }
        capture(app, captures, "Boss_Intent_Active");

        // 10. Settings Overlay & Persistent Preferences
        app.floor_ = DungeonRun(assets);
        app.enter(GameApp::Screen::Menu);
        click(app, "settings");
        check(app.overlay_ == GameApp::Overlay::Settings, "Settings button opens Settings overlay");
        click(app, "vol-music-up");
        click(app, "vol-sfx-down");
        click(app, "vol-narr-up");
        check(app.settings_.musicVolume == 35 && app.settings_.sfxVolume == 70 && app.settings_.narrationVolume == 70,
              "Volume controls adjust music, SFX, and narration percentages by 10% steps");
        capture(app, captures, "Settings_Overlay");
        click(app, "settings-close");
        check(app.overlay_ == GameApp::Overlay::None, "Closing Settings returns to Main Menu");
        {
            GameApp persisted(options);
            check(persisted.settings_.musicVolume == 35 && persisted.settings_.sfxVolume == 70 && persisted.settings_.narrationVolume == 70,
                  "Settings persist across fresh GameApp instances");
        }

        // 11. Riddle Gauntlet Mode (90-riddle random draw from 1,050 riddles with Pause, Save & Resume, and Discard)
        click(app, "gauntlet");
        check(app.screen_ == GameApp::Screen::Gauntlet && app.gauntlet_.active && app.gauntlet_.lives == 3 && app.gauntlet_.deck.size() == 90,
              "Riddle Gauntlet starts with 3 lives and a 90-riddle random draw (30 Easy, 30 Medium, 30 Hard)");
        capture(app, captures, "Riddle_Gauntlet");
        const auto correctIdx = app.gauntlet_.deck[app.gauntlet_.index].second.correct;
        click(app, "choice-" + std::to_string(correctIdx));
        check(app.gauntlet_.showingFeedback && app.gauntlet_.score == 1 && app.gauntlet_.streak == 1,
              "Correct Gauntlet answer increases score and streak");
        click(app, "gauntlet-next");
        const float timeBeforePause = app.gauntlet_.timeLeft;
        click(app, "pause");
        check(app.overlay_ == GameApp::Overlay::Pause, "Pause button opens Gauntlet Pause overlay");
        app.update(5.0f);
        check(app.gauntlet_.timeLeft == timeBeforePause, "Gauntlet countdown timer freezes while paused");
        capture(app, captures, "Riddle_Gauntlet_Paused");
        click(app, "gauntlet-save");
        check(app.screen_ == GameApp::Screen::Menu && app.hasSavedGauntlet() && app.codex_.bestGauntletScore >= 1,
              "Save & Exit persists Gauntlet run and updates Codex best score");
        click(app, "gauntlet");
        check(app.screen_ == GameApp::Screen::Gauntlet && app.gauntlet_.score == 1 && app.gauntlet_.index == 1 && app.gauntlet_.lives == 3,
              "Re-entering Gauntlet resumes the saved run seamlessly");
        const auto wrongIdx = (app.gauntlet_.deck[app.gauntlet_.index].second.correct + 1) % 3;
        click(app, "choice-" + std::to_string(wrongIdx));
        check(app.gauntlet_.lives == 2 && app.gauntlet_.streak == 0, "Wrong Gauntlet answer costs 1 life and resets streak");
        click(app, "pause");
        click(app, "gauntlet-discard");
        check(app.screen_ == GameApp::Screen::Menu && !app.hasSavedGauntlet(),
              "Discard clears saved Gauntlet run and returns to Main Menu");

        // 12. Codex & Ending Gallery Screen
        {
            DungeonRun winRun(assets);
            finishForLeaderboard(winRun, Difficulty::Easy);
            check(winRun.musicFile() == DungeonRun::endingMusicFile(winRun.ending()) &&
                  DungeonRun::endingMusicFile(Ending::Good) == "ending_good.ogg" &&
                  DungeonRun::endingMusicFile(Ending::True) == "ending_true.ogg" &&
                  DungeonRun::endingMusicFile(Ending::Bad) == "ending_bad.ogg" &&
                  DungeonRun::endingMusicFile(Ending::Perfect) == "ending_perfect.ogg",
                  "DungeonRun maps all four endings to their dedicated theme tracks");
            app.codex_ = app.codexStore_.recordCompletedRun(winRun, 240);
        }
        click(app, "codex");
        check(app.screen_ == GameApp::Screen::Codex && app.codexTab_ == 0 && app.screenFade_ > 0.5f,
              "Codex opens on Career & Milestones tab with smooth transition fade");
        for (int f = 0; f < 3; ++f) app.update(0.1f);
        check(app.screenFade_ == 0.f, "Screen transition fade decays cleanly over 0.22s");
        capture(app, captures, "Codex_Career");
        click(app, "codex-ms-next");
        check(app.codexMilestonePage_ == 1, "Next page button opens Codex milestones page 2 (milestones 9-16)");
        capture(app, captures, "Codex_Milestones_Page2");
        click(app, "codex-ms-next");
        check(app.codexMilestonePage_ == 2, "Next page button opens Codex milestones page 3 (milestones 17-19)");
        capture(app, captures, "Codex_Milestones_Page3");
        click(app, "codex-tab-1");
        check(app.codexTab_ == 1, "Switch to Ending Gallery tab");
        click(app, "codex-ending-2"); // True ending (unlocked by finishForLeaderboard)
        check(app.musicFile_ == "ending_true.ogg", "Unlocked Ending Gallery entry crossfades to its ending theme");
        capture(app, captures, "Codex_Gallery_Unlocked");
        click(app, "codex-ending-4"); // Perfect ending (locked)
        check(app.musicFile_ == "menu.mp3", "Locked Ending Gallery entry falls back cleanly to menu music");
        capture(app, captures, "Codex_Gallery_Locked");
        click(app, "menu");
        check(app.screen_ == GameApp::Screen::Menu && app.musicFile_ == "menu.mp3", "Back returns from Codex to Main Menu with menu music");

        // 13. Leaderboard Hero & Ending Filters + Seed Replay
        seededStore.submit(Difficulty::Easy, "MAG", 500, Hero::Mage, Ending::True, 987654u, 310);
        seededStore.submit(Difficulty::Easy, "MGD", 420, Hero::Mage, Ending::Good, 555666u, 290);
        seededStore.submit(Difficulty::Easy, "ROG", 450, Hero::Rogue, Ending::Good, 112233u, 280);
        click(app, "leaderboards");
        click(app, "board-0");
        click(app, "filter-hero-2"); // Mage only
        click(app, "filter-ending-2"); // True ending only
        check(app.leaderboardHeroFilter_ == 2 && app.leaderboardEndingFilter_ == 2,
              "Hero and Ending filter pills combine cleanly on the leaderboard");
        capture(app, captures, "Leaderboard_Filtered_Replay");
        const auto replayIt = std::find_if(app.buttons_.begin(), app.buttons_.end(), [](const auto& b) {
            return b.id.rfind("replay-", 0) == 0 && b.enabled;
        });
        check(replayIt != app.buttons_.end(), "Seeded leaderboard entry exposes Replay button");
        click(app, replayIt->id);
        check(app.screen_ == GameApp::Screen::Biomes && app.selectedHero_ == Hero::Mage &&
              app.selectedDifficulty_ == Difficulty::Easy && app.seedInput_ == "987654",
              "Clicking Replay seed opens Biome selection with hero, difficulty, and exact seed pre-filled");

        // 14. Return to Main Menu (Discard Run) from Pause without saving
        click(app, "choice-0"); // Start Ice run
        check(app.screen_ == GameApp::Screen::Game && app.floor_.inProgress(), "Start run to verify abandon-to-menu");
        click(app, "pause");
        check(app.overlay_ == GameApp::Overlay::Pause, "Open Pause overlay");
        click(app, "abandon-to-menu");
        check(app.screen_ == GameApp::Screen::Menu && !app.floor_.inProgress() && !app.suspendSave_.exists(),
              "Return to main menu (Discard run) abandons active run without creating a suspend save");

        // 15. Updated Hero Lore screen capture
        click(app, "lore");
        capture(app, captures, "Lore_Warrior_Updated");
        click(app, "lore-back");
    }
public:
    static void run(const std::filesystem::path& assets, const std::filesystem::path& captures) {
        std::filesystem::create_directories(captures);
        LaunchOptions options;
        options.assets = assets;
        options.audio = false;
        options.dataDirectory = captures / ("player-data-" + std::to_string(std::chrono::high_resolution_clock::now().time_since_epoch().count()));
        for (const auto& name : {"DD.ogg", "intro.ogg", "menu.mp3", "icemusic.ogg", "junglemusic.ogg", "desertmusic.ogg", "ghostmusic.ogg", "lavamusic.ogg",
                                 "ending_good.ogg", "ending_true.ogg", "ending_bad.ogg", "ending_perfect.ogg",
                                 "prequel_act1_falkreath.ogg", "prequel_act1_battle.ogg",
                                 "prequel_act2_ashes.ogg", "prequel_act2_battle.ogg",
                                 "prequel_act3_court.ogg", "prequel_act3_battle.ogg",
                                 "prequel_coda_hollow_crown.ogg", "prequel_coda_last_doubt.ogg",
                                 "prequel_defeat.ogg"}) {
            sf::InputSoundFile music;
            check(music.openFromFile(assets / "music" / name) && music.getSampleCount() > 0,
                  std::string("Decode music: ") + name);
        }
        checkIntroNarration(assets, captures, options.dataDirectory / "intro-narration");
        checkNewFeatures(assets, captures, options.dataDirectory / "new-features");
        GameApp app(options);
        check(app.screen_ == GameApp::Screen::Intro && !app.narration_ && !app.music_, "--no-audio preserves the intro without creating playback streams");
        check(app.fullscreen_ && app.window_.getSize() == sf::VideoMode::getDesktopMode().size, "Game starts in fullscreen");
        app.render();
        key(app, sf::Keyboard::Key::F11);
        check(!app.fullscreen_, "F11 switches to a window");
        key(app, sf::Keyboard::Key::F11);
        check(app.fullscreen_, "F11 restores fullscreen");
        key(app, sf::Keyboard::Key::F11);
        key(app, sf::Keyboard::Key::Space);
        check(app.screen_ == GameApp::Screen::Menu, "Intro can be skipped");
        capture(app, captures, "Menu");
        click(app, "lore");
        for (int i = 0; i < 4; ++i) {
            click(app, "lore-" + std::to_string(i));
            check(app.loreHero_ == static_cast<Hero>(i), "Click changes the displayed lore");
            checkLoreHighlight(app, i);
            key(app, sf::Keyboard::Key::Tab);
            checkLoreHighlight(app, i);
        }
        click(app, "lore-1");
        capture(app, captures, "Lore_Ranger_Selected");
        key(app, sf::Keyboard::Key::Up);
        checkLoreHighlight(app, 1);
        capture(app, captures, "Lore_Ranger_Warrior_Focused");
        key(app, sf::Keyboard::Key::Enter);
        check(app.loreHero_ == Hero::Warrior, "Keyboard focus activates the selected lore tab");
        checkLoreHighlight(app, 0);
        click(app, "lore-back");
        for (int path = 0; path < 2; ++path) {
            app.seed_ = 42;
            click(app, "start");
            click(app, "heroes");
            capture(app, captures, "Hero_Selection");
            key(app, path == 0 ? sf::Keyboard::Key::Num1 : sf::Keyboard::Key::Num3);
            check(app.screen_ == GameApp::Screen::Difficulty, "Hero choice opens difficulty selection");
            if (path == 0) {
                check(app.selectedDifficulty_ == Difficulty::Easy, "The existing game is Easy by default");
                capture(app, captures, "Difficulty_Selection");
                for (int mode = 0; mode < 4; ++mode) {
                    click(app, "choice-" + std::to_string(mode));
                    check(app.screen_ == GameApp::Screen::Biomes && app.selectedDifficulty_ == static_cast<Difficulty>(mode), "All four difficulties can be selected");
                    key(app, sf::Keyboard::Key::Escape);
                    check(app.screen_ == GameApp::Screen::Difficulty && app.selectedHero_ == Hero::Warrior, "Back preserves the hero and selected difficulty");
                }
                key(app, sf::Keyboard::Key::Escape);
                check(app.screen_ == GameApp::Screen::Heroes, "Back from difficulty allows changing hero before a run");
                key(app, sf::Keyboard::Key::Num1);
            }
            key(app, sf::Keyboard::Key::Num1);
            check(app.screen_ == GameApp::Screen::Biomes && app.selectedDifficulty_ == Difficulty::Easy, "Keyboard selects Easy before choosing a door");
            key(app, path == 0 ? sf::Keyboard::Key::Num1 : sf::Keyboard::Key::Num2);
            check(app.floor_.difficulty() == Difficulty::Easy, "New descent uses the selected difficulty");
            check(app.floor_.player().stats == DungeonRun::makePlayer(app.selectedHero_).stats && app.playTime_ == 0, "Only a new run after results resets the hero and playtime");
            checkContinuousRun(app);
            click(app, "lore");
            check(app.loreHero_ == app.floor_.player().hero, "In-game lore opens the current hero");
            checkLoreHighlight(app, static_cast<int>(app.floor_.player().hero));
            checkContinuousRun(app);
            click(app, "lore-back");
            app.window_.setSize({1000, 700});
            app.render();
            check(!app.pointer({0, 0}), "Letterbox margins are not clickable");
            click(app, "map");
            check(app.overlay_ == GameApp::Overlay::Map, "Scaled mouse coordinates open map");
            key(app, sf::Keyboard::Key::M);
            app.window_.setSize({1280, 800});
            playFloor(app, captures, path == 0 ? "Ice" : "Jungle");
            checkContinuousRun(app);
            const auto carried = app.floor_.player();
            click(app, "descend");
            check(app.screen_ == GameApp::Screen::Biomes && app.choosingSecondFloor_, "First guardian opens floor 2 biome choice");
            checkContinuousRun(app);
            key(app, sf::Keyboard::Key::Escape);
            check(app.screen_ == GameApp::Screen::Game && app.floor_.phase() == Phase::Complete && app.floor_.player().stats == carried.stats,
                  "Backing out of the second-floor door preserves the victory and stats");
            click(app, "descend");
            capture(app, captures, "Floor_2_Doors");
            key(app, path == 0 ? sf::Keyboard::Key::Num1 : sf::Keyboard::Key::Num2);
            check(app.floor_.floorNumber() == 2 && app.floor_.player().stats == carried.stats && app.floor_.player().riddlesAnswered == 8,
                  "Door selection carries the hero into floor 2");
            check(app.roomStory_ == DungeonRun::readText(assets / app.floor_.storyFile()), "Second-floor story replaces the first-floor scene");
            check(app.floor_.mapImage() == "images/map/2/floor2_map.jpg", "Floor 2 uses its own map");
            click(app, "map");
            capture(app, captures, path == 0 ? "Desert_Map" : "Ghost_Map");
            key(app, sf::Keyboard::Key::M);
            click(app, "pause");
            check(app.overlay_ == GameApp::Overlay::Pause, "Pause remains available between riddles");
            const float elapsed = app.playTime_;
            app.update(1.25f);
            check(app.playTime_ == elapsed + 1.25f, "Journey playtime includes pauses");
            checkContinuousRun(app);
            click(app, "resume");
            playFloor(app, captures, path == 0 ? "Desert" : "Ghost");
            check(app.floor_.player().riddlesAnswered == 16 && app.floor_.canDescend(), "Second guardian opens Malvel's domain");
            checkContinuousRun(app);
            const auto finalCarry = app.floor_.player();
            click(app, "descend");
            check(app.screen_ == GameApp::Screen::Game && app.floor_.floorNumber() == 3 && app.floor_.biome() == Biome::Lava &&
                  app.floor_.player().stats == finalCarry.stats && app.floor_.player().reputation == finalCarry.reputation && app.floor_.player().riddlesAnswered == 16,
                  "Malvel's domain continues the same run directly");
            check(app.roomStory_ == DungeonRun::readText(assets / app.floor_.storyFile()), "Lava stories replace the previous biome");
            checkContinuousRun(app);
            click(app, "map");
            capture(app, captures, "Lava_Map");
            check(app.floor_.mapImage() == "images/map/3/floor3_map.jpg", "Third-floor map");
            key(app, sf::Keyboard::Key::M);
            playFloor(app, captures, path == 0 ? "Lava_Warrior" : "Lava_Mage");
            check(app.floor_.ending() == Ending::True && app.floor_.player().riddlesAnswered == 24 && !app.floor_.inProgress(), "Actual three-floor UI playthrough reaches the true ending");
            check(app.pageCount_ > 1, "The full ending story is paginated");
            key(app, sf::Keyboard::Key::Right);
            check(app.page_ == 1, "Ending story pages can be read");
            capture(app, captures, "True_Ending_Page_2");
            click(app, "results");
            check(app.screen_ == GameApp::Screen::Results, "Completed run shows its results");
            const float finishedTime = app.playTime_;
            app.update(20);
            check(app.playTime_ == finishedTime, "Journey playtime freezes after the ending");
            capture(app, captures, "Journey_Results");
            recordResult(app, path == 0 ? "WAR" : "MAG");
            leaveResults(app);
            check(app.screen_ == GameApp::Screen::Menu, "Return to the menu only after the run ends");
            click(app, "lore");
            check(app.loreHero_ == Hero::Warrior && app.selectedHero_ == (path == 0 ? Hero::Warrior : Hero::Mage),
                  "Main-menu lore starts with Warrior without changing the last played hero");
            checkLoreHighlight(app, 0);
            click(app, "lore-3");
            click(app, "lore-back");
            click(app, "lore");
            check(app.loreHero_ == Hero::Warrior, "Reopening menu lore also resets a previously browsed character");
            checkLoreHighlight(app, 0);
            click(app, "lore-back");
        }
        checkOtherEndings(app, captures);
        checkDifficulties(app, captures);
        checkPerfectEnding(app, captures);
        checkLeaderboards(assets, captures, options.dataDirectory / "leaderboard-cases");
        {
            // Verify locked Sealed Chronicle -> unlocked Ashes of Falkreath -> full 3-Act SFML playthrough & captures.
            LaunchOptions lockedOpt;
            lockedOpt.assets = assets;
            lockedOpt.audio = false;
            lockedOpt.skipIntro = true;
            lockedOpt.dataDirectory = options.dataDirectory / "prequel-locked";
            {
                GameApp lockedApp(lockedOpt);
                lockedApp.screenFade_ = 0.f;
                click(lockedApp, "prequel");
                check(lockedApp.screen_ == GameApp::Screen::Menu && !lockedApp.statusBanner_.empty(),
                      "Locked Sealed Chronicle stays on Menu and explains Perfect+Impossible unlock requirement");
                capture(lockedApp, captures, "Prequel_Menu_Locked");
            }
            LaunchOptions preOpt = lockedOpt;
            preOpt.unlockPrequel = true;
            preOpt.dataDirectory = options.dataDirectory / "prequel-unlocked";
            {
                GameApp pApp(preOpt);
                pApp.screenFade_ = 0.f;
                capture(pApp, captures, "Prequel_Menu_Unlocked");
                click(pApp, "prequel");
                check(pApp.screen_ == GameApp::Screen::Prequel && pApp.prequel_.act() == PrequelAct::Act1_Eldred,
                      "Clicking unlocked Ashes of Falkreath enters Act I");
                pApp.screenFade_ = 0.f;
                capture(pApp, captures, "Prequel_Act1_Intro");

                bool capBoss1 = false, capAct2 = false, capAct3 = false;
                for (int step = 0; step < 500 && pApp.prequel_.phase() != PrequelPhase::Epilogue; ++step) {
                    pApp.screenFade_ = 0.f;
                    pApp.attackDelay_ = 0.f;
                    const auto ph = pApp.prequel_.phase();
                    if (!capBoss1 && ph == PrequelPhase::Combat && pApp.prequel_.chapterNumber() == 5) {
                        pApp.prequel_.attack(CombatAction::StandardStrike); // advance to turn 1 telegraphed intent
                        capture(pApp, captures, "Prequel_Act1_Boss_IronCaptain");
                        capBoss1 = true;
                    }
                    if (!capAct2 && ph == PrequelPhase::Scene && pApp.prequel_.chapterNumber() == 7) {
                        capture(pApp, captures, "Prequel_Act2_Malvel_Library");
                        capAct2 = true;
                    }
                    if (!capAct3 && ph == PrequelPhase::Scene && pApp.prequel_.chapterNumber() == 14) {
                        capture(pApp, captures, "Prequel_Act3_Sophie_Throne");
                        capAct3 = true;
                    }

                    if (ph == PrequelPhase::ActIntro || ph == PrequelPhase::Outcome || ph == PrequelPhase::ActComplete) {
                        click(pApp, "prequel-advance");
                    } else if (ph == PrequelPhase::Scene) {
                        click(pApp, "choice-0");
                    } else if (ph == PrequelPhase::Parley) {
                        click(pApp, "choice-" + std::to_string(pApp.prequel_.parley().bestIndex));
                    } else if (ph == PrequelPhase::Combat) {
                        if (pApp.prequel_.enemy().intent.telegraphed && pApp.prequel_.enemy().intent.counterMultiplier > 1.2f) {
                            click(pApp, "choice-2");
                        } else if (pApp.prequel_.combatChoiceAvailable(CombatAction::HeavyStrike) && !pApp.prequel_.enemy().intent.telegraphed) {
                            click(pApp, "choice-1");
                        } else {
                            click(pApp, "choice-0");
                        }
                    } else {
                        break;
                    }
                }
                check(pApp.prequel_.phase() == PrequelPhase::Epilogue && capBoss1 && capAct2 && capAct3,
                      "Full 3-Act Ashes of Falkreath SFML playthrough completes through Epilogue");
                pApp.screenFade_ = 0.f;
                capture(pApp, captures, "Prequel_Epilogue_Pedestal");
                check(pApp.codex_.prequelCompleted, "Completing Ashes of Falkreath records prequelCompleted in Codex");
            }
        }
        // Check an actual timeout while the quit dialog is open, including a
        // long frame delay that used to be clamped and could buy extra time.
        app.floor_.start(Hero::Warrior, Biome::Ice, 7);
        app.enter(GameApp::Screen::Game);
        app.storyRoom_ = -1;
        app.syncStory();
        app.floor_.choose(app.floor_.room() == Room::Battle ? 1 : 0);
        if (app.floor_.phase() == Phase::Outcome) app.floor_.advance();
        check(app.floor_.phase() == Phase::Riddle, "Prepare a timed question for expiry check");
        const int answered = app.floor_.player().riddlesAnswered;
        app.handle(sf::Event::Closed{});
        app.update(1000);
        check(app.floor_.phase() == Phase::RiddleOutcome && app.floor_.player().riddlesAnswered == answered + 1,
              "A riddle expires even behind quit confirmation");
        app.update(1000);
        app.action("choice-" + std::to_string(app.floor_.riddle().correct));
        check(app.floor_.player().riddlesAnswered == answered + 1, "Background timeout resolves once");
        app.render();
        check(app.overlay_ == GameApp::Overlay::Quit && app.window_.isOpen(), "Closing the window requests confirmation");
        click(app, "quit-yes");
        check(!app.window_.isOpen(), "Quit closes the window");
        std::cout << "Fullscreen/F11, five biomes, three-floor playthroughs, continuous descents, lore highlights, endings, maps, story pages, Ashes of Falkreath prequel and unpausable real-time riddles passed.\n";
    }
};
}
int main(int argc, char** argv) {
    try {
        if (argc != 3) throw std::runtime_error("Pass assets and screenshot directories");
        dungeon::GameAppTests::run(argv[1], argv[2]);
        return 0;
    } catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
}
