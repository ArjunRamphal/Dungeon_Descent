#include "Leaderboards.h"
#include <algorithm>
#include <chrono>
#include <fstream>
#include <future>
#include <iostream>
#include <iterator>
#include <stdexcept>

using namespace dungeon;
namespace {
void check(bool value, const char* message) { if (!value) throw std::runtime_error(message); }
template<class F> void rejects(F function, const char* message) {
    bool rejected = false;
    try { function(); } catch (const std::exception&) { rejected = true; }
    check(rejected, message);
}
std::string bytes(const std::filesystem::path& path) {
    std::ifstream input(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>()};
}
void write(const std::filesystem::path& path, const std::string& data) {
    std::filesystem::create_directories(path.parent_path());
    std::ofstream out(path, std::ios::binary); out << data;
}
struct Temporary {
    std::filesystem::path root = std::filesystem::temp_directory_path() /
        ("DungeonDescent-scores-" + std::to_string(std::chrono::high_resolution_clock::now().time_since_epoch().count()));
    ~Temporary() { std::error_code ignored; std::filesystem::remove_all(root, ignored); }
};
}
int main() {
    try {
        Temporary temp;
        const auto file = temp.root / std::filesystem::u8path("r\xc3\xa9sum\xc3\xa9/\xe9\x9b\xaa/leaderboards.tsv");
        Leaderboards store(file);
        for (const auto& board : store.load()) check(board.empty(), "A new profile has four empty boards");
        for (int mode = 0; mode < 4; ++mode) {
            const auto ending = static_cast<Ending>(mode + 1);
            const auto result = store.submit(static_cast<Difficulty>(mode), "aBc", 100 + mode, static_cast<Hero>(mode), ending);
            check(result.rank == 1 && result.tables[mode][0].initials == "ABC", "Each difficulty accepts three letters and normalises case");
        }
        const auto reloaded = Leaderboards(file).load();
        for (int mode = 0; mode < 4; ++mode)
            check(reloaded[mode].size() == 1 && reloaded[mode][0].score == 100 + mode &&
                  reloaded[mode][0].ending == static_cast<Ending>(mode + 1), "All four endings and difficulty boards survive a fresh store instance");
        const auto original = bytes(file);
        for (const auto& name : {"", "AB", "ABCD", "A1B", "A B", "\xc3\xa9" "AB"})
            rejects([&] { store.submit(Difficulty::Easy, name, 99, Hero::Warrior, Ending::Good); }, "Reject invalid initials");
        rejects([&] { store.submit(Difficulty::Easy, "ABC", -1, Hero::Warrior, Ending::Good); }, "Reject negative scores");
        rejects([&] { store.submit(Difficulty::Easy, "ABC", 99, Hero::Warrior, Ending::None); }, "An unfinished run cannot enter a board");
        rejects([&] { store.submit(static_cast<Difficulty>(4), "ABC", 99, Hero::Warrior, Ending::Good); }, "Reject unknown difficulty");
        check(bytes(file) == original, "Rejected submissions leave existing scores intact");

        Leaderboards ranked(temp.root / "ranking/leaderboards.tsv");
        std::uint64_t firstTie = 0;
        for (int score = 0; score < 20; ++score) {
            const auto result = ranked.submit(Difficulty::Easy, "AAA", score, Hero::Mage, Ending::True);
            if (score == 19) firstTie = result.id;
        }
        auto tables = ranked.load();
        check(tables[0].size() == 20 && tables[0].front().score == 19 && tables[0].back().score == 0, "All submitted scores are retained in descending rank order");
        const auto tied = ranked.submit(Difficulty::Easy, "AAA", 19, Hero::Rogue, Ending::Perfect);
        check(tied.rank == 2 && tied.tables[0][0].id == firstTie, "Ties keep the earlier run first and repeated initials are allowed");
        const auto low = ranked.submit(Difficulty::Easy, "LOW", 0, Hero::Mage, Ending::Bad);
        check(low.rank == 22 && low.tables[0].size() == 22, "Lower scores are retained on subsequent pages rather than discarded");
        ranked.submit(Difficulty::Impossible, "ZER", 0, Hero::Mage, Ending::Bad);
        check(ranked.load()[3][0].score == 0 && ranked.load()[0].size() == 22, "Zero scores and independent difficulty tables are valid");

        std::vector<std::future<Leaderboards::Submission>> submissions;
        for (int score = 100; score < 108; ++score)
            submissions.push_back(std::async(std::launch::async, [&, score] {
                return Leaderboards(file).submit(Difficulty::Hard, "XYZ", score, Hero::Mage, Ending::Good);
            }));
        for (auto& task : submissions) task.get();
        const auto concurrent = store.load();
        check(concurrent[2].size() == 9 && concurrent[2].front().score == 107 && concurrent[2].back().score == 100,
              "Concurrent writers merge every run instead of replacing another game's scores");
        check(concurrent[0].size() == 1 && concurrent[1].size() == 1 && concurrent[3].size() == 1, "Concurrent writes preserve the other difficulties");

        const auto v1File = temp.root / "legacy_v1/leaderboards.tsv";
        write(v1File, "DUNGEON_DESCENT_SCORES 1 3\n0 1 180 OLD 2 1\n1 2 210 VET 0 2\n");
        const auto loadedV1 = Leaderboards(v1File).load();
        check(loadedV1[0].size() == 1 && loadedV1[0][0].initials == "OLD" && loadedV1[0][0].score == 180 &&
              loadedV1[0][0].hero == Hero::Mage && loadedV1[0][0].ending == Ending::Good && loadedV1[0][0].seed == 0,
              "Legacy v1 leaderboard files load cleanly with zero default seed");
        check(loadedV1[1].size() == 1 && loadedV1[1][0].initials == "VET" && loadedV1[1][0].ending == Ending::True,
              "Legacy v1 multi-difficulty rows are preserved");
        const auto upgraded = Leaderboards(v1File).submit(Difficulty::Easy, "NEW", 220, Hero::Rogue, Ending::Perfect, 777888u, 425);
        check(upgraded.rank == 1 && upgraded.tables[0].size() == 2 &&
              upgraded.tables[0][0].seed == 777888u && upgraded.tables[0][0].playTimeSeconds == 425 &&
              upgraded.tables[0][1].initials == "OLD",
              "Submitting to a legacy v1 file upgrades to v2 preserving prior entries and storing seed & playtime");
        const auto reloadedV2 = Leaderboards(v1File).load();
        check(reloadedV2[0][0].seed == 777888u && reloadedV2[0][0].playTimeSeconds == 425 && !reloadedV2[0][0].runStats.available,
              "v2/v3 seed and playtime survive reload cleanly without stats");

        const auto v2File = temp.root / "legacy_v2/leaderboards.tsv";
        write(v2File, "DUNGEON_DESCENT_SCORES 2 2\n2\t1\t3450\tARC\t2\t2\t54321\t280\n");
        const auto loadedV2 = Leaderboards(v2File).load();
        check(loadedV2[2].size() == 1 && loadedV2[2][0].seed == 54321u && loadedV2[2][0].playTimeSeconds == 280 &&
              !loadedV2[2][0].runStats.available, "Legacy v2 leaderboard files load cleanly");

        RunStatsSnapshot snap;
        snap.available = true;
        snap.stats = {42.5f, 18.f, 34.f, 29.5f, 118.25f, 31.f};
        snap.floorReached = 3;
        snap.battlesWon = 9;
        snap.battlesFought = 9;
        snap.riddlesCorrect = 24;
        snap.riddlesAnswered = 24;
        snap.bestRiddleStreak = 24;
        snap.reputation = 9;
        snap.strikesLeftover = 19;
        snap.classAbilitiesUsed = 2;
        snap.firstBiome = static_cast<int>(Biome::Ice);
        snap.secondBiome = static_cast<int>(Biome::Ghost);
        snap.breakdown = {770, 1180, 190, 2960, 5100};
        const auto v3Sub = Leaderboards(v2File).submit(Difficulty::Hard, "PRO", 5100, Hero::Warrior, Ending::Perfect, 999001u, 320, snap);
        check(v3Sub.rank == 1 && v3Sub.tables[2].size() == 2 && v3Sub.tables[2][0].runStats.available,
              "Submitting with RunStatsSnapshot upgrades v2 file to v3");
        const auto reloadedV3 = Leaderboards(v2File).load();
        const auto& savedSnap = reloadedV3[2][0].runStats;
        check(savedSnap.available && savedSnap.floorReached == 3 && savedSnap.battlesWon == 9 &&
              savedSnap.battlesFought == 9 && savedSnap.riddlesCorrect == 24 && savedSnap.riddlesAnswered == 24 &&
              savedSnap.bestRiddleStreak == 24 && savedSnap.reputation == 9 && savedSnap.strikesLeftover == 19 &&
              savedSnap.classAbilitiesUsed == 2 && savedSnap.firstBiome == static_cast<int>(Biome::Ice) &&
              savedSnap.secondBiome == static_cast<int>(Biome::Ghost) &&
              savedSnap.breakdown.statsPoints == 770 && savedSnap.breakdown.healthPoints == 1180 &&
              savedSnap.breakdown.strikesPoints == 190 && savedSnap.breakdown.timePoints == 2960 &&
              savedSnap.breakdown.total == 5100 && savedSnap.stats[Health] == 118.25f &&
              !reloadedV3[2][1].runStats.available,
              "v3 RunStatsSnapshot fields round-trip accurately alongside legacy entries");

        const auto damaged = temp.root / "damaged/leaderboards.tsv";
        for (const auto& bad : {"DUNGEON_DESCENT_SCORES 99 1\n", "DUNGEON_DESCENT_SCORES 1 2\n0 1 100 AB 0 1\n",
                                "DUNGEON_DESCENT_SCORES 1 2\n0 1 100 ABC 0 1\n0 1 101 XYZ 0 1\n",
                                "DUNGEON_DESCENT_SCORES 1 3\n0 1 100 ABC 0 1\n0 2 99"}) {
            write(damaged, bad);
            rejects([&] { Leaderboards(damaged).load(); }, "Reject damaged, duplicated or unsupported leaderboard data");
            rejects([&] { Leaderboards(damaged).submit(Difficulty::Easy, "NEW", 20, Hero::Mage, Ending::Good); }, "Do not overwrite unreadable scores");
            check(bytes(damaged) == bad, "Unreadable score data is preserved for recovery");
        }
        const auto blocked = temp.root / "blocked";
        write(blocked, "keep this file");
        rejects([&] { Leaderboards(blocked / "leaderboards.tsv").submit(Difficulty::Easy, "ABC", 1, Hero::Mage, Ending::Good); }, "Report an unwritable data location");
        check(bytes(blocked) == "keep this file", "Storage failures do not delete existing files");
        for (const auto& entry : std::filesystem::recursive_directory_iterator(temp.root))
            check(entry.path().filename().generic_u8string().find(".scores-pending-") != 0, "Successful and failed writes clean their staging directories");
        std::cout << "Four boards, all endings, v1/v2 seed persistence, Unicode paths, ranking, ties, initials, concurrent writers and failure preservation passed.\n";
    } catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
}
