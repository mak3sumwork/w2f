// Records the sample combat logs in docs/sample_fights/: real `combat` messages, byte for byte what the server sends, plus the `catalog` message a viewer needs to show names.
// For UE5 developers: a 3D viewer can be built and tested against these files before it is connected to a WebSocket.
//
//   w2f_record_fights OUTPUT_DIR [--data DIR]        (make sample-fights)
//
// The fights run on the v2 engine (data/v2, V2Combat.h). They are fixed (fixed boards, fixed seeds), so the same data gives the same files on every
// platform; re-record after a change to data/v2 or to the combat rules.

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <string>
#include <vector>

#include "w2f/ChampionLoader.h"
#include "w2f/Rng.h"
#include "w2f/Text.h"
#include "w2f/V2Combat.h"
#include "w2f/V2Data.h"
#include "w2f/net/Messages.h"

#ifndef W2F_DATA_DIR
#define W2F_DATA_DIR "data"
#endif

using namespace w2f;

namespace {

struct Placed {
    ChampionId champion;
    int star;
    int x, y;                        // board cell (y = 3 is the front row)
};

struct Scenario {
    const char* file;
    const char* title;
    std::vector<Placed> home, away;
    std::uint64_t seed;
    v2::SideContext sides[2] = {};   // levels, Hexagon modules
};

struct FightResult {
    CombatWinner winner = CombatWinner::Draw;
    CombatLog log;
};

FightResult Play(const std::vector<Placed>& home, const std::vector<Placed>& away, const v2::Data& data, std::uint64_t seed,
                 const v2::SideContext* sides = nullptr) {
    v2::Setup setup;
    setup.data = &data;
    setup.seed = seed;
    std::vector<UnitId> ids;
    for (int team = 0; team < 2; ++team) {
        UnitId next = static_cast<UnitId>((team + 1) << 24);
        for (const Placed& p : team == 0 ? home : away) {
            const HexCoord at = BoardToArena(p.x, p.y, team == 0 ? ArenaSide::Home : ArenaSide::Away);
            (team == 0 ? setup.boardA : setup.boardB).push_back(v2::Placement{p.champion, p.star, at.x, at.y, 0, {}, 0});
            ids.push_back(++next);
        }
        if (sides != nullptr) {
            setup.hasSide[team] = true;
            setup.sides[team] = sides[team];
        }
    }
    V2Fight fight;
    FightResult r;
    std::string error;
    if (!RunV2Fight(setup, ids, fight, &error)) {
        std::fprintf(stderr, "fight failed: %s\n", error.c_str());
        return r;
    }
    r.winner = fight.winner;
    r.log = std::move(fight.combat);
    return r;
}

// Exactly what the server would send for this fight: home = seat 0, away = seat 1, round 5, fight 0.
std::string CombatMessage(const FightResult& r) {
    CombatOutcome outcome;
    outcome.matchup.home = 0;
    outcome.matchup.away = 1;
    outcome.winner = r.winner;
    outcome.winnerSurvivors = r.winner == CombatWinner::Home ? r.log.survivors[0] : r.winner == CombatWinner::Away ? r.log.survivors[1] : 0;
    outcome.log = r.log;
    return net::msg::Combat(5, 0, outcome);
}

bool Write(const std::string& path, const std::string& text) {
    std::ofstream out(path, std::ios::binary);
    out << text << "\n";
    return static_cast<bool>(out);
}

}  // namespace

int main(int argc, char** argv) {
    if (argc < 2) { std::fprintf(stderr, "usage: w2f_record_fights OUTPUT_DIR [--data DIR]\n"); return 2; }
    const std::string outDir = argv[1];
    std::string dataDir = W2F_DATA_DIR;
    for (int i = 2; i + 1 < argc; ++i) {
        if (std::string(argv[i]) == "--data") dataDir = argv[i + 1];
    }
    std::string error;
    auto items = LoadItemDatabaseFromFile(dataDir + "/items.json", &error);
    auto data = items ? v2::LoadData(dataDir + "/v2", &error) : nullptr;
    V2Catalog catalog;
    if (!data || !BuildV2Catalog(*data, items.get(), catalog, &error)) { std::fprintf(stderr, "Cannot load the data: %s\n", error.c_str()); return 2; }
    auto text = TextTable::FromFile(dataDir + "/text_en.json", &error);   // the catalog carries the display text too
    const ChampionDatabase* champions = catalog.champions.get();

    // Together the first four files field all 36 champions (ids in data/v2/ids.json and the catalog).
    std::vector<Scenario> scenarios = {
        {"01-melee-brawl", "Two front lines of melee tanks and bruisers meet in the middle: walking, melee blows, shields, small spells, deaths.",
         {{9017, 2, 1, 3}, {9020, 2, 2, 3}, {9025, 2, 3, 3}, {9046, 2, 4, 3}, {9048, 2, 5, 3}, {9050, 2, 3, 2}},
         {{9019, 2, 1, 3}, {9016, 2, 2, 3}, {9010, 2, 3, 3}, {9029, 1, 4, 3}, {9015, 2, 5, 3}, {9009, 2, 3, 2}}, 11},
        {"02-ranged-projectiles-and-dots", "Archers and casters behind a wall: projectiles, poison, burns, drains and spell areas.",
         {{9046, 2, 3, 3}, {9014, 2, 1, 1}, {9018, 2, 2, 1}, {9021, 2, 3, 1}, {9024, 2, 4, 1}, {9047, 2, 5, 1}},
         {{9017, 2, 3, 3}, {9002, 2, 1, 1}, {9003, 2, 2, 1}, {9027, 1, 3, 1}, {9022, 2, 4, 1}, {9049, 2, 5, 1}}, 22},
        {"03-helios-vs-najmi", "Helios (Rally) against a Najmi caster line: synergies in play, big spell areas.",
         {{9001, 2, 3, 3}, {9020, 2, 2, 3}, {9014, 2, 2, 1}, {9033, 2, 4, 1}, {9038, 1, 3, 0}},
         {{9025, 2, 3, 3}, {9008, 2, 2, 1}, {9011, 1, 3, 1}, {9012, 1, 4, 1}, {9024, 2, 5, 1}}, 33},
        {"05-everyone-else", "The champions the other files leave out: Les, Lum, Sola with Lunis (Blade Brothers), Sylva, Faire, Nihila, Hexa and Vector.",
         {{9006, 2, 2, 3}, {9007, 2, 3, 3}, {9036, 2, 4, 3}, {9009, 2, 5, 3}, {9052, 2, 3, 1}},
         {{9045, 2, 3, 3}, {9005, 2, 2, 2}, {9039, 2, 4, 2}, {9059, 2, 3, 0}, {9017, 2, 2, 3}}, 55},
    };
    {   // Nature (7) with its plants against Hexagon with the Invention's modules and Hexa.
        Scenario v2{"07-nature-vs-hexagon", "Nature's plants (Stonebark, Blossom, Protector) against Hexagon: Hexa with a pilot, the Invention firing its modules.",
                    {{9046, 2, 2, 3}, {9050, 2, 3, 3}, {9048, 2, 4, 3}, {9047, 2, 1, 1}, {9049, 2, 3, 1}, {9052, 2, 4, 1},
                     {9110, 2, 1, 3}, {9110, 2, 6, 3}, {9111, 2, 3, 0}, {9112, 2, 0, 3}},
                    {{9045, 2, 3, 3}, {9019, 2, 3, 2}, {9005, 2, 2, 3}, {9003, 2, 4, 1}, {9059, 2, 5, 1}}, 77};
        v2.sides[0].level = v2.sides[1].level = 8;
        v2.sides[1].modules = {"Overload", "EMP"};
        scenarios.push_back(v2);
    }

    if (!Write(outDir + "/catalog.json", net::msg::Catalog(*champions, items.get(), catalog.traits.get(), catalog.encounters.get(), GameConfig{}.combat, text.get()))) { std::fprintf(stderr, "cannot write to %s\n", outDir.c_str()); return 2; }
    std::string readme =
        "# Sample fights\n\n"
        "Real `combat` messages, exactly as `w2f_server` sends them (one JSON object per file), plus `catalog.json`, the `catalog` message that says what every id in them means (names, costs, presentation timings, the\n"
        "vocabularies of the log). Use them to build and test an offline viewer before any WebSocket exists: parse `columns` / `events`, spawn actors from the `Spawn` rows, and play the timeline as described in\n"
        "[`../UE5-Integration.md`](../UE5-Integration.md), section 7 and 8. In every file the home team (team 0, seat 0) fights the away team (team 1, seat 1) in round 5. `checksum` lets you verify your parsing.\n"
        "Regenerate with `make sample-fights` (after a change to `data/*.json` or the combat rules); they are validated against `docs/schemas/server-message.schema.json` by the test suite.\n\n"
        "| file | what it shows | result | events | notes |\n|---|---|---|---|---|\n";
    const auto summarize = [&](const char* file, const char* title, const FightResult& r) {
        int overtimeAt = -1, projectiles = 0, casts = 0, dotDamage = 0;
        for (const CombatEvent& e : r.log.events) {
            if (e.type == CombatEventType::Overtime) overtimeAt = e.tick;
            if (e.type == CombatEventType::Attack && e.kind == 1) ++projectiles;
            if (e.type == CombatEventType::SpellCast) ++casts;
            if (e.type == CombatEventType::Damage && e.kind != 0) ++dotDamage;
        }
        char line[900];
        std::snprintf(line, sizeof(line), "| `%s.json` | %s | %s wins with %d left (%.1f s) | %zu | %d projectile attacks, %d spell casts, %d typed-DoT ticks%s |\n", file, title,
                      r.winner == CombatWinner::Home ? "home" : r.winner == CombatWinner::Away ? "away" : "nobody (a draw)", r.winner == CombatWinner::Home ? r.log.survivors[0] : r.log.survivors[1],
                      static_cast<double>(r.log.endTick) / kTicksPerSecond, r.log.events.size(), projectiles, casts, dotDamage,
                      overtimeAt >= 0 ? (", **overtime from tick " + std::to_string(overtimeAt) + "**").c_str() : "");
        readme += line;
        std::printf("%s: winner=%d end=%d events=%zu projectiles=%d casts=%d dots=%d overtime=%d\n", file, static_cast<int>(r.winner), r.log.endTick, r.log.events.size(), projectiles, casts, dotDamage, overtimeAt);
    };
    for (const Scenario& s : scenarios) {
        const FightResult r = Play(s.home, s.away, *data, s.seed, s.sides);
        if (!Write(outDir + "/" + s.file + ".json", CombatMessage(r))) return 2;
        summarize(s.file, s.title, r);
    }

    // The overtime fight: the first of a fixed series of random boards that is still undecided after 40 s and ends with one team wiped out (the seeds are fixed: the same file every time).
    std::vector<ChampionId> real;
    for (const ChampionDefinition& c : champions->All()) {
        if (c.IsPooled()) real.push_back(c.id);
    }
    for (std::uint64_t attempt = 1; attempt <= 4000; ++attempt) {
        Rng rng(0x5A3B1E00ull + attempt, 3);
        std::vector<Placed> sides[2];
        for (int team = 0; team < 2; ++team) {
            std::vector<std::pair<int, int>> cells;
            for (int y = 0; y < kBoardRows; ++y) {
                for (int x = 0; x < kBoardColumns; ++x) cells.push_back({x, y});
            }
            const int count = 6 + static_cast<int>(rng.NextBelow(3));
            for (int k = 0; k < count; ++k) {
                const std::size_t cell = rng.NextBelow(static_cast<std::uint32_t>(cells.size()));
                sides[team].push_back({real[rng.NextBelow(static_cast<std::uint32_t>(real.size()))], 2 + static_cast<int>(rng.NextBelow(4) == 0), cells[cell].first, cells[cell].second});
                cells.erase(cells.begin() + static_cast<std::ptrdiff_t>(cell));
            }
        }
        const FightResult r = Play(sides[0], sides[1], *data, attempt);
        const bool wiped = r.log.survivors[0] == 0 || r.log.survivors[1] == 0;
        if (r.log.endTick > Seconds(40) && r.log.endTick < Seconds(70) && wiped && r.winner != CombatWinner::Draw) {
            const char* title = "A fight that is still undecided after 30 s: the Overtime row, then attacks, steps and mana regeneration at 4x speed until one team is wiped out.";
            if (!Write(outDir + "/04-overtime.json", CombatMessage(r))) return 2;
            summarize("04-overtime", title, r);
            break;
        }
        if (attempt == 4000) { std::fprintf(stderr, "no overtime fight found\n"); return 2; }
    }
    return Write(outDir + "/README.md", readme) ? 0 : 2;
}
