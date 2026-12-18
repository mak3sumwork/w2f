// Dependency-free test runner: `make test`.

#include <array>
#include <cstdio>
#include <memory>
#include <map>
#include <set>
#include <algorithm>
#include <deque>
#include <fstream>
#include <functional>
#include <sstream>
#include <limits>
#include <string>
#include <vector>

#include "w2f/ChampionDatabase.h"
#include "w2f/MatchManager.h"
#include "w2f/PlayerManager.h"
#include "w2f/PlayerState.h"
#include "w2f/Rng.h"
#include "w2f/ShopManager.h"
#include "w2f/SharedChampionPool.h"
#include "w2f/UnitRoster.h"
#include "w2f/AIBotController.h"
#include "w2f/CombatEventSink.h"
#include "w2f/Hash.h"
#include "w2f/Hex.h"
#include "w2f/ChampionLoader.h"
#include "w2f/Json.h"
#include "w2f/Text.h"
#include "w2f/V2Combat.h"
#include "w2f/V2Data.h"
#include "SampleData.h"
#include "ScriptedPlayer.h"

using namespace w2f;
using sample::Def;
using sample::Legacy;
using sample::kChampionAlesk; using sample::kChampionBaira; using sample::kChampionCyla; using sample::kChampionDyno; using sample::kChampionFaire;
using sample::kChampionLes; using sample::kChampionLum; using sample::kChampionAstra; using sample::kChampionLunis;
using sample::kChampionSoul; using sample::kChampionMyna; using sample::kChampionVega;
using sample::kAbilityAesa; using sample::kAbilityArdeatsDestiny; using sample::kAbilityRocketStrike; using sample::kAbilityDynoShield; using sample::kAbilityExploit;

static int g_checks = 0;
static int g_failures = 0;

#define CHECK(...)                                                                    \
    do {                                                                              \
        ++g_checks;                                                                   \
        if (!(__VA_ARGS__)) {                                                         \
            ++g_failures;                                                             \
            std::printf("  FAIL %s:%d  %s\n", __FILE__, __LINE__, #__VA_ARGS__);      \
        }                                                                             \
    } while (0)

// Most tests are about PvP rounds, and a default GameConfig makes rounds 1-3 and X-7 PvE. This config keeps every round PvP;
// the PvE tests build their own.
// The rules most engine tests were written against: no PvE, an open shop from round 1, no free opening unit, and the board limited only by its
// 28 cells. (The real defaults -- board = level, closed shop + free unit in round 1 -- are covered by the opening / board-limit tests; the full-match
// tests use GameConfig directly.)
struct TestGameConfig : GameConfig {
    TestGameConfig() {
        match.firstStagePveRounds = 0;
        match.pveRoundInLaterStages = 0;
        match.shopClosedOpeningRounds = 0;
        match.openingUnitCosts.clear();
        player.limitBoardToLevel = false;
    }
};

// ---- Test fixtures -----------------------------------------------------------------------

// `perTier` champions of every cost 1..5. Champion id = cost * 100 + n.
static std::unique_ptr<ChampionDatabase> MakeDb(int perTier = 5) {
    std::vector<ChampionDefinition> defs;
    for (int cost = 1; cost <= kMaxCostTier; ++cost) {
        for (int n = 0; n < perTier; ++n) {
            defs.push_back(Def(static_cast<ChampionId>(cost * 100 + n),
                               ("T" + std::to_string(cost) + "_" + std::to_string(n)).c_str(), cost));
        }
    }
    std::string error;
    auto db = ChampionDatabase::Create(std::move(defs), &error);
    if (!db) std::printf("MakeDb failed: %s\n", error.c_str());
    return db;
}

static int TotalRemaining(const SharedChampionPool& pool) {
    int total = 0;
    for (int t = 1; t <= kMaxCostTier; ++t) total += pool.RemainingInTier(t);
    return total;
}

// Deterministic stand-in for the real combat sim: coin flip per fight, damage grows by round.
class CoinFlipSimulator : public ICombatSimulator {
public:
    std::vector<CombatOutcome> Simulate(const CombatContext& ctx) override {
        Rng rng(ctx.seed);
        std::vector<CombatOutcome> out;
        for (const Matchup& m : ctx.matchups) {
            CombatOutcome outcome;
            outcome.matchup = m;
            outcome.winner = rng.NextBelow(2) ? CombatWinner::Home : CombatWinner::Away;
            outcome.winnerSurvivors = 1 + static_cast<int>(rng.NextBelow(4));
            out.push_back(outcome);
        }
        return out;
    }
};

// Records every unit event so tests can assert on order and content.
struct UnitEvent {
    enum Kind { Bought, Sold, Moved, Merged } kind;
    PlayerId player;
    UnitId unit;        // bought/sold/moved: the unit. merged: the survivor.
    int number;         // bought: gold spent. sold: gold gained. merged: new star level. moved: 0.
    UnitId consumedA = kInvalidUnitId;  // merged only
    UnitId consumedB = kInvalidUnitId;
    LocationType fromLocation = LocationType::None;  // moved only
    int fromX = -1, fromY = -1;
    LocationType toLocation = LocationType::None;
    int toX = -1, toY = -1;
};

class EventLog : public IMatchListener {
public:
    std::vector<UnitEvent> events;
    int Count(UnitEvent::Kind kind) const {
        int n = 0;
        for (const auto& e : events) n += e.kind == kind ? 1 : 0;
        return n;
    }
    void OnUnitBought(PlayerId p, const UnitInstance& u, int gold) override {
        events.push_back({UnitEvent::Bought, p, u.id, gold});
    }
    void OnUnitSold(PlayerId p, const UnitInstance& u, int gold) override {
        events.push_back({UnitEvent::Sold, p, u.id, gold});
    }
    void OnUnitMoved(PlayerId p, const UnitMove& m) override {
        UnitEvent e{UnitEvent::Moved, p, m.unit.id, 0};
        e.fromLocation = m.fromLocation; e.fromX = m.fromX; e.fromY = m.fromY;
        e.toLocation = m.unit.location; e.toX = m.unit.x; e.toY = m.unit.y;
        events.push_back(e);
    }
    void OnUnitMerged(PlayerId p, const UnitMerge& m) override {
        UnitEvent e{UnitEvent::Merged, p, m.upgraded.id, m.upgraded.starLevel};
        e.consumedA = m.consumed[0]; e.consumedB = m.consumed[1];
        events.push_back(e);
    }
};

// Every copy of every champion is in exactly one place: pool, a shop slot, or a unit.
static bool PoolConserved(const ChampionDatabase& db, const SharedChampionPool& pool,
                          const std::vector<const PlayerState*>& players) {
    for (const ChampionDefinition& def : db.All()) {
        int out = 0;
        for (const PlayerState* p : players) {
            for (const ChampionDefinition* slot : p->Shop().Slots()) out += slot == &def ? 1 : 0;
            for (const UnitInstance& u : p->Roster().Units()) {
                if (u.champion == &def) out += SharedChampionPool::CopiesForStarLevel(u.starLevel);
            }
        }
        if (pool.Remaining(def.id) + out != pool.InitialCopies(def.id)) return false;
    }
    return true;
}

static bool FirstEmptyBoardCell(const PlayerState& p, int& outX, int& outY) {
    for (int y = 0; y < kBoardRows; ++y) {
        for (int x = 0; x < kBoardColumns; ++x) {
            if (p.Roster().BoardAt(x, y) == nullptr) { outX = x; outY = y; return true; }
        }
    }
    return false;
}

// Scripted "player" that exercises the whole economy and board management using only the
// public action API: buys, rerolls, levels, merges (by buying), fields units, sells.
static void RunBots(MatchManager& match) {
    for (PlayerId id : match.Players().AlivePlayerIds()) {
        const PlayerState* p = match.Players().Get(id);
        if (p->Roster().Count() >= 14) match.TrySellUnit(id, p->Roster().Units().front().id);
        if (p->Gold() >= 20) match.TryBuyXp(id);
        for (std::size_t slot = 0; slot < p->Shop().Slots().size(); ++slot) match.TryBuyShopUnit(id, slot);
        if (p->Gold() >= 8) {
            match.TryRerollShop(id);
            for (std::size_t slot = 0; slot < p->Shop().Slots().size(); ++slot) match.TryBuyShopUnit(id, slot);
        }

        // Odd seats pull their (0,0) unit back to the bench first, to exercise board->bench.
        if (id % 2 == 1) {
            if (const UnitInstance* front = p->Roster().BoardAt(0, 0)) {
                for (int slot = 0; slot < kBenchSlots; ++slot) {
                    if (p->Roster().BenchAt(slot) == nullptr) {
                        match.TryMoveUnit(id, front->id, LocationType::Bench, slot, 0);
                        break;
                    }
                }
            }
        }
        // Field every benched unit on the first free board cell.
        const std::vector<UnitInstance> snapshot = p->Roster().Units();
        for (const UnitInstance& u : snapshot) {
            int x = 0, y = 0;
            if (u.location == LocationType::Bench && FirstEmptyBoardCell(*p, x, y)) {
                match.TryMoveUnit(id, u.id, LocationType::Board, x, y);
            }
        }
        // And shuffle two board units so swaps happen too.
        if (p->Roster().BoardCount() >= 2) {
            const UnitInstance* a = p->Roster().BoardAt(0, 0);
            const UnitInstance* b = p->Roster().BoardAt(1, 0);
            if (a && b) match.TryMoveUnit(id, a->id, LocationType::Board, 1, 0);
        }
    }
}

struct MatchRun {
    std::vector<std::uint64_t> hashes;  // per tick
    PlayerId winner = kInvalidPlayerId;
    int rounds = 0;
    bool integrityHeld = true;
    bool layoutsHeld = true;
    bool finished = false;
    int bought = 0, sold = 0, moved = 0, merged = 0;
};

static MatchRun PlayFullMatch(const ChampionDatabase& db, std::uint64_t seed) {
    TestGameConfig cfg;
    cfg.match.planningTicks = 60;  // Shorter phases: same logic, faster test.
    cfg.match.motherNatureTicks = 30;
    cfg.match.combatTicks = 60;
    cfg.match.resolutionTicks = 30;
    cfg.player.startingGold = 10;
    auto match = MatchManager::Create(cfg, db, seed, std::make_unique<CoinFlipSimulator>());

    EventLog log;
    match->AddListener(&log);
    MatchRun run;
    match->Start();
    MatchPhase lastPhase = match->Phase();
    RunBots(*match);
    for (int tick = 0; tick < 2'000'000 && !match->IsFinished(); ++tick) {
        match->Tick();
        if (match->Phase() != lastPhase) {
            lastPhase = match->Phase();
            if (lastPhase == MatchPhase::Planning) RunBots(*match);
        }
        run.hashes.push_back(match->StateHash());
        run.integrityHeld = run.integrityHeld && match->VerifyPoolIntegrity();
        run.layoutsHeld = run.layoutsHeld && match->VerifyRosterLayouts();
    }
    run.bought = log.Count(UnitEvent::Bought);
    run.sold = log.Count(UnitEvent::Sold);
    run.moved = log.Count(UnitEvent::Moved);
    run.merged = log.Count(UnitEvent::Merged);
    run.finished = match->IsFinished();
    run.winner = match->Winner();
    run.rounds = match->Round();
    return run;
}

// ---- Tests -------------------------------------------------------------------------------

static void TestRng() {
    Rng a(42), b(42), c(43), s0(42, 0), s1(42, 1);
    bool same = true, diffSeed = false, diffStream = false;
    for (int i = 0; i < 100; ++i) {
        const auto x = a.Next64();
        same = same && x == b.Next64();
        diffSeed = diffSeed || x != c.Next64();
        diffStream = diffStream || s0.Next64() != s1.Next64();
    }
    CHECK(same);
    CHECK(diffSeed);
    CHECK(diffStream);

    Rng r(7);
    int buckets[6] = {};
    bool inRange = true;
    for (int i = 0; i < 60000; ++i) {
        const auto v = r.NextBelow(6);
        inRange = inRange && v < 6;
        if (v < 6) ++buckets[v];
    }
    CHECK(inRange);
    for (int count : buckets) CHECK(count > 9000 && count < 11000);

    std::vector<int> v1 = {1, 2, 3, 4, 5, 6, 7, 8}, v2 = v1;
    Rng s(9), t(9);
    s.Shuffle(v1);
    t.Shuffle(v2);
    CHECK(v1 == v2);
}

static void TestDatabase() {
    std::string error;
    CHECK(ChampionDatabase::Create({Def(0, "zero-id", 1)}, &error) == nullptr);
    CHECK(ChampionDatabase::Create({Def(5, "bad-cost", 6)}, &error) == nullptr);
    CHECK(ChampionDatabase::Create({Def(5, "a", 1), Def(5, "dup", 2)}, &error) == nullptr);
    auto db = ChampionDatabase::Create({Def(20, "Alesk", 2), Def(10, "Cyla", 1)}, &error);
    CHECK(db != nullptr);
    CHECK(db->All().front().id == 10);  // sorted by id regardless of load order
    CHECK(db->Find(20) && db->Find(20)->name == "Alesk");
    CHECK(db->Find(99) == nullptr);
}

static void TestConfigValidation() {
    TestGameConfig cfg;
    CHECK(cfg.Validate());
    for (const auto& row : cfg.shop.dropRatesByLevel) {
        int sum = 0;
        for (int w : row) sum += w;
        CHECK(sum == 100);
    }
    GameConfig bad = cfg;
    bad.match.playerCount = 9;
    CHECK(!bad.Validate());
    bad = cfg;
    bad.shop.dropRatesByLevel[3] = {{0, 0, 0, 0, 0}};
    CHECK(!bad.Validate());
    bad = cfg;
    bad.player.xpToNextLevel[0] = 0;
    CHECK(!bad.Validate());
}

static void TestPool() {
    auto db = MakeDb();
    PoolConfig cfg;
    SharedChampionPool pool(*db, cfg);
    CHECK(pool.Remaining(100) == 29);
    CHECK(pool.Remaining(200) == 22);
    CHECK(pool.Remaining(300) == 18);
    CHECK(pool.Remaining(400) == 12);
    CHECK(pool.Remaining(500) == 10);
    CHECK(pool.RemainingInTier(1) == 5 * 29);
    CHECK(SharedChampionPool::CopiesForStarLevel(1) == 1);
    CHECK(SharedChampionPool::CopiesForStarLevel(2) == 3);
    CHECK(SharedChampionPool::CopiesForStarLevel(3) == 9);

    Rng rng(1);
    const ChampionDefinition* drawn = pool.DrawFromTier(3, rng);
    CHECK(drawn && drawn->cost == 3);
    CHECK(pool.Remaining(drawn->id) == 17);
    CHECK(pool.Return(drawn));
    CHECK(pool.Remaining(drawn->id) == 18);
    CHECK(!pool.Return(drawn));      // would exceed original supply
    CHECK(!pool.Return(drawn, 0));
    CHECK(pool.DrawFromTier(0, rng) == nullptr);
    CHECK(pool.DrawFromTier(6, rng) == nullptr);

    // Drain a tier completely: every copy comes out exactly once, then nullptr.
    const int tier5Total = pool.RemainingInTier(5);
    std::vector<const ChampionDefinition*> held;
    while (const ChampionDefinition* d = pool.DrawFromTier(5, rng)) held.push_back(d);
    CHECK(static_cast<int>(held.size()) == tier5Total);
    CHECK(pool.RemainingInTier(5) == 0);
    for (int n = 0; n < 5; ++n) CHECK(pool.Remaining(static_cast<ChampionId>(500 + n)) == 0);
    for (auto* d : held) CHECK(pool.Return(d));
    CHECK(pool.RemainingInTier(5) == tier5Total);
}

static void TestPlayerBasics() {
    auto db = MakeDb();
    TestGameConfig cfg;
    SharedChampionPool pool(*db, cfg.pool);
    PlayerState p(0, cfg.player, cfg.shop, pool, 1);

    CHECK(p.Health() == 100);
    CHECK(p.Level() == 1);
    CHECK(p.Xp() == 0);
    CHECK(p.Gold() == 0);
    CHECK(p.IsAlive());

    CHECK(p.TryBuyXp() == ActionResult::NotEnoughGold);
    CHECK(p.Xp() == 0);

    // Buying XP: 4 gold -> 4 XP. L1->2 needs 2, L2->3 needs 2 => level 3 with 0 XP left.
    p.AddGold(10);
    CHECK(p.TryBuyXp() == ActionResult::Ok);
    CHECK(p.Gold() == 6);
    CHECK(p.Level() == 3);
    CHECK(p.Xp() == 0);
    CHECK(p.TryBuyXp() == ActionResult::Ok);  // +4 XP, L3->4 needs 6 -> 4/6
    CHECK(p.Level() == 3 && p.Xp() == 4);
    p.AddXp(2);
    CHECK(p.Level() == 4 && p.Xp() == 0);
    CHECK(p.XpToNextLevel() == 10);

    p.AddXp(1'000'000);
    CHECK(p.Level() == kMaxPlayerLevel);
    CHECK(p.Xp() == 0);
    CHECK(p.XpToNextLevel() == 0);
    p.AddGold(50);
    CHECK(p.TryBuyXp() == ActionResult::MaxLevel);
    CHECK(p.Gold() == 52);  // not charged

    p.ApplyDamage(30);
    CHECK(p.Health() == 70);
    p.ApplyDamage(-5);
    CHECK(p.Health() == 70);
}

static void TestIncome() {
    auto db = MakeDb();
    TestGameConfig cfg;
    SharedChampionPool pool(*db, cfg.pool);
    PlayerState p(0, cfg.player, cfg.shop, pool, 1);

    // Base income table then the flat default.
    CHECK(p.CalculateIncome(1).baseGold == 2);
    CHECK(p.CalculateIncome(3).baseGold == 3);
    CHECK(p.CalculateIncome(4).baseGold == 4);
    CHECK(p.CalculateIncome(5).baseGold == 5);
    CHECK(p.CalculateIncome(50).baseGold == 5);

    // Interest: 1 per 10 gold, capped at 5.
    p.AddGold(9);
    CHECK(p.CalculateIncome(5).interestGold == 0);
    p.AddGold(1);
    CHECK(p.CalculateIncome(5).interestGold == 1);
    p.AddGold(40);
    CHECK(p.CalculateIncome(5).interestGold == 5);
    p.AddGold(500);
    CHECK(p.CalculateIncome(5).interestGold == 5);

    // Streaks (win or loss): 2->1, 4->2, 5+->3. Draw leaves it alone.
    PlayerState q(1, cfg.player, cfg.shop, pool, 1);
    q.RecordRoundResult(RoundResult::Win);
    CHECK(q.CalculateIncome(5).streakGold == 0);
    q.RecordRoundResult(RoundResult::Win);
    CHECK(q.CalculateIncome(5).streakGold == 1);
    q.RecordRoundResult(RoundResult::Draw);
    CHECK(q.Streak() == 2);
    q.RecordRoundResult(RoundResult::Win);
    q.RecordRoundResult(RoundResult::Win);
    CHECK(q.CalculateIncome(5).streakGold == 2);
    q.RecordRoundResult(RoundResult::Win);
    CHECK(q.CalculateIncome(5).streakGold == 3);
    q.RecordRoundResult(RoundResult::Loss);
    CHECK(q.Streak() == -1);
    q.RecordRoundResult(RoundResult::Loss);
    CHECK(q.CalculateIncome(5).streakGold == 1);

    // Granting applies gold and passive XP together.
    PlayerState r(2, cfg.player, cfg.shop, pool, 1);
    r.AddGold(20);
    const IncomeBreakdown before = r.CalculateIncome(2);
    CHECK(before.TotalGold() == 2 + 2 + 0);
    const IncomeBreakdown granted = r.GrantRoundIncome(2);
    CHECK(granted.TotalGold() == before.TotalGold());
    CHECK(r.Gold() == 24);
    CHECK(r.Level() == 2);  // +2 passive XP from level 1
    CHECK(r.CalculateIncome(1).passiveXp == 0);  // no passive XP before firstPassiveXpRound
}

static void TestShopReroll() {
    auto db = MakeDb();
    TestGameConfig cfg;
    SharedChampionPool pool(*db, cfg.pool);
    const int poolTotal = TotalRemaining(pool);
    PlayerState p(0, cfg.player, cfg.shop, pool, 123);

    CHECK(p.Shop().TryReroll() == ActionResult::NotEnoughGold);
    CHECK(TotalRemaining(pool) == poolTotal);  // failed reroll draws nothing

    p.AddGold(7);
    CHECK(p.Shop().TryReroll() == ActionResult::Ok);
    CHECK(p.Gold() == 5);
    CHECK(TotalRemaining(pool) == poolTotal - 5);  // 5 slots checked out
    for (auto* s : p.Shop().Slots()) CHECK(s != nullptr && s->cost == 1);  // level 1 => tier 1 only

    // Rerolling returns the old offer: net pool change is still exactly 5.
    CHECK(p.Shop().TryReroll() == ActionResult::Ok);
    CHECK(TotalRemaining(pool) == poolTotal - 5);

    // Buying moves the copy from the shop to the roster, charges its cost, empties the slot.
    const ChampionDefinition* offered = p.Shop().Slots()[2];
    CHECK(p.Shop().TryBuy(2) == ActionResult::Ok);
    CHECK(p.Gold() == 3 - offered->cost);
    CHECK(p.Roster().Count() == 1 && p.Roster().Units()[0].champion == offered);
    CHECK(p.Shop().Slots()[2] == nullptr);
    CHECK(p.Shop().TryBuy(2) == ActionResult::EmptySlot);
    CHECK(p.Shop().TryBuy(9) == ActionResult::InvalidSlot);
    CHECK(TotalRemaining(pool) == poolTotal - 5);  // still 5 copies out (4 in shop + 1 owned)

    // Selling returns the copy and pays out.
    const UnitId boughtId = p.Roster().Units()[0].id;
    CHECK(p.SellUnit(boughtId) == ActionResult::Ok);
    CHECK(p.Roster().Count() == 0);
    CHECK(TotalRemaining(pool) == poolTotal - 4);
    CHECK(p.SellUnit(boughtId) == ActionResult::InvalidUnit);  // already sold
}

static void TestShopOddsByLevel() {
    auto db = MakeDb();
    TestGameConfig cfg;

    for (int level : {3, 7, 10}) {
        SharedChampionPool pool(*db, cfg.pool);
        PlayerState p(0, cfg.player, cfg.shop, pool, 99);
        while (p.Level() < level) p.AddXp(1);
        CHECK(p.Level() == level);

        int tierCount[kMaxCostTier + 1] = {};
        const int refreshes = 20000;
        for (int i = 0; i < refreshes; ++i) {
            p.Shop().Refresh();
            for (auto* s : p.Shop().Slots()) ++tierCount[s->cost];
        }
        const int draws = refreshes * cfg.shop.slotCount;
        for (int tier = 1; tier <= kMaxCostTier; ++tier) {
            const int expectedPercent = cfg.shop.dropRatesByLevel[static_cast<std::size_t>(level - 1)]
                                                                 [static_cast<std::size_t>(tier - 1)];
            const double actualPercent = 100.0 * tierCount[tier] / draws;
            const double diff = actualPercent - expectedPercent;
            if (diff > 1.0 || diff < -1.0) std::printf("  level %d tier %d expected %d%% got %.2f%%\n", level, tier, expectedPercent, actualPercent);
            CHECK(diff < 1.0 && diff > -1.0);
        }
    }
}

static void TestShopSoldOutTier() {
    // One tier-1 champion with 3 copies, nothing else: a level-1 shop can fill only 3 of 5 slots
    // and the pool must never go negative or hand out phantom copies.
    auto db = ChampionDatabase::Create({Def(1, "Only", 1)});
    TestGameConfig cfg;
    cfg.pool.copiesPerTier = {{3, 1, 1, 1, 1}};
    SharedChampionPool pool(*db, cfg.pool);
    PlayerState p(0, cfg.player, cfg.shop, pool, 5);
    p.Shop().Refresh();
    int filled = 0;
    for (auto* s : p.Shop().Slots()) filled += s ? 1 : 0;
    CHECK(filled == 3);
    CHECK(pool.Remaining(1) == 0);

    // A second player sees an empty shop while the first holds every copy...
    PlayerState q(1, cfg.player, cfg.shop, pool, 5);
    q.Shop().Refresh();
    for (auto* s : q.Shop().Slots()) CHECK(s == nullptr);
    // ...until the first player's shop refreshes back into the pool (or they're eliminated).
    p.Eliminate(8);
    CHECK(pool.Remaining(1) == 3);
    q.Shop().Refresh();
    filled = 0;
    for (auto* s : q.Shop().Slots()) filled += s ? 1 : 0;
    CHECK(filled == 3);
}

static void TestSellValueAndElimination() {
    CHECK(PlayerState::SellValue(1, 1) == 1);
    CHECK(PlayerState::SellValue(1, 2) == 3);
    CHECK(PlayerState::SellValue(1, 3) == 9);
    CHECK(PlayerState::SellValue(3, 1) == 3);
    CHECK(PlayerState::SellValue(3, 2) == 8);
    CHECK(PlayerState::SellValue(3, 3) == 26);

    // One 3-cost champion (18 copies) so we know exactly which copies we're holding.
    auto db = ChampionDatabase::Create({Def(7, "Solo", 3)});
    TestGameConfig cfg;
    SharedChampionPool pool(*db, cfg.pool);
    PlayerState p(0, cfg.player, cfg.shop, pool, 1);

    Rng rng(1);
    const ChampionDefinition* solo = nullptr;
    for (int i = 0; i < 4; ++i) solo = pool.DrawFromTier(3, rng);  // check out 4 copies
    CHECK(solo && pool.Remaining(7) == 14);
    p.AcquireUnit(solo, 0, 2);  // a 2-star is 3 copies
    p.AcquireUnit(solo, 0, 1);  // plus one 1-star
    const UnitId twoStarId = p.Roster().Units()[0].id;

    // Selling the 2-star returns 3 copies and pays 3*3-1 = 8.
    CHECK(p.SellUnit(twoStarId) == ActionResult::Ok);
    CHECK(pool.Remaining(7) == 17);
    CHECK(p.Gold() == 8);

    // Elimination returns whatever is left and stops the player acting.
    p.Eliminate(5);
    CHECK(pool.Remaining(7) == 18);
    CHECK(!p.IsAlive() && p.Placement() == 5 && p.Roster().Count() == 0);
    CHECK(p.TryBuyXp() == ActionResult::PlayerEliminated);
    CHECK(p.Shop().TryReroll() == ActionResult::PlayerEliminated);
}

// ---- Phase 2: board, bench, merging ------------------------------------------------------

static void TestRosterPlacementAndFullRoster() {
    auto db = MakeDb();  // 25 champions
    const auto& champs = db->All();
    UnitRoster r(3);

    // 25 distinct champions: bench fills first (slot order), then the board row-major from the back row.
    std::vector<UnitId> ids;
    for (std::size_t i = 0; i < champs.size(); ++i) {
        auto res = r.Add(&champs[i]);
        CHECK(res.added && res.merges.empty());
        ids.push_back(res.unit.id);
    }
    for (int slot = 0; slot < kBenchSlots; ++slot) {
        const UnitInstance* u = r.BenchAt(slot);
        CHECK(u && u->id == ids[static_cast<std::size_t>(slot)] && u->x == slot && u->y == 0 && u->location == LocationType::Bench);
    }
    const UnitInstance* firstBoard = r.Find(ids[9]);
    CHECK(firstBoard && firstBoard->location == LocationType::Board && firstBoard->x == 0 && firstBoard->y == 0);
    const UnitInstance* secondRow = r.Find(ids[9 + kBoardColumns]);
    CHECK(secondRow && secondRow->x == 0 && secondRow->y == 1);
    CHECK(r.BenchCount() == 9 && r.BoardCount() == 16);

    // Ids: non-zero, unique, encode the owner (seat 3 -> 4 in the top byte).
    bool idsOk = true;
    for (std::size_t i = 0; i < ids.size(); ++i) {
        idsOk = idsOk && ids[i] != kInvalidUnitId && (ids[i] >> 24) == 4;
        for (std::size_t j = i + 1; j < ids.size(); ++j) idsOk = idsOk && ids[i] != ids[j];
    }
    CHECK(idsOk);

    // A second copy of the first 12 champions: 37 units = bench 9 + board 28, completely full.
    std::vector<UnitId> secondCopies;
    for (std::size_t i = 0; i < 12; ++i) {
        auto res = r.Add(&champs[i]);
        CHECK(res.added && res.merges.empty());
        secondCopies.push_back(res.unit.id);
    }
    CHECK(r.Count() == 37 && r.BenchCount() == 9 && r.BoardCount() == 28);
    CHECK(r.CheckInvariants());

    // Full: a brand-new champion is rejected and nothing changes...
    CHECK(!r.CanAdd(&champs[20]));
    auto rejected = r.Add(&champs[20]);
    CHECK(!rejected.added && r.Count() == 37);
    // ...but a third copy is welcome because it merges on arrival without needing a slot.
    CHECK(r.CanAdd(&champs[0]));
    auto merged = r.Add(&champs[0]);
    CHECK(merged.added && merged.merges.size() == 1);
    CHECK(merged.unit.location == LocationType::None);  // it never occupied a cell
    CHECK(r.Count() == 36);
    CHECK(merged.merges[0].upgraded.starLevel == 2);
    // Copy #1 sat on the bench (slot 0), copy #2 on the board. The board copy survives.
    CHECK(merged.merges[0].upgraded.id == secondCopies[0]);
    CHECK(merged.merges[0].upgraded.location == LocationType::Board);
    const std::array<UnitId, 2> consumed = merged.merges[0].consumed;
    CHECK((consumed[0] == ids[0] && consumed[1] == merged.unit.id) || (consumed[1] == ids[0] && consumed[0] == merged.unit.id));
    CHECK(r.Find(ids[0]) == nullptr && r.BenchAt(0) == nullptr);  // the bench copy is gone, its slot free
    CHECK(r.BenchCount() == 8 && r.CheckInvariants());
}

static void TestMoves() {
    auto db = MakeDb();
    const auto& c = db->All();
    UnitRoster r(0);
    const UnitId a = r.Add(&c[0]).unit.id;  // bench 0
    const UnitId b = r.Add(&c[1]).unit.id;  // bench 1
    const UnitId d = r.Add(&c[2]).unit.id;  // bench 2
    std::vector<UnitMove> moves;

    // Bench -> empty board cell.
    CHECK(r.Move(a, LocationType::Board, 3, 2, moves) == ActionResult::Ok);
    CHECK(moves.size() == 1 && moves[0].unit.id == a);
    CHECK(moves[0].fromLocation == LocationType::Bench && moves[0].fromX == 0 && moves[0].fromY == 0);
    CHECK(moves[0].unit.location == LocationType::Board && moves[0].unit.x == 3 && moves[0].unit.y == 2);
    CHECK(r.BenchAt(0) == nullptr && r.BoardAt(3, 2) && r.BoardAt(3, 2)->id == a);
    CHECK(r.BoardCount() == 1 && r.BenchCount() == 2 && r.CheckInvariants());

    // Board -> empty bench slot.
    CHECK(r.Move(a, LocationType::Bench, 8, 0, moves) == ActionResult::Ok);
    CHECK(r.BenchAt(8) && r.BenchAt(8)->id == a && r.BoardAt(3, 2) == nullptr && r.CheckInvariants());

    // Swap bench <-> board (both units report a move).
    CHECK(r.Move(b, LocationType::Board, 0, 0, moves) == ActionResult::Ok);
    CHECK(r.Move(d, LocationType::Board, 0, 0, moves) == ActionResult::Ok);  // occupied by b -> swap
    CHECK(moves.size() == 2);
    CHECK(moves[0].unit.id == d && moves[0].unit.location == LocationType::Board);
    CHECK(moves[1].unit.id == b && moves[1].unit.location == LocationType::Bench && moves[1].unit.x == 2);
    CHECK(moves[1].fromLocation == LocationType::Board);
    CHECK(r.BoardAt(0, 0)->id == d && r.BenchAt(2)->id == b && r.CheckInvariants());
    CHECK(r.BoardCount() == 1 && r.BenchCount() == 2);  // population unchanged by a swap

    // Swap bench <-> bench and board <-> board.
    CHECK(r.Move(b, LocationType::Bench, 8, 0, moves) == ActionResult::Ok);  // occupied by a
    CHECK(r.BenchAt(8)->id == b && r.BenchAt(2)->id == a);
    CHECK(r.Move(a, LocationType::Board, 6, 3, moves) == ActionResult::Ok);
    CHECK(r.Move(a, LocationType::Board, 0, 0, moves) == ActionResult::Ok);  // occupied by d
    CHECK(r.BoardAt(0, 0)->id == a && r.BoardAt(6, 3)->id == d && r.CheckInvariants());

    // Moving onto yourself is a quiet no-op.
    CHECK(r.Move(a, LocationType::Board, 0, 0, moves) == ActionResult::Ok && moves.empty());

    // Invalid targets and units are rejected without changing anything.
    CHECK(r.Move(a, LocationType::Bench, 9, 0, moves) == ActionResult::InvalidSlot);
    CHECK(r.Move(a, LocationType::Bench, -1, 0, moves) == ActionResult::InvalidSlot);
    CHECK(r.Move(a, LocationType::Bench, 0, 1, moves) == ActionResult::InvalidSlot);
    CHECK(r.Move(a, LocationType::Board, 7, 0, moves) == ActionResult::InvalidSlot);
    CHECK(r.Move(a, LocationType::Board, 0, 4, moves) == ActionResult::InvalidSlot);
    CHECK(r.Move(a, LocationType::Board, 0, -1, moves) == ActionResult::InvalidSlot);
    CHECK(r.Move(a, LocationType::None, 0, 0, moves) == ActionResult::InvalidSlot);
    CHECK(r.Move(kInvalidUnitId, LocationType::Bench, 0, 0, moves) == ActionResult::InvalidUnit);
    CHECK(r.Move(0x7777, LocationType::Bench, 0, 0, moves) == ActionResult::InvalidUnit);
    CHECK(moves.empty() && r.BoardAt(0, 0)->id == a && r.CheckInvariants());
}

static void TestBoardCapacity() {
    auto db = MakeDb();
    const auto& c = db->All();
    UnitRoster r(0);
    r.SetBoardCapacity(1);
    const UnitId a = r.Add(&c[0]).unit.id;
    const UnitId b = r.Add(&c[1]).unit.id;
    const UnitId d = r.Add(&c[2]).unit.id;
    std::vector<UnitMove> moves;

    CHECK(r.Move(a, LocationType::Board, 0, 0, moves) == ActionResult::Ok);
    CHECK(r.Move(b, LocationType::Board, 1, 0, moves) == ActionResult::BoardFull);  // would be a 2nd fielded unit
    CHECK(r.BoardCount() == 1 && r.BenchAt(1)->id == b);
    CHECK(r.Move(b, LocationType::Board, 0, 0, moves) == ActionResult::Ok);          // swapping is fine
    CHECK(r.Move(b, LocationType::Board, 5, 3, moves) == ActionResult::Ok);          // board -> board is fine
    CHECK(r.Move(b, LocationType::Bench, 0, 0, moves) == ActionResult::Ok);          // board now empty (a is on the bench)
    CHECK(r.BoardCount() == 0);
    CHECK(r.Move(a, LocationType::Board, 0, 0, moves) == ActionResult::Ok);
    CHECK(r.Move(d, LocationType::Board, 2, 2, moves) == ActionResult::BoardFull);   // a holds the only slot
    r.SetBoardCapacity(2);
    CHECK(r.Move(d, LocationType::Board, 2, 2, moves) == ActionResult::Ok);
    CHECK(r.CheckInvariants());

    // Auto-placement honours the cap too: with the bench full, a new unit needs a board slot.
    UnitRoster full(1);
    full.SetBoardCapacity(1);
    for (int i = 0; i < 10; ++i) CHECK(full.Add(&c[static_cast<std::size_t>(i)]).added);  // 9 bench + 1 board
    CHECK(full.BoardCount() == 1);
    CHECK(!full.CanAdd(&c[10]));
    full.SetBoardCapacity(2);
    CHECK(full.CanAdd(&c[10]) && full.Add(&c[10]).added && full.BoardCount() == 2);
}

static void TestMergeRules() {
    auto db = MakeDb();
    const auto& c = db->All();
    UnitRoster r(0);

    // Two of one champion never merge; different champions never mix.
    CHECK(r.Add(&c[0]).merges.empty());
    CHECK(r.Add(&c[0]).merges.empty());
    CHECK(r.Add(&c[1]).merges.empty());
    CHECK(r.CountOf(&c[0], 1) == 2 && r.CountOf(&c[1], 1) == 1);

    // Third copy: three 1-stars become ONE 2-star.
    auto third = r.Add(&c[0]);
    CHECK(third.merges.size() == 1);
    CHECK(third.merges[0].previousStarLevel == 1 && third.merges[0].upgraded.starLevel == 2);
    CHECK(r.CountOf(&c[0], 1) == 0 && r.CountOf(&c[0], 2) == 1);
    CHECK(r.Count() == 2);  // the 2-star + the lone c[1]
    // All three copies were on the bench (slots 0,1,3): the lowest slot survives.
    CHECK(third.merges[0].upgraded.location == LocationType::Bench && third.merges[0].upgraded.x == 0);
    CHECK(r.CheckInvariants());

    // Different star levels never mix: a 2-star plus a fresh 1-star do nothing.
    CHECK(r.Add(&c[0]).merges.empty());
    CHECK(r.CountOf(&c[0], 1) == 1 && r.CountOf(&c[0], 2) == 1);

    // Cascade: keep feeding 1-stars. Nine total copies -> a single 3-star, via three 2-stars.
    UnitRoster cas(0);
    int mergeCount = 0;
    for (int copy = 1; copy <= 9; ++copy) {
        auto res = cas.Add(&c[5]);
        mergeCount += static_cast<int>(res.merges.size());
        if (copy == 9) CHECK(res.merges.size() == 2);  // 3rd 2-star completes -> immediate 3-star
        CHECK(cas.CheckInvariants());
    }
    CHECK(mergeCount == 4);
    CHECK(cas.Count() == 1 && cas.Units()[0].starLevel == 3);

    // Three-stars are the ceiling: they never merge further, even in threes.
    for (int i = 0; i < 3; ++i) CHECK(cas.Add(&c[5], 3).merges.empty());
    CHECK(cas.CountOf(&c[5], 3) == 4 && cas.CheckInvariants());

    // Star-2 additions merge with other 2-stars (e.g. an award that hands out a 2-star).
    UnitRoster up(0);
    up.Add(&c[7], 2);
    up.Add(&c[7], 2);
    auto res = up.Add(&c[7], 2);
    CHECK(res.merges.size() == 1 && res.merges[0].upgraded.starLevel == 3 && up.Count() == 1);
}

static void TestMergeThroughShop() {
    // One tier-1 champion only, so the level-1 shop always offers it and we control what we buy.
    auto db = ChampionDatabase::Create({Def(1, "Solo", 1)});
    TestGameConfig cfg;
    SharedChampionPool pool(*db, cfg.pool);  // 29 copies
    EventLog log;
    PlayerState p(0, cfg.player, cfg.shop, pool, 42, &log);
    const std::vector<const PlayerState*> all = {&p};
    p.AddGold(100);

    CHECK(p.Shop().TryReroll() == ActionResult::Ok);  // 98 gold, 5 copies checked out
    CHECK(p.Shop().TryBuy(0) == ActionResult::Ok);
    CHECK(p.Shop().TryBuy(1) == ActionResult::Ok);
    CHECK(p.Gold() == 96 && p.Roster().Count() == 2);
    CHECK(log.Count(UnitEvent::Merged) == 0);

    // The merging purchase costs exactly its own price; the merge itself is free.
    const int goldBefore = p.Gold();
    CHECK(p.Shop().TryBuy(2) == ActionResult::Ok);
    CHECK(p.Gold() == goldBefore - 1);
    CHECK(p.Roster().Count() == 1 && p.Roster().Units()[0].starLevel == 2);
    CHECK(PoolConserved(*db, pool, all));
    // 29 total = pool + 2 shop slots + 3 copies inside the 2-star
    CHECK(pool.Remaining(1) == 29 - 5);

    // Events: bought, bought, bought, merged -- in that order, with the merge naming both losses.
    CHECK(log.events.size() == 4);
    CHECK(log.events[0].kind == UnitEvent::Bought && log.events[0].number == 1);
    CHECK(log.events[2].kind == UnitEvent::Bought);
    CHECK(log.events[3].kind == UnitEvent::Merged && log.events[3].number == 2);
    CHECK(log.events[3].unit == log.events[0].unit);  // first copy survives
    CHECK(log.events[3].consumedA == log.events[1].unit && log.events[3].consumedB == log.events[2].unit);
    CHECK(p.Roster().Find(log.events[3].consumedA) == nullptr && p.Roster().Find(log.events[3].consumedB) == nullptr);

    // Keep buying until the cascade completes: the 9th copy makes a 3-star.
    CHECK(p.Shop().TryBuy(3) == ActionResult::Ok);
    CHECK(p.Shop().TryBuy(4) == ActionResult::Ok);  // 5 bought so far
    CHECK(p.Shop().TryReroll() == ActionResult::Ok);
    for (std::size_t slot = 0; slot < 4; ++slot) CHECK(p.Shop().TryBuy(slot) == ActionResult::Ok);  // 9 bought
    CHECK(p.Roster().Count() == 1 && p.Roster().Units()[0].starLevel == 3);
    CHECK(log.Count(UnitEvent::Bought) == 9 && log.Count(UnitEvent::Merged) == 4);
    CHECK(PoolConserved(*db, pool, all));
    CHECK(p.Roster().CheckInvariants());

    // Selling the 3-star pays 9 (nine 1-cost copies) and returns all nine to the pool.
    const int goldSelling = p.Gold();
    const UnitId threeStar = p.Roster().Units()[0].id;
    CHECK(p.SellUnit(threeStar) == ActionResult::Ok);
    CHECK(p.Gold() == goldSelling + 9);
    CHECK(p.Roster().Count() == 0);
    CHECK(PoolConserved(*db, pool, all));
    CHECK(log.events.back().kind == UnitEvent::Sold && log.events.back().number == 9 && log.events.back().unit == threeStar);
}

static void TestSellMergedValue() {
    auto db = ChampionDatabase::Create({Def(7, "Solo3", 3)});  // 18 copies
    TestGameConfig cfg;
    SharedChampionPool pool(*db, cfg.pool);
    PlayerState p(0, cfg.player, cfg.shop, pool, 1);
    Rng rng(1);
    auto draw = [&](int n) {
        const ChampionDefinition* d = nullptr;
        for (int i = 0; i < n; ++i) d = pool.DrawFromTier(3, rng);
        return d;
    };

    // Three 1-stars -> 2-star, worth 3*3 - 1 = 8. The player never paid for the merge; the value
    // simply reflects the three copies inside.
    const ChampionDefinition* def = draw(3);
    for (int i = 0; i < 3; ++i) CHECK(p.AcquireUnit(def, 3) == ActionResult::Ok);
    CHECK(p.Roster().Count() == 1 && p.Roster().Units()[0].starLevel == 2 && pool.Remaining(7) == 15);
    CHECK(p.SellUnit(p.Roster().Units()[0].id) == ActionResult::Ok);
    CHECK(p.Gold() == 8 && pool.Remaining(7) == 18);

    // Nine 1-stars -> 3-star, worth 9*3 - 1 = 26; all 9 copies return.
    draw(9);
    for (int i = 0; i < 9; ++i) CHECK(p.AcquireUnit(def, 3) == ActionResult::Ok);
    CHECK(p.Roster().Count() == 1 && p.Roster().Units()[0].starLevel == 3 && pool.Remaining(7) == 9);
    CHECK(p.SellUnit(p.Roster().Units()[0].id) == ActionResult::Ok);
    CHECK(p.Gold() == 8 + 26 && pool.Remaining(7) == 18);
}

static void TestBenchFullAndBoardCapThroughShop() {
    auto db = MakeDb();
    TestGameConfig cfg;
    cfg.player.limitBoardToLevel = true;  // level 1 -> only 1 unit may be fielded
    SharedChampionPool pool(*db, cfg.pool);
    EventLog log;
    PlayerState p(0, cfg.player, cfg.shop, pool, 9, &log);

    // Fill the bench + the single allowed board cell with cost >= 2 champions (the level-1 shop
    // only sells cost 1, so nothing here can merge with what we buy).
    std::vector<const ChampionDefinition*> expensive;
    for (const auto& d : db->All()) {
        if (d.cost >= 2) expensive.push_back(&d);
    }
    for (int i = 0; i < 10; ++i) CHECK(p.AcquireUnit(expensive[static_cast<std::size_t>(i)]) == ActionResult::Ok);
    CHECK(p.Roster().BenchCount() == 9 && p.Roster().BoardCount() == 1);
    CHECK(p.Roster().BoardAt(0, 0) != nullptr);  // the 10th went to the board, per "bench full -> board"
    CHECK(p.AcquireUnit(expensive[10]) == ActionResult::RosterFull);

    p.AddGold(50);
    p.Shop().Refresh();
    const ChampionDefinition* offered = p.Shop().Slots()[0];
    CHECK(offered != nullptr);
    const int gold = p.Gold();
    CHECK(p.Shop().TryBuy(0) == ActionResult::RosterFull);  // rejected up front: no gold taken, slot kept
    CHECK(p.Gold() == gold && p.Shop().Slots()[0] == offered && p.Roster().Count() == 10);

    p.AddXp(2);  // level 2 -> two units may be fielded
    CHECK(p.Level() == 2);
    CHECK(p.Shop().TryBuy(0) == ActionResult::Ok);
    const UnitInstance* bought = p.Roster().BoardAt(1, 0);
    CHECK(bought && bought->champion == offered);
    CHECK(p.Gold() == gold - offered->cost);
}

static void TestRosterFullStillAllowsMergePurchase() {
    // Bench + board totally full, but the shop offers a 3rd copy of something owned: still buyable.
    auto db = ChampionDatabase::Create({Def(1, "Solo", 1)});
    TestGameConfig cfg;
    SharedChampionPool pool(*db, cfg.pool);
    PlayerState p(0, cfg.player, cfg.shop, pool, 3);
    p.AddGold(200);
    const ChampionDefinition* solo = db->Find(1);

    // Fill every cell with units of *other* (fake) champions so only Solo is relevant.
    std::vector<ChampionDefinition> fakes;
    for (ChampionId id = 100; id < 100 + 40; ++id) fakes.push_back(Def(id, "Filler", 2));
    auto fillerDb = ChampionDatabase::Create(fakes);
    // 35 distinct fillers + 2 Solo copies = 37 = bench 9 + board 28
    for (std::size_t i = 0; i < 35; ++i) CHECK(p.AcquireUnit(&fillerDb->All()[i]) == ActionResult::Ok);
    p.Shop().Refresh();  // 5 Solo copies out of the pool
    CHECK(p.Shop().TryBuy(0) == ActionResult::Ok);
    CHECK(p.Shop().TryBuy(1) == ActionResult::Ok);
    CHECK(p.Roster().Count() == 37);

    const int gold = p.Gold();
    CHECK(!p.CanAcquire(&fillerDb->All()[36]));                  // a new filler has nowhere to go
    CHECK(p.Shop().TryBuy(2) == ActionResult::Ok);               // Solo #3 merges on arrival
    CHECK(p.Gold() == gold - 1);
    CHECK(p.Roster().Count() == 36 && p.Roster().CountOf(solo, 2) == 1);
    CHECK(p.Roster().CheckInvariants());
}

static void TestUnitEventsThroughMatch() {
    auto db = ChampionDatabase::Create({Def(1, "Solo", 1)});
    TestGameConfig cfg;
    cfg.player.startingGold = 30;
    auto match = MatchManager::Create(cfg, *db, 5, nullptr);
    EventLog log;
    match->AddListener(&log);
    match->Start();
    while (match->Phase() != MatchPhase::Planning) match->Tick();

    CHECK(match->TryRerollShop(0) == ActionResult::Ok);
    for (std::size_t slot = 0; slot < 3; ++slot) CHECK(match->TryBuyShopUnit(0, slot) == ActionResult::Ok);
    CHECK(log.events.size() == 4 && log.events[3].kind == UnitEvent::Merged && log.events[3].player == 0);
    CHECK(match->VerifyPoolIntegrity() && match->VerifyRosterLayouts());

    const UnitId unit = match->Players().Get(0)->Roster().Units()[0].id;
    const std::size_t before = log.events.size();
    CHECK(match->TryMoveUnit(0, unit, LocationType::Board, 4, 1) == ActionResult::Ok);
    CHECK(log.events.size() == before + 1);
    const UnitEvent& moved = log.events.back();
    CHECK(moved.kind == UnitEvent::Moved && moved.unit == unit);
    CHECK(moved.fromLocation == LocationType::Bench && moved.toLocation == LocationType::Board && moved.toX == 4 && moved.toY == 1);
    CHECK(match->TryMoveUnit(0, unit, LocationType::Board, 4, 1) == ActionResult::Ok);  // no-op: no event
    CHECK(log.events.size() == before + 1);
    CHECK(match->TryMoveUnit(0, unit, LocationType::Board, 9, 9) == ActionResult::InvalidSlot);
    CHECK(match->TryMoveUnit(0, 12345, LocationType::Board, 0, 0) == ActionResult::InvalidUnit);
    CHECK(match->TryMoveUnit(200, unit, LocationType::Board, 0, 0) == ActionResult::InvalidPlayer);
    // Seat 1 cannot move (or sell) seat 0's unit: ids are only meaningful to their owner.
    CHECK(match->TryMoveUnit(1, unit, LocationType::Bench, 0, 0) == ActionResult::InvalidUnit);
    CHECK(match->TrySellUnit(1, unit) == ActionResult::InvalidUnit);

    CHECK(match->TrySellUnit(0, unit) == ActionResult::Ok);
    CHECK(log.events.back().kind == UnitEvent::Sold && log.events.back().number == 3);  // 2-star, 1-cost: 3 gold
    CHECK(match->VerifyPoolIntegrity() && match->VerifyRosterLayouts());

    // Combat: the bench stays open (the unit is gone, so these answer InvalidUnit rather than WrongPhase -- TestShopAndBenchDuringCombat has the rules).
    while (match->Phase() != MatchPhase::Combat) match->Tick();
    CHECK(match->TryMoveUnit(0, unit, LocationType::Bench, 0, 0) == ActionResult::InvalidUnit);
    CHECK(match->TrySellUnit(0, unit) == ActionResult::InvalidUnit);
    CHECK(match->TryPickGift(0, 0) == ActionResult::WrongPhase);   // (Mother Nature's gifts are for her phase only)
}

static void TestEliminationWithMergedUnits() {
    auto db = ChampionDatabase::Create({Def(1, "Solo", 1)});
    TestGameConfig cfg;
    SharedChampionPool pool(*db, cfg.pool);
    PlayerState p(0, cfg.player, cfg.shop, pool, 8);
    p.AddGold(100);
    p.Shop().TryReroll();
    for (std::size_t slot = 0; slot < 4; ++slot) p.Shop().TryBuy(slot);  // 3 merge to a 2-star, +1 loose; 1 slot left
    CHECK(p.Roster().Count() == 2);
    CHECK(pool.Remaining(1) == 29 - 5);
    p.Eliminate(3);
    CHECK(pool.Remaining(1) == 29);  // 2-star (3) + 1-star (1) + unbought slot (1) all back
    CHECK(p.Roster().Count() == 0 && p.Roster().CheckInvariants());
    CHECK(p.CanAcquire(db->Find(1)) == false);  // eliminated players can't receive units
    CHECK(p.AcquireUnit(db->Find(1)) == ActionResult::PlayerEliminated);
    CHECK(p.TryMoveUnit(1, LocationType::Bench, 0, 0) == ActionResult::PlayerEliminated);
}

class PhaseRecorder : public IMatchListener {
public:
    struct Entry { MatchPhase phase; int round; };
    std::vector<Entry> phases;
    std::vector<std::pair<PlayerId, int>> eliminations;
    PlayerId winner = kInvalidPlayerId;
    void OnPhaseChanged(MatchPhase, MatchPhase to, int round) override { phases.push_back({to, round}); }
    void OnPlayerEliminated(PlayerId p, int placement) override { eliminations.emplace_back(p, placement); }
    void OnMatchEnded(PlayerId w) override { winner = w; }
};

// Mother Nature data with only the simplest gifts (no items, no units), for tests that just need the phase to exist.
static const char* kTinyGiftsJson = R"({"version": 1, "options": 2, "tiers": [ { "id": 1, "name": "T", "fromStage": 1, "gifts": [
  {"id": 1, "name": "Gold", "type": "Gold", "amount": 5}, {"id": 2, "name": "Xp", "type": "Xp", "amount": 4}, {"id": 3, "name": "Heal", "type": "Heal", "amount": 3} ] } ]})";
static std::unique_ptr<MotherNatureDatabase> TinyGifts() {
    std::string err;
    auto db = w2f::LoadMotherNatureDatabaseFromJson(kTinyGiftsJson, nullptr, &err);
    if (!db) std::printf("  tiny Mother Nature data: %s\n", err.c_str());
    return db;
}

static void TestMatchFlowPhases() {
    auto db = MakeDb();
    auto gifts = TinyGifts();
    CHECK(gifts != nullptr);
    if (!gifts) return;
    TestGameConfig cfg;
    cfg.match.motherNatureTicks = 3;
    cfg.match.planningTicks = 5;
    cfg.match.combatTicks = 4;
    cfg.match.resolutionTicks = 2;
    cfg.match.motherNatureEveryRounds = 2;  // Mother Nature on rounds 2, 4, 6...
    cfg.player.startingGold = 10;

    auto match = MatchManager::Create(cfg, *db, 77, nullptr, nullptr, nullptr, nullptr, gifts.get());
    PhaseRecorder rec;
    match->AddListener(&rec);
    match->Start();

    // Round 1: Planning(5) Combat(4) Resolution(2); round 2 opens with Mother Nature(3): nobody picks, so it times out; round 3 is plain again.
    const int ticksForTwoRounds = (5 + 4 + 2) + (3 + 5 + 4 + 2);
    CHECK(match->TicksRemainingInPhase() == 5);
    for (int i = 0; i < ticksForTwoRounds + 1; ++i) match->Tick();

    std::vector<std::pair<MatchPhase, int>> expected = {
        {MatchPhase::Planning, 1},   {MatchPhase::Combat, 1},   {MatchPhase::Resolution, 1},
        {MatchPhase::MotherNature, 2}, {MatchPhase::Planning, 2}, {MatchPhase::Combat, 2},
        {MatchPhase::Resolution, 2}, {MatchPhase::Planning, 3},
    };
    CHECK(rec.phases.size() == expected.size());
    for (std::size_t i = 0; i < expected.size() && i < rec.phases.size(); ++i) {
        CHECK(rec.phases[i].phase == expected[i].first);
        CHECK(rec.phases[i].round == expected[i].second);
    }

    // Action gating + income timing (fresh match, walk to Planning).
    auto m2 = MatchManager::Create(cfg, *db, 77, nullptr, nullptr, nullptr, nullptr, gifts.get());
    m2->Start();
    // Round 1 income: base 2 + interest(10 gold -> 1) = 13 total
    CHECK(m2->Players().Get(0)->Gold() == 13);
    CHECK(m2->Phase() == MatchPhase::Planning);   // round 1 is not one of Mother Nature's: it opens with the shop
    CHECK(m2->Players().Get(0)->Shop().Slots()[0] != nullptr);  // shop stocked on entering Planning
    CHECK(m2->TryRerollShop(200) == ActionResult::InvalidPlayer);
    CHECK(m2->TryBuyXp(0) == ActionResult::Ok);
    CHECK(m2->TryRerollShop(0) == ActionResult::Ok);
    CHECK(m2->Players().Get(0)->Gold() == 13 - 4 - 2);
    for (int i = 0; i < 5; ++i) m2->Tick();
    CHECK(m2->Phase() == MatchPhase::Combat);
    CHECK(m2->TryRerollShop(0) == ActionResult::Ok);   // the shop stays open in Combat (7 gold left)
    CHECK(m2->TryPickGift(0, 0) == ActionResult::WrongPhase);
    CHECK(m2->CurrentMatchups().size() == 4);
    CHECK(m2->VerifyPoolIntegrity());
}

static void TestMatchups() {
    auto db = MakeDb();
    TestGameConfig cfg;
    cfg.match.playerCount = 5;  // odd => one ghost fight
    auto match = MatchManager::Create(cfg, *db, 5, nullptr);
    match->Start();
    while (match->Phase() != MatchPhase::Combat) match->Tick();
    const auto& fights = match->CurrentMatchups();
    CHECK(fights.size() == 3);
    int ghosts = 0;
    bool seen[kMaxPlayers] = {};
    bool eachHomeOnce = true;
    for (const Matchup& m : fights) {
        ghosts += m.awayIsGhost ? 1 : 0;
        eachHomeOnce = eachHomeOnce && !seen[m.home];
        seen[m.home] = true;
        if (!m.awayIsGhost) {
            eachHomeOnce = eachHomeOnce && !seen[m.away];
            seen[m.away] = true;
        }
    }
    CHECK(ghosts == 1);
    CHECK(eachHomeOnce);
    for (int i = 0; i < 5; ++i) CHECK(seen[i]);
}

static void TestFullMatchDeterminismAndIntegrity() {
    auto db = MakeDb();
    const MatchRun a = PlayFullMatch(*db, 2024);
    const MatchRun b = PlayFullMatch(*db, 2024);
    const MatchRun c = PlayFullMatch(*db, 2025);

    CHECK(a.finished);
    CHECK(a.integrityHeld);
    CHECK(c.integrityHeld);
    CHECK(a.layoutsHeld && c.layoutsHeld);
    // The bots really did exercise every unit operation (otherwise this test proves little).
    CHECK(a.bought > 0 && a.sold > 0 && a.moved > 0 && a.merged > 0);
    CHECK(a.bought == b.bought && a.sold == b.sold && a.moved == b.moved && a.merged == b.merged);
    CHECK(a.winner != kInvalidPlayerId);
    // Same seed + same inputs => the exact same state on every single tick.
    CHECK(a.hashes == b.hashes);
    CHECK(a.winner == b.winner && a.rounds == b.rounds);
    // Different seed => a different match.
    CHECK(a.hashes != c.hashes);
    std::printf("  full match: %d rounds, %zu ticks, winner seat %d; unit events: %d bought, %d merged, %d moved, %d sold\n",
                a.rounds, a.hashes.size(), a.winner, a.bought, a.merged, a.moved, a.sold);
}

static void TestEliminationPlacements() {
    auto db = MakeDb();
    TestGameConfig cfg;
    cfg.match.playerCount = 4;
    cfg.match.motherNatureTicks = cfg.match.planningTicks = cfg.match.combatTicks = cfg.match.resolutionTicks = 1;
    cfg.player.startingHealth = 10;

    // Seat 0 always beats its opponent for 6 damage; everyone else stays alive until hit twice.
    class Bully : public ICombatSimulator {
    public:
        std::vector<CombatOutcome> Simulate(const CombatContext& ctx) override {
            std::vector<CombatOutcome> out;
            for (const Matchup& m : ctx.matchups) {
                CombatOutcome outcome;
                outcome.matchup = m;
                outcome.winner = CombatWinner::Home;
                outcome.winnerSurvivors = 4;
                out.push_back(outcome);
            }
            return out;
        }
    };
    auto match = MatchManager::Create(cfg, *db, 11, std::make_unique<Bully>());
    PhaseRecorder rec;
    match->AddListener(&rec);
    match->Start();
    for (int i = 0; i < 1000 && !match->IsFinished(); ++i) match->Tick();

    CHECK(match->IsFinished());
    CHECK(rec.winner == match->Winner());
    CHECK(match->Winner() != kInvalidPlayerId);
    CHECK(match->Players().Get(match->Winner())->Placement() == 1);
    // Every seat got a unique placement 1..4.
    bool used[5] = {};
    for (int i = 0; i < 4; ++i) {
        const int place = match->Players().Get(static_cast<PlayerId>(i))->Placement();
        CHECK(place >= 1 && place <= 4 && !used[place]);
        if (place >= 1 && place <= 4) used[place] = true;
    }
    CHECK(match->VerifyPoolIntegrity());
    // Eliminated players hold nothing: the whole pool is back except copies held by survivors.
    const PlayerState* w = match->Players().Get(match->Winner());
    int held = 0;
    for (const UnitInstance& u : w->Roster().Units()) held += SharedChampionPool::CopiesForStarLevel(u.starLevel);
    for (auto* s : w->Shop().Slots()) held += s ? 1 : 0;
    CHECK(TotalRemaining(match->Pool()) == 5 * (29 + 22 + 18 + 12 + 10) - held);
}

// ==== Phase 3: hex geometry, pathfinding, combat, bots =======================================

static std::vector<HexCoord> AllArenaHexes() {
    std::vector<HexCoord> all;
    for (int y = 0; y < kArenaRows; ++y) {
        for (int x = 0; x < kArenaColumns; ++x) all.push_back({x, y});
    }
    return all;
}

static void TestHexDistanceAndNeighbors() {
    // Hand-checked values on the odd-r layout.
    CHECK(hex::Distance({0, 0}, {0, 0}) == 0);
    CHECK(hex::Distance({0, 0}, {3, 0}) == 3);
    CHECK(hex::Distance({0, 0}, {0, 1}) == 1);  // even row: SE neighbour is (x, y+1)
    CHECK(hex::Distance({0, 1}, {0, 0}) == 1);  // odd row: NW neighbour is (x, y-1)
    CHECK(hex::Distance({0, 1}, {1, 0}) == 1);  // odd row: NE neighbour is (x+1, y-1)
    CHECK(hex::Distance({1, 0}, {0, 1}) == 1);
    CHECK(hex::Distance({0, 0}, {1, 1}) == 2);
    CHECK(hex::Distance({0, 0}, {6, 7}) == 10);  // 7 rows down cover 3.5 columns; 2.5 more cost 3
    CHECK(hex::Distance({0, 0}, {0, 7}) == 7);

    // Axial round trip.
    for (int y = -3; y < 12; ++y) {
        for (int x = -3; x < 12; ++x) {
            const HexCoord c{x, y};
            CHECK(hex::FromAxial(hex::ToAxial(c)) == c);
        }
    }

    // The distance formula must agree with walking the neighbour table: BFS on a big open grid.
    const int N = 41;
    for (HexCoord src : {HexCoord{20, 20}, HexCoord{20, 21}, HexCoord{15, 18}}) {
        std::vector<int> dist(static_cast<std::size_t>(N * N), -1);
        std::deque<HexCoord> q;
        dist[static_cast<std::size_t>(src.y * N + src.x)] = 0;
        q.push_back(src);
        while (!q.empty()) {
            const HexCoord c = q.front();
            q.pop_front();
            std::array<HexCoord, hex::kDirections> nb;
            const int n = hex::Neighbors(c, N, N, nb);
            for (int i = 0; i < n; ++i) {
                const std::size_t idx = static_cast<std::size_t>(nb[static_cast<std::size_t>(i)].y * N + nb[static_cast<std::size_t>(i)].x);
                if (dist[idx] < 0) {
                    dist[idx] = dist[static_cast<std::size_t>(c.y * N + c.x)] + 1;
                    q.push_back(nb[static_cast<std::size_t>(i)]);
                }
            }
        }
        bool allMatch = true;
        for (int y = 10; y < 31; ++y) {
            for (int x = 10; x < 31; ++x) allMatch = allMatch && dist[static_cast<std::size_t>(y * N + x)] == hex::Distance(src, {x, y});
        }
        CHECK(allMatch);
    }

    // Neighbour structure: symmetric, all at distance 1, six of them in the open.
    bool symmetric = true, unitDistance = true, sixInOpen = true;
    for (int y = 3; y < 30; ++y) {
        for (int x = 3; x < 30; ++x) {
            std::array<HexCoord, hex::kDirections> nb;
            sixInOpen = sixInOpen && hex::Neighbors({x, y}, 41, 41, nb) == 6;
            for (int d = 0; d < hex::kDirections; ++d) {
                const HexCoord m = hex::Neighbor({x, y}, d);
                unitDistance = unitDistance && hex::Distance({x, y}, m) == 1;
                bool back = false;
                for (int e = 0; e < hex::kDirections; ++e) back = back || hex::Neighbor(m, e) == HexCoord{x, y};
                symmetric = symmetric && back;
            }
        }
    }
    CHECK(symmetric && unitDistance && sixInOpen);

    // Edges and corners of the arena.
    std::array<HexCoord, hex::kDirections> nb;
    CHECK(hex::Neighbors({0, 0}, kArenaColumns, kArenaRows, nb) == 2);  // E, SE
    CHECK(nb[0] == HexCoord{1, 0} && nb[1] == HexCoord{0, 1});
    CHECK(hex::Neighbors({0, 1}, kArenaColumns, kArenaRows, nb) == 5);  // odd row, left edge
    CHECK(hex::Neighbors({6, 1}, kArenaColumns, kArenaRows, nb) == 3);  // odd row, right edge: only W, NW, SW
    CHECK(hex::Neighbors({3, 3}, kArenaColumns, kArenaRows, nb) == 6);
    // First direction is always East, and order is fixed.
    CHECK(hex::Neighbor({3, 3}, 0) == HexCoord{4, 3});
    CHECK(hex::Neighbor({3, 3}, 3) == HexCoord{2, 3});
    // Odd row 3: NE=(4,2) NW=(3,2) SW=(3,4) SE=(4,4)
    CHECK(hex::Neighbor({3, 3}, 1) == HexCoord{4, 2} && hex::Neighbor({3, 3}, 2) == HexCoord{3, 2});
    CHECK(hex::Neighbor({3, 3}, 4) == HexCoord{3, 4} && hex::Neighbor({3, 3}, 5) == HexCoord{4, 4});
}

static void TestBoardToArenaMapping() {
    // Home keeps coordinates; Away is the board rotated 180 degrees.
    CHECK(BoardToArena(2, 1, ArenaSide::Home) == HexCoord{2, 1});
    CHECK(BoardToArena(0, 0, ArenaSide::Away) == HexCoord{6, 7});
    CHECK(BoardToArena(6, 3, ArenaSide::Away) == HexCoord{0, 4});

    bool inBounds = true, homeInTop = true, awayInBottom = true, isometry = true;
    for (int y1 = 0; y1 < kBoardRows; ++y1) {
        for (int x1 = 0; x1 < kBoardColumns; ++x1) {
            const HexCoord h = BoardToArena(x1, y1, ArenaSide::Home);
            const HexCoord a = BoardToArena(x1, y1, ArenaSide::Away);
            inBounds = inBounds && hex::InBounds(h, kArenaColumns, kArenaRows) && hex::InBounds(a, kArenaColumns, kArenaRows);
            homeInTop = homeInTop && h.y < kBoardRows;
            awayInBottom = awayInBottom && a.y >= kBoardRows;
            for (int y2 = 0; y2 < kBoardRows; ++y2) {
                for (int x2 = 0; x2 < kBoardColumns; ++x2) {
                    // A formation must look identical to both sides: every pairwise distance survives.
                    const int d = hex::Distance({x1, y1}, {x2, y2});
                    isometry = isometry && hex::Distance(h, BoardToArena(x2, y2, ArenaSide::Home)) == d &&
                               hex::Distance(a, BoardToArena(x2, y2, ArenaSide::Away)) == d;
                }
            }
        }
    }
    CHECK(inBounds && homeInTop && awayInBottom && isometry);

    // The two front rows meet in the middle: some pair is adjacent, and no back-row unit is.
    int minFront = 99, minBack = 99;
    for (int x1 = 0; x1 < kBoardColumns; ++x1) {
        for (int x2 = 0; x2 < kBoardColumns; ++x2) {
            minFront = std::min(minFront, hex::Distance(BoardToArena(x1, kBoardRows - 1, ArenaSide::Home),
                                                        BoardToArena(x2, kBoardRows - 1, ArenaSide::Away)));
            minBack = std::min(minBack, hex::Distance(BoardToArena(x1, 0, ArenaSide::Home),
                                                      BoardToArena(x2, 0, ArenaSide::Away)));
        }
    }
    CHECK(minFront == 1);
    CHECK(minBack == 7);
}

static void TestPathfinding() {
    HexGrid grid(kArenaColumns, kArenaRows);
    HexPathfinder pf(kArenaColumns, kArenaRows);
    std::vector<HexCoord> path;

    // Open grid: the path is as long as the distance, each step is a neighbour, and it ends at the goal.
    bool lengthsOk = true, stepsOk = true;
    const auto all = AllArenaHexes();
    for (HexCoord a : all) {
        for (HexCoord b : all) {
            const bool found = pf.FindPath(grid, a, b, path);
            lengthsOk = lengthsOk && found && static_cast<int>(path.size()) == hex::Distance(a, b);
            HexCoord prev = a;
            for (HexCoord step : path) {
                stepsOk = stepsOk && hex::Distance(prev, step) == 1;
                prev = step;
            }
            stepsOk = stepsOk && prev == b;
        }
    }
    CHECK(lengthsOk && stepsOk);

    // Start == goal: found, empty path (even if the start hex is "blocked" by the walker itself).
    grid.SetBlocked({2, 2}, true);
    CHECK(pf.FindPath(grid, {2, 2}, {2, 2}, path) && path.empty());
    // A blocked goal, or one off the grid, is unreachable.
    CHECK(!pf.FindPath(grid, {0, 0}, {2, 2}, path) && path.empty());
    CHECK(!pf.FindPath(grid, {0, 0}, {9, 9}, path));
    grid.SetBlocked({2, 2}, false);

    // A wall with one gap forces a detour that never touches a blocked hex.
    for (int x = 0; x < kArenaColumns; ++x) {
        if (x != 6) grid.SetBlocked({x, 3}, true);  // row 3 blocked except the far-right gap
    }
    CHECK(pf.FindPath(grid, {0, 0}, {0, 6}, path));
    CHECK(static_cast<int>(path.size()) > hex::Distance({0, 0}, {0, 6}));
    bool avoidsWall = true, throughGap = false;
    for (HexCoord step : path) {
        avoidsWall = avoidsWall && !grid.IsBlocked(step);
        throughGap = throughGap || (step.y == 3 && step.x == 6);
    }
    CHECK(avoidsWall && throughGap);

    // Close the gap: unreachable, and it says so.
    grid.SetBlocked({6, 3}, true);
    CHECK(!pf.FindPath(grid, {0, 0}, {0, 6}, path) && path.empty());
    grid.Clear();

    // Same query twice gives the same path (fixed expansion order).
    std::vector<HexCoord> again;
    pf.FindPath(grid, {0, 0}, {5, 6}, path);
    pf.FindPath(grid, {0, 0}, {5, 6}, again);
    CHECK(path == again);

    // Path-to-range: the target's hex is occupied, so we stop adjacent to it.
    grid.SetBlocked({3, 4}, true);
    CHECK(pf.FindPathToRange(grid, {3, 0}, {3, 4}, 1, path));
    CHECK(!path.empty() && hex::Distance(path.back(), {3, 4}) == 1 && !grid.IsBlocked(path.back()));
    CHECK(static_cast<int>(path.size()) == hex::Distance({3, 0}, {3, 4}) - 1);
    // Ranged: stops as soon as within 3.
    CHECK(pf.FindPathToRange(grid, {3, 0}, {3, 4}, 3, path));
    CHECK(hex::Distance(path.back(), {3, 4}) == 3 && static_cast<int>(path.size()) == hex::Distance({3, 0}, {3, 4}) - 3);
    // Already in range: found, nothing to walk.
    CHECK(pf.FindPathToRange(grid, {3, 3}, {3, 4}, 1, path) && path.empty());
    // A target completely fenced in by blocked hexes cannot be reached in melee.
    std::array<HexCoord, hex::kDirections> nb;
    const int n = hex::Neighbors({3, 4}, kArenaColumns, kArenaRows, nb);
    for (int i = 0; i < n; ++i) grid.SetBlocked(nb[static_cast<std::size_t>(i)], true);
    CHECK(!pf.FindPathToRange(grid, {0, 0}, {3, 4}, 1, path));
}

// ---- Combat helpers ----------------------------------------------------------------------

static ChampionDefinition Fighter(ChampionId id, int hp, int armor, int damage, int speedMilli = 1000, int range = 1) {
    ChampionDefinition d = Def(id, "Fighter", 1);
    d.stats.maxHp = {{hp, hp, hp}};
    d.stats.armor = {{armor, armor, armor}};
    d.stats.attackDamage = {{damage, damage, damage}};
    d.stats.attackSpeedMilli = speedMilli;
    d.stats.attackRange = range;
    return d;
}

// ==== Phase 4: abilities, mana, statuses ====================================================

// ---- helpers ----
static AbilityEffect Eff(TargetSpec target, EffectPayload payload, int delay = 0) {
    AbilityEffect e;
    e.target = target;
    e.delayTicks = delay;
    e.payload = std::move(payload);
    return e;
}

static ShieldEffect Shld(int amount, int duration, int reduction = 0) {
    ShieldEffect s;
    s.amount = FlatAmount(Same(amount));
    s.duration = FlatAmount(Same(duration));
    s.damageReductionPercent = Same(reduction);
    return s;
}
static StatusEffect Stat(StatusType type, int duration, int percent = 0) {
    StatusEffect s;
    s.status = type;
    s.duration = FlatAmount(Same(duration));
    s.percent = Same(percent);
    return s;
}

static void TestAbilityDataIsPureData() {
    std::string error;
    auto db = w2f::LoadChampionDatabaseFromFile(sample::LegacyRosterPath(), &error);
    CHECK(db != nullptr);
    if (!db) std::printf("  %s\n", error.c_str());
    CHECK(db && db->All().size() == 5);

    // Alesk: nothing but a Shield primitive -- 20% max HP, 45 ticks, damage reduction 5/8/15%.
    const ChampionDefinition alesk = Legacy(kChampionAlesk);
    CHECK(alesk.ability.trigger == CastTrigger::Mana && alesk.stats.maxMana == 50 && alesk.ability.effects.size() == 1);   // the frozen fixture, mana on the 100-scale
    const auto* shield = std::get_if<ShieldEffect>(&alesk.ability.effects[0].payload);
    CHECK(shield && alesk.ability.effects[0].target.mode == TargetMode::Self);
    CHECK(shield && shield->amount.terms.size() == 1 && shield->amount.terms[0].source == StatSource::SelfMaxHp &&
          shield->amount.terms[0].percent == Same(20));
    CHECK(shield && shield->duration.flat == Same(45) && shield->damageReductionPercent == StarValue({{5, 8, 15}}));

    // Baira: no mana; every 5th attack; a stacking burn on everything within 3 hexes of the target.
    const ChampionDefinition baira = Legacy(kChampionBaira);
    CHECK(baira.stats.maxMana == 0 && baira.ability.trigger == CastTrigger::EveryNthAttack && baira.ability.attackCount == 5);
    const auto* burn = std::get_if<DotEffect>(&baira.ability.effects[0].payload);
    CHECK(burn && burn->stackBonusPercent == StarValue({{25, 35, 45}}) && burn->intervalTicks == 30);
    CHECK(baira.ability.effects[0].target.mode == TargetMode::AreaAroundTarget && baira.ability.effects[0].target.radius == 3 &&
          baira.ability.effects[0].target.includeCenter);

    // Cyla: rocket keeps her attacking (no lock); main hit + 63% splash, both can crit.
    const ChampionDefinition cyla = Legacy(kChampionCyla);
    CHECK(cyla.ability.castLockTicks == 0 && cyla.ability.effects.size() == 2);
    const auto* splash = std::get_if<DamageEffect>(&cyla.ability.effects[1].payload);
    CHECK(splash && splash->multiplierPercent == 63 && splash->canCrit && !cyla.ability.effects[1].target.includeCenter);
    CHECK(cyla.stats.critChance == StarValue({{15, 25, 50}}));

    // Dyno: every 3rd attack, a shield and an attack-damage debuff.
    const ChampionDefinition dyno = Legacy(kChampionDyno);
    CHECK(dyno.ability.attackCount == 3 && dyno.ability.effects.size() == 2);
    CHECK(std::holds_alternative<ShieldEffect>(dyno.ability.effects[0].payload));
    const auto* weaken = std::get_if<StatusEffect>(&dyno.ability.effects[1].payload);
    CHECK(weaken && weaken->status == StatusType::AttackDamage && weaken->percent == Same(-10));

    // Faire: spread basic attacks, mana cast with a damage + two stuns, and a cast on death.
    const ChampionDefinition faire = Legacy(kChampionFaire);
    CHECK(faire.ability.castOnDeath && faire.stats.attackSpreadTicks == 30 && faire.ability.effects.size() == 3);
    const auto* adjacentStun = std::get_if<StatusEffect>(&faire.ability.effects[2].payload);
    CHECK(adjacentStun && adjacentStun->status == StatusType::Stun && adjacentStun->multiplierPercent == 60);

    // Bad data is rejected with a reason instead of misbehaving later.
    auto bad = [&](std::function<void(ChampionDefinition&)> mutate) {
        ChampionDefinition d = Legacy(kChampionAlesk);
        mutate(d);
        std::string why;
        const bool rejected = ChampionDatabase::Create({d}, &why) == nullptr && !why.empty();
        return rejected;
    };
    CHECK(bad([](ChampionDefinition& d) { d.stats.maxMana = 0; }));                       // mana trigger without mana
    CHECK(bad([](ChampionDefinition& d) { d.ability.effects.clear(); }));                 // ability that does nothing
    CHECK(bad([](ChampionDefinition& d) { d.ability.trigger = CastTrigger::None; }));     // id but no trigger
    CHECK(bad([](ChampionDefinition& d) { d.ability.trigger = CastTrigger::EveryNthAttack; d.ability.attackCount = 0; }));
    CHECK(bad([](ChampionDefinition& d) { d.ability.effects.push_back(Eff(TargetSpec::Self(), Stat(StatusType::Burn, 30))); }));
    CHECK(bad([](ChampionDefinition& d) { d.ability.effects[0].delayTicks = -1; }));
    CHECK(bad([](ChampionDefinition& d) {
        ShieldEffect s = Shld(10, 10);
        s.amount = ScaledAmount({Scale(StatSource::DamageDealtInWindow, Same(100), 0)});  // window missing
        d.ability.effects[0].payload = s;
    }));
    CHECK(bad([](ChampionDefinition& d) { d.stats.critChance = Same(101); }));
}

// ==== Phase 5: JSON, passives, wound, mana events ============================================

static std::string LoadErr(const std::string& doc) {
    std::string err;
    auto db = w2f::LoadChampionDatabaseFromJson(doc, &err);
    return db ? std::string("<<loaded without error>>") : err;
}
static bool Has(const std::string& text, std::initializer_list<const char*> parts) {
    for (const char* part : parts) {
        if (text.find(part) == std::string::npos) {
            std::printf("  expected \"%s\" in: %s\n", part, text.c_str());
            return false;
        }
    }
    return true;
}
static const char* kOkStats = R"({"hp": 100, "armor": 0, "magicResist": 0, "attackDamage": 10, "attackSpeed": 1.0, "range": 1})";
static std::string Doc(const std::string& champions) { return "{\"version\": 1, \"champions\": [" + champions + "]}"; }
static std::string Champ(const std::string& extra = "", const std::string& stats = kOkStats) {
    return "{\"id\": 1, \"name\": \"X\", \"cost\": 1, \"stats\": " + stats + (extra.empty() ? "" : ", " + extra) + "}";
}
static std::string Ability(const std::string& effects, const std::string& header = "\"trigger\": \"EveryNthAttack\", \"attackCount\": 1") {
    return "{\"id\": 1, \"name\": \"A\", " + header + ", \"effects\": [" + effects + "]}";
}
static const char* kSelfShield = R"({"type": "Shield", "target": "Self", "amount": 10, "durationTicks": 30})";

static void TestJsonParser() {
    using json::Value;
    Value v;
    std::string err;
    CHECK(json::Parse(R"({"a": [1, 2.5, -3, true, false, null, "s"], "b": {"c": {}}, "d": []})", v, &err));
    CHECK(v.IsObject() && v.MemberCount() == 3 && v.MemberKey(0) == "a" && v.MemberKey(2) == "d");  // file order kept
    const Value* a = v.Find("a");
    CHECK(a && a->IsArray() && a->Items().size() == 7);
    CHECK(a->Items()[3].IsBool() && a->Items()[3].AsBool() && !a->Items()[4].AsBool() && a->Items()[5].IsNull());
    CHECK(a->Items()[6].AsString() == "s" && v.Find("nope") == nullptr && a->Find("x") == nullptr);
    CHECK(v.Find("b")->Find("c")->IsObject() && v.Find("d")->Items().empty());

    // Comments and whitespace.
    CHECK(json::Parse("// leading\n{ /* inline */ \"a\": 1 // trailing\n}\n/* end */", v, &err));
    CHECK(v.Find("a") != nullptr);

    // Strings: escapes, \u, surrogate pairs (-> UTF-8).
    CHECK(json::Parse(R"("q\"b\\s\/ \b\f\n\r\t \u00e9 \ud83d\ude00")", v, &err));
    CHECK(v.AsString() == "q\"b\\s/ \b\f\n\r\t \xC3\xA9 \xF0\x9F\x98\x80");

    // Numbers are exact decimals.
    auto num = [&](const char* text) { Value n; std::string e; CHECK(json::Parse(text, n, &e)); return n; };
    long long out = 0;
    CHECK(num("3").ToInt(out) && out == 3);
    CHECK(num("3.0").ToInt(out) && out == 3);
    CHECK(num("3e0").ToInt(out) && out == 3);
    CHECK(num("1e2").ToInt(out) && out == 100);
    CHECK(num("-7").ToInt(out) && out == -7);
    CHECK(num("0").ToInt(out) && out == 0 && num("-0").ToInt(out) && out == 0);
    CHECK(!num("3.5").ToInt(out));
    CHECK(num("0.78").ToScaled(3, out) && out == 780);
    CHECK(num("0.37").ToScaled(3, out) && out == 370);
    CHECK(num("1.0").ToScaled(3, out) && out == 1000);
    CHECK(num("0.5").ToScaled(3, out) && out == 500);
    CHECK(num("12").ToScaled(3, out) && out == 12000);
    CHECK(num("0.125").ToScaled(3, out) && out == 125);
    CHECK(!num("0.7812").ToScaled(3, out));           // more precision than asked for: refused, not rounded
    CHECK(num("1.75").ToTicks(30, out) && out == 53);  // 52.5 -> half up
    CHECK(num("2.25").ToTicks(30, out) && out == 68);  // 67.5 -> half up
    CHECK(num("2.5").ToTicks(30, out) && out == 75);
    CHECK(num("2.0").ToTicks(30, out) && out == 60);
    CHECK(num("0.5").ToTicks(30, out) && out == 15);
    CHECK(num("0").ToTicks(30, out) && out == 0);
    CHECK(num("0.0166").ToTicks(30, out) && out == 0 && num("0.0167").ToTicks(30, out) && out == 1);
    CHECK(!num("-1").ToTicks(30, out));
    CHECK(!v.IsNumber() || true);

    // Every malformed document is rejected with a position.
    const char* bad[] = {"", "   ", "{", "[1,]", "{\"a\":1,}", "{\"a\" 1}", "{a: 1}", "01", "1.", ".5", "-", "1e", "1e+", "tru", "nul",
                         "\"abc", "\"a\nb\"", "\"\\x\"", "\"\\u12\"", "\"\\ud83d\"", "\"\\ude00\"", "/* never closed", "[1] 2", "{} {}",
                         "[1 2]", "trueish", "+1", "NaN", "0x10", "1e999", "[", "{\"a\":"};
    for (const char* text : bad) {
        std::string e;
        Value ignored;
        const bool ok = json::Parse(text, ignored, &e);
        CHECK(!ok && e.find("line ") != std::string::npos);
        if (ok) std::printf("  accepted malformed JSON: %s\n", text);
    }
    CHECK(Has([&] { std::string e; json::Parse(R"({"a": 1, "a": 2})", v, &e); return e; }(), {"duplicate key \"a\""}));
    CHECK(Has([&] { std::string e; json::Parse(std::string(200, '[') + std::string(200, ']'), v, &e); return e; }(), {"too deep"}));

    // Positions.
    CHECK(json::Parse("{\n  \"x\": [\n    10,\n    \"here\"\n  ]\n}", v, &err));
    const Value& here = v.Find("x")->Items()[1];
    CHECK(here.line() == 4 && here.column() == 5);
    std::string e2;
    json::Parse("{\n  \"a\": 1,\n  \"b\": @\n}", v, &e2);
    CHECK(Has(e2, {"line 3, column 8"}));
}

static void TestLoaderReadsDesignerFriendlyValues() {
    // Seconds, decimals and shorthands all end up as exact integers.
    const std::string doc = Doc(R"({
      "id": 42, "name": "Test", "cost": 3, "role": "Tank", "traits": ["Helios", "Tank"],
      "stats": { "hp": [100, 150, 200], "armor": 7, "magicResist": [1, 2, 3], "attackDamage": 10,
                 "attackSpeed": 0.78, "range": 2, "maxMana": 6, "manaRegen": 0.8, "crit": [15, 25, 50],
                 "abilityDamage": [15, 21, 40], "abilityPowerPercent": 120, "attackSpreadSeconds": 1 },
      "ability": { "id": 7, "name": "Big", "trigger": "Mana", "castLockSeconds": 0.5, "castOnDeath": true,
        "effects": [
          { "type": "Shield", "target": "Self", "amount": { "flat": [10, 20, 30], "terms": [ { "source": "SelfMaxHp", "percent": [7, 15, 30] } ] },
            "durationSeconds": [1.75, 2.0, 2.25], "damageReductionPercent": [5, 12, 25] },
          { "type": "Damage", "target": { "mode": "AreaAroundTarget", "radius": 3, "includeCenter": false, "side": "Enemies" },
            "damageType": "True", "amount": { "terms": [ { "source": "DamageDealtInWindow", "percent": 100, "windowSeconds": 2 } ] },
            "multiplierPercent": 25, "canCrit": true, "delaySeconds": 0.5 },
          { "type": "DoT", "target": "CurrentTarget", "damageType": "Physical", "amount": [15, 21, 36], "amountIsTotal": true,
            "duration": { "flatSeconds": [2.5, 2.0, 1.75] }, "intervalSeconds": 0.5, "stackBonusPercent": 25 },
          { "type": "Status", "target": "CurrentTarget", "status": "Stun", "durationTicks": 12 }
        ] },
      "passive": { "id": 8, "name": "P", "effects": [ { "type": "Status", "target": "Self", "status": "MaxHp", "percent": [5, 10, 20], "permanent": true } ] }
    })");
    std::vector<ChampionDefinition> defs;
    std::string err;
    CHECK(w2f::ParseChampionsJson(doc, defs, &err));
    if (defs.size() != 1) { std::printf("  %s\n", err.c_str()); return; }
    const ChampionDefinition& d = defs[0];
    CHECK(d.id == 42 && d.name == "Test" && d.cost == 3 && d.role == ChampionRole::Tank);
    CHECK((d.traits == std::vector<std::string>{"Helios", "Tank"}));
    CHECK(d.stats.maxHp == StarValue({{100, 150, 200}}) && d.stats.armor == Same(7) && d.stats.magicResist == StarValue({{1, 2, 3}}));
    CHECK(d.stats.attackSpeedMilli == 780 && d.stats.manaRegenMilli == 800 && d.stats.maxMana == 6 && d.stats.attackRange == 2);
    CHECK(d.stats.critChance == StarValue({{15, 25, 50}}) && d.stats.abilityDamage == StarValue({{15, 21, 40}}) && d.stats.abilityPower == 120);
    CHECK(d.stats.attackSpreadTicks == 30);
    CHECK(d.ability.id == 7 && d.ability.trigger == CastTrigger::Mana && d.ability.castLockTicks == 15 && d.ability.castOnDeath);
    CHECK(d.ability.effects.size() == 4);
    if (d.ability.effects.size() != 4) return;
    const auto* shield = std::get_if<ShieldEffect>(&d.ability.effects[0].payload);
    CHECK(shield && shield->amount.flat == StarValue({{10, 20, 30}}) && shield->amount.terms.size() == 1 &&
          shield->amount.terms[0].source == StatSource::SelfMaxHp);
    CHECK(shield && shield->duration.flat == StarValue({{53, 60, 68}}) && shield->damageReductionPercent == StarValue({{5, 12, 25}}));
    const auto* dmg = std::get_if<DamageEffect>(&d.ability.effects[1].payload);
    CHECK(dmg && dmg->type == DamageType::True && dmg->multiplierPercent == 25 && dmg->canCrit);
    CHECK(dmg && dmg->amount.terms[0].source == StatSource::DamageDealtInWindow && dmg->amount.terms[0].windowTicks == 60);
    CHECK(d.ability.effects[1].target.mode == TargetMode::AreaAroundTarget && d.ability.effects[1].target.radius == 3 &&
          !d.ability.effects[1].target.includeCenter && d.ability.effects[1].delayTicks == 15);
    const auto* dot = std::get_if<DotEffect>(&d.ability.effects[2].payload);
    CHECK(dot && dot->amountIsTotal && dot->amount.flat == StarValue({{15, 21, 36}}) && dot->intervalTicks == 15 &&
          dot->duration.flat == StarValue({{75, 60, 53}}) && dot->stackBonusPercent == Same(25));
    const auto* stun = std::get_if<StatusEffect>(&d.ability.effects[3].payload);
    CHECK(stun && stun->status == StatusType::Stun && stun->duration.flat == Same(12));
    CHECK(d.passive.id == 8 && d.passive.trigger == CastTrigger::StartOfCombat);   // trigger defaulted
    const auto* hp = std::get_if<StatusEffect>(&d.passive.effects[0].payload);
    CHECK(hp && hp->permanent && hp->status == StatusType::MaxHp && hp->percent == StarValue({{5, 10, 20}}));

    // "Passive" is accepted as an alias for StartOfCombat.
    CHECK(w2f::ParseChampionsJson(Doc(Champ(R"("passive": {"id": 2, "name": "P", "trigger": "Passive", "effects": [
        {"type": "Status", "target": "Self", "status": "Armor", "percent": 5, "permanent": true}]})")), defs, &err));
    CHECK(defs[0].passive.trigger == CastTrigger::StartOfCombat);
}

static void TestLoaderErrors() {
    struct Case { const char* label; std::string doc; std::vector<const char*> expect; };
    const std::string okShield = kSelfShield;
    const std::vector<Case> cases = {
        {"unknown champion key", Doc(Champ("\"colour\": 1")), {"champions[0].colour", "unknown key \"colour\"", "line 1"}},
        {"typo in stats (required key missing)", Doc(Champ("", R"({"hp": 1, "armor": 0, "magicResit": 0, "attackDamage": 1, "attackSpeed": 1, "range": 1})")),
            {"champions[0].stats", "missing required key \"magicResist\""}},
        {"typo in optional stats key", Doc(Champ("", R"({"hp": 1, "armor": 0, "magicResist": 0, "attackDamage": 1, "attackSpeed": 1, "range": 1, "crt": 5})")),
            {"champions[0].stats.crt", "unknown key \"crt\"", "allowed here"}},
        {"wrong type", Doc(Champ("", R"({"hp": "lots", "armor": 0, "magicResist": 0, "attackDamage": 1, "attackSpeed": 1, "range": 1})")),
            {"champions[0].stats.hp", "expected a number"}},
        {"per-star array of the wrong length", Doc(Champ("", R"({"hp": [1, 2], "armor": 0, "magicResist": 0, "attackDamage": 1, "attackSpeed": 1, "range": 1})")),
            {"champions[0].stats.hp", "exactly 3 values"}},
        {"error inside a per-star array", Doc(Champ("", R"({"hp": [1, "x", 3], "armor": 0, "magicResist": 0, "attackDamage": 1, "attackSpeed": 1, "range": 1})")),
            {"champions[0].stats.hp[1]", "expected a number"}},
        {"fractional integer", Doc(Champ("", R"({"hp": 1, "armor": 0, "magicResist": 0, "attackDamage": 1, "attackSpeed": 1, "range": 1.5})")),
            {"champions[0].stats.range", "whole number"}},
        {"too many decimals", Doc(Champ("", R"({"hp": 1, "armor": 0, "magicResist": 0, "attackDamage": 1, "attackSpeed": 0.7812, "range": 1})")),
            {"champions[0].stats.attackSpeed", "3 decimal places"}},
        {"zero attack speed", Doc(Champ("", R"({"hp": 1, "armor": 0, "magicResist": 0, "attackDamage": 1, "attackSpeed": 0, "range": 1})")),
            {"champions[0].stats.attackSpeed", "out of range"}},
        {"bad role", Doc(Champ("\"role\": \"Wizard\"")), {"champions[0].role", "unknown value \"Wizard\"", "Tank, Damage"}},
        {"cost out of range", Doc("{\"id\": 1, \"name\": \"X\", \"cost\": 9, \"stats\": " + std::string(kOkStats) + "}"), {"champions[0].cost", "out of range"}},
        {"missing stats", Doc(R"({"id": 1, "name": "X", "cost": 1})"), {"champions[0]", "missing required key \"stats\""}},
        {"ability without trigger", Doc(Champ("\"ability\": {\"id\": 1, \"name\": \"A\", \"effects\": [" + okShield + "]}")),
            {"champions[0].ability", "missing required key \"trigger\""}},
        {"unknown trigger", Doc(Champ("\"ability\": " + Ability(okShield, "\"trigger\": \"OnFullMoon\""))), {"champions[0].ability.trigger", "OnFullMoon", "EveryNthAttack"}},
        {"unknown effect type", Doc(Champ("\"ability\": " + Ability(R"({"type": "Explode", "target": "Self"})"))),
            {"champions[0].ability.effects[0].type", "unknown effect type \"Explode\""}},
        {"effect without target", Doc(Champ("\"ability\": " + Ability(R"({"type": "Shield", "amount": 1, "durationTicks": 5})"))),
            {"champions[0].ability.effects[0]", "missing required key \"target\""}},
        {"unknown key inside an effect", Doc(Champ("\"ability\": " + Ability(R"({"type": "Shield", "target": "Self", "amount": 1, "durationTicks": 5, "reduction": 5})"))),
            {"champions[0].ability.effects[0].reduction", "unknown key"}},
        {"unknown formula source", Doc(Champ("\"ability\": " + Ability(R"({"type": "Damage", "target": "CurrentTarget", "damageType": "True",
            "amount": {"terms": [{"source": "SelfMaxHP", "percent": 5}]}})"))), {"champions[0].ability.effects[0].amount.terms[0].source", "SelfMaxHP", "SelfMaxHp"}},
        {"window missing", Doc(Champ("\"ability\": " + Ability(R"({"type": "Damage", "target": "CurrentTarget", "damageType": "True",
            "amount": {"terms": [{"source": "DamageDealtInWindow", "percent": 5}]}})"))), {"amount.terms[0]", "windowSeconds"}},
        {"window on the wrong source", Doc(Champ("\"ability\": " + Ability(R"({"type": "Damage", "target": "CurrentTarget", "damageType": "True",
            "amount": {"terms": [{"source": "SelfMaxHp", "percent": 5, "windowTicks": 9}]}})"))), {"amount.terms[0]", "only applies to DamageDealtInWindow"}},
        {"empty amount object", Doc(Champ("\"ability\": " + Ability(R"({"type": "Damage", "target": "CurrentTarget", "damageType": "True", "amount": {}})"))),
            {"champions[0].ability.effects[0].amount", "needs"}},
        {"area target without radius", Doc(Champ("\"ability\": " + Ability(R"({"type": "Damage", "target": {"mode": "AreaAroundTarget"}, "damageType": "True", "amount": 1})"))),
            {"champions[0].ability.effects[0].target", "radius"}},
        {"area mode as a bare string", Doc(Champ("\"ability\": " + Ability(R"({"type": "Damage", "target": "AreaAroundTarget", "damageType": "True", "amount": 1})"))),
            {"champions[0].ability.effects[0].target", "long form"}},
        {"radius on a single-target mode", Doc(Champ("\"ability\": " + Ability(R"({"type": "Damage", "target": {"mode": "Self", "radius": 2}, "damageType": "True", "amount": 1})"))),
            {"champions[0].ability.effects[0].target", "Area modes"}},
        {"shield with no duration", Doc(Champ("\"ability\": " + Ability(R"({"type": "Shield", "target": "Self", "amount": 1})"))),
            {"champions[0].ability.effects[0]", "duration"}},
        {"duration given twice", Doc(Champ("\"ability\": " + Ability(R"({"type": "Shield", "target": "Self", "amount": 1, "durationTicks": 5, "durationSeconds": 1})"))),
            {"durationTicks", "not both"}},
        {"negative duration", Doc(Champ("\"ability\": " + Ability(R"({"type": "Shield", "target": "Self", "amount": 1, "durationSeconds": -1})"))),
            {"durationSeconds", "non-negative"}},
        {"status without percent", Doc(Champ("\"ability\": " + Ability(R"({"type": "Status", "target": "Self", "status": "Armor", "durationTicks": 5})"))),
            {"champions[0].ability.effects[0]", "\"percent\""}},
        {"permanent status with a duration", Doc(Champ("\"ability\": " + Ability(R"({"type": "Status", "target": "Self", "status": "Armor", "percent": 5, "permanent": true, "durationTicks": 5})"))),
            {"permanent status has no duration"}},
        {"Burn from a status effect", Doc(Champ("\"ability\": " + Ability(R"({"type": "Status", "target": "Self", "status": "Burn", "percent": 5, "durationTicks": 5})"))),
            {"champions[0].ability.effects[0].status", "Burn"}},
        {"DoT without interval", Doc(Champ("\"ability\": " + Ability(R"({"type": "DoT", "target": "CurrentTarget", "damageType": "Magic", "amount": 5, "durationTicks": 30})"))),
            {"champions[0].ability.effects[0]", "interval"}},
        {"wrong version", "{\"version\": 2, \"champions\": []}", {"$.version", "version 1"}},
        {"missing version", "{\"champions\": []}", {"$", "\"version\""}},
        {"missing champions", "{\"version\": 1}", {"$", "\"champions\""}},
        {"champions is not an array", "{\"version\": 1, \"champions\": {}}", {"$.champions", "expected an array"}},
        {"unknown top-level key", "{\"version\": 1, \"champions\": [], \"extra\": 1}", {"$.extra", "unknown key"}},
        {"root is not an object", "[1, 2]", {"$", "expected an object"}},
        {"broken JSON", "{\"version\": 1,\n  \"champions\": [ {\"id\": } ]}", {"line 2"}},
        // These parse fine and are rejected by the shared database validation:
        {"duplicate champion ids", Doc(Champ() + "," + Champ()), {"duplicate champion id"}},
        {"mana trigger without a mana bar", Doc(Champ("\"ability\": " + Ability(okShield, "\"trigger\": \"Mana\""))), {"mana-triggered"}},
        {"passive aimed at a target", Doc(Champ("\"passive\": {\"id\": 2, \"name\": \"P\", \"effects\": [{\"type\": \"Damage\", \"target\": \"CurrentTarget\", \"damageType\": \"True\", \"amount\": 1}]}")),
            {"passive", "no target"}},
        {"passive with a non-passive trigger", Doc(Champ("\"passive\": " + Ability(okShield))), {"passive", "StartOfCombat"}},
        {"passive with a cast lock", Doc(Champ("\"passive\": {\"id\": 2, \"name\": \"P\", \"castLockTicks\": 5, \"effects\": [" + okShield + "]}")), {"passive", "cast lock"}},
        {"active ability using the passive trigger", Doc(Champ("\"ability\": " + Ability(okShield, "\"trigger\": \"Passive\""))), {"belongs in 'passive'"}},
        {"reset flag on the wrong trigger", Doc(Champ("\"ability\": " + Ability(okShield, "\"trigger\": \"Mana\", \"resetOnTargetChange\": true"),
            R"({"hp": 100, "armor": 0, "magicResist": 0, "attackDamage": 10, "attackSpeed": 1.0, "range": 1, "maxMana": 5})")),
            {"resetOnTargetChange"}},
        {"empty trait", Doc(Champ("\"traits\": [\"\"]")), {"empty trait"}},
        {"duplicate trait", Doc(Champ("\"traits\": [\"A\", \"A\"]")), {"trait 'A' twice"}},
        {"trait of the wrong type", Doc(Champ("\"traits\": [5]")), {"champions[0].traits[0]", "expected a string"}},
    };
    for (const Case& c : cases) {
        const std::string err = LoadErr(c.doc);
        bool ok = err != "<<loaded without error>>";
        for (const char* part : c.expect) ok = ok && err.find(part) != std::string::npos;
        if (!ok) std::printf("  case \"%s\" produced: %s\n", c.label, err.c_str());
        CHECK(ok);
    }

    // Line numbers point at the mistake in a multi-line file.
    const std::string multiline = "{\n  \"version\": 1,\n  \"champions\": [\n    { \"id\": 1, \"name\": \"X\", \"cost\": 1,\n      \"stats\": { \"hp\": 1, \"armor\": 0, \"magicResist\": 0,\n"
                                  "                 \"attackDamage\": 1, \"attackSpeed\": 1, \"range\": 1,\n                 \"crt\": 5 } }\n  ]\n}";
    CHECK(Has(LoadErr(multiline), {"champions[0].stats.crt", "line 7"}));

    // Files.
    std::string err;
    CHECK(w2f::LoadChampionDatabaseFromFile("/definitely/not/here.json", &err) == nullptr && Has(err, {"cannot open", "/definitely/not/here.json"}));
    CHECK(!LoadErr(Doc(Champ())).empty() && LoadErr(Doc(Champ())).find("loaded without error") != std::string::npos);  // a valid minimal doc really loads
}

// ---------------------------------------------------------------------------------------------------------------------------------------------------
// Display text (data/text_en.json): the loader is strict, and the production file covers every champion, ability, passive, trait breakpoint, item and
// Mother Nature gift with the SAME name the data has, and holds nothing for things that do not exist (so a renamed or removed one is caught here).
// ---------------------------------------------------------------------------------------------------------------------------------------------------
static void TestDisplayText() {
    // ---- the loader ----
    const auto rejects = [](const char* json, const char* expected) {
        std::string err;
        auto table = w2f::TextTable::FromJson(json, &err);
        CHECK(table == nullptr);
        CHECK(err.find(expected) != std::string::npos);
        if (err.find(expected) == std::string::npos) std::printf("    wanted \"%s\", got \"%s\"\n", expected, err.c_str());
    };
    {
        std::string err;
        auto ok = w2f::TextTable::FromJson(R"({"version": 1, "language": "en", "entries": {"a.b": "Hello", "c": "World"} // a comment
        })", &err);
        CHECK(ok != nullptr);
        if (ok) {
            CHECK(ok->Language() == "en" && ok->Entries().size() == 2 && ok->Entries()[0].first == "a.b");
            const std::string* hello = ok->Find("a.b");
            CHECK(hello != nullptr && *hello == "Hello");
            CHECK(ok->Find("nope") == nullptr);
        }
    }
    rejects(R"({"language": "en", "entries": {"a": "x"}})", "version");
    rejects(R"({"version": 1, "entries": {"a": "x"}})", "language");
    rejects(R"({"version": 1, "language": "en"})", "entries");
    rejects(R"({"version": 1, "language": "en", "entries": {"a": "x"}, "extra": 1})", "unknown key \"extra\"");
    rejects(R"({"version": 1, "language": "en", "entries": {"a": 5}})", "non-empty string");
    rejects(R"({"version": 1, "language": "en", "entries": {"a": ""}})", "non-empty string");
    rejects(R"({"version": 1, "language": "en", "entries": {"a": "x", "a": "y"}})", "duplicate key");
    rejects(R"([1, 2])", "must be a JSON object");

    // ---- the production file ----
    std::string err;
    auto text = w2f::TextTable::FromFile(sample::ProductionTextPath(), &err);
    if (!text) std::printf("  text_en.json failed to load: %s\n", err.c_str());
    auto champions = w2f::LoadChampionDatabaseFromFile(sample::ProductionDataPath(), &err);
    auto traits = sample::LoadProductionTraits();
    auto items = w2f::LoadItemDatabaseFromFile(sample::ProductionItemsPath(), &err);
    auto encounters = items ? w2f::LoadEncounterDatabaseFromFile(sample::ProductionPvePath(), champions.get(), items.get(), &err) : nullptr;
    auto nature = w2f::LoadMotherNatureDatabaseFromFile(sample::ProductionMotherNaturePath(), items.get(), &err);
    CHECK(text && champions && traits && items && encounters && nature);
    if (!text || !champions || !traits || !items || !encounters || !nature) return;
    CHECK(text->Language() == "en");

    std::set<std::string> known;
    int missing = 0;
    const auto need = [&](const std::string& key, const std::string* sameAs) {
        known.insert(key);
        const std::string* found = text->Find(key);
        if (found == nullptr) { ++missing; std::printf("    missing text: %s\n", key.c_str()); return; }
        if (sameAs != nullptr && *found != *sameAs) { ++missing; std::printf("    %s is \"%s\" but the data says \"%s\"\n", key.c_str(), found->c_str(), sameAs->c_str()); }
    };
    const auto optional = [&](const std::string& key) { if (text->Find(key) != nullptr) known.insert(key); };
    const auto champion = [&](const w2f::ChampionDefinition& c, bool mustDescribe) {
        const std::string id = "champion." + std::to_string(c.id);
        need(id + ".name", &c.name);
        optional(id + ".title");
        optional(id + ".desc");   // summons
        if (c.ability.HasAbility()) {
            need(id + ".ability.name", &c.ability.name);
            if (mustDescribe) need(id + ".ability.desc", nullptr); else optional(id + ".ability.desc");
        }
        if (!c.passive.name.empty()) {
            need(id + ".passive.name", &c.passive.name);
            if (mustDescribe) need(id + ".passive.desc", nullptr); else optional(id + ".passive.desc");
        }
        for (const w2f::AbilityDefinition& hook : c.triggers) {   // hooks (Cyla's Fishbones, the plants'): optional, but a name must match
            const std::string key = id + ".trigger." + std::to_string(hook.id);
            if (text->Find(key + ".name") != nullptr) need(key + ".name", &hook.name);
            optional(key + ".desc");
        }
    };
    for (const w2f::ChampionDefinition& c : champions->All()) champion(c, true);
    for (const w2f::ChampionDefinition& c : encounters->Monsters().All()) champion(c, false);
    for (const w2f::TraitDefinition& t : traits->All()) {
        const std::string id = "trait." + std::to_string(t.id);
        need(id + ".name", &t.name);
        optional(id + ".tagline");
        for (const w2f::TraitBreakpoint& b : t.breakpoints) need(id + ".bp" + std::to_string(b.count), nullptr);
        for (std::size_t p = 0; p < t.paths.size(); ++p) {   // trait system v2: a trait with paths describes each path
            const std::string path = id + ".path" + std::to_string(p);
            need(path + ".name", nullptr);
            for (const w2f::TraitBreakpoint& b : t.paths[p].breakpoints) need(path + ".bp" + std::to_string(b.count), nullptr);
        }
        for (const w2f::TraitModule& m : t.modules) {
            need(id + ".module." + std::to_string(m.id) + ".name", &m.name);
            need(id + ".module." + std::to_string(m.id) + ".desc", nullptr);
        }
        for (std::size_t m = 0; m < t.mutations.size(); ++m) need(id + ".mutation." + std::to_string(m) + ".name", &t.mutations[m].name);
    }
    for (const w2f::ItemDefinition& item : items->All()) {
        const std::string id = "item." + std::to_string(item.id);
        need(id + ".name", &item.name);
        need(id + ".desc", nullptr);
    }
    for (const w2f::MotherNatureTier& tier : nature->Tiers()) {
        for (const w2f::GiftDefinition& gift : tier.gifts) {
            const std::string id = "gift." + std::to_string(gift.id);
            need(id + ".name", &gift.name);
            need(id + ".desc", nullptr);
        }
    }
    CHECK(missing == 0);
    int orphans = 0;
    for (const auto& entry : text->Entries()) {
        if (known.count(entry.first) == 0) { ++orphans; std::printf("    text for something that does not exist: %s\n", entry.first.c_str()); }
    }
    CHECK(orphans == 0);
    CHECK(text->Entries().size() > 250);
}

static void TestProductionDataKeepsTheDesignerStructure() {
    // data/champions.json and data/traits.json are retuned by the balance passes (docs/balance.md), but only NUMBERS may move: the same champions,
    // costs, roles, traits, abilities and synergy breakpoints must remain, and no stat may drift wildly from the designer's sheet.
    std::string err;
    auto spec = w2f::LoadChampionDatabaseFromFile(sample::SpecChampionsPath(), &err);
    auto prod = w2f::LoadChampionDatabaseFromFile(sample::ProductionDataPath(), &err);
    auto specTraits = sample::LoadSpecTraits();
    auto prodTraits = sample::LoadProductionTraits();
    CHECK(spec && prod && specTraits && prodTraits);
    if (!spec || !prod || !specTraits || !prodTraits) return;
    CHECK(spec->All().size() == prod->All().size());
    int moved = 0;
    for (const ChampionDefinition& a : spec->All()) {
        const ChampionDefinition* b = prod->Find(a.id);
        CHECK(b != nullptr);
        if (!b) continue;
        const bool same = a.name == b->name && a.cost == b->cost && a.role == b->role && a.traits == b->traits && a.summon == b->summon &&
                          a.ability.id == b->ability.id && a.ability.name == b->ability.name && a.ability.trigger == b->ability.trigger &&
                          a.passive.id == b->passive.id && a.onAttack.id == b->onAttack.id && a.triggers.size() == b->triggers.size() &&
                          a.auras.size() == b->auras.size() && a.ability.effects.size() == b->ability.effects.size() && a.stats.maxMana == b->stats.maxMana &&
                          a.stats.attackRange == b->stats.attackRange;
        if (!same) std::printf("  %s (%u) no longer has the designer's structure\n", a.name.c_str(), a.id);
        CHECK(same);
        for (std::size_t star = 0; star < static_cast<std::size_t>(kMaxStarLevel); ++star) {   // a number may move, not run away
            const int room = a.id == kChampionBaira ? 6 : 3;   // (Baira's sheet has 100/150/200 hp, a fraction of every other champion: the balance pass lifted it on purpose)
            const auto within = [room](int specValue, int prodValue) { return prodValue >= specValue * 3 / 10 && prodValue <= specValue * room + 1; };
            const bool ok = within(a.stats.maxHp[star], b->stats.maxHp[star]) && within(a.stats.attackDamage[star], b->stats.attackDamage[star]);
            if (!ok) std::printf("  %s star %zu: hp %d -> %d, attack %d -> %d\n", a.name.c_str(), star + 1, a.stats.maxHp[star], b->stats.maxHp[star], a.stats.attackDamage[star], b->stats.attackDamage[star]);
            CHECK(ok);
        }
        moved += a.stats.maxHp != b->stats.maxHp ? 1 : 0;
    }
    CHECK(moved > 0);   // (the balance pass really is in the data: this test would notice if someone reverted to the spec by mistake and forgot the report)
    CHECK(specTraits->All().size() == prodTraits->All().size());
    for (const TraitDefinition& a : specTraits->All()) {
        const TraitDefinition* b = prodTraits->FindById(a.id);
        CHECK(b != nullptr && b->name == a.name && b->breakpoints.size() == a.breakpoints.size() && b->paths.size() == a.paths.size() &&
              b->mutations.size() == a.mutations.size() && b->modules.size() == a.modules.size() && b->invention == a.invention);
        if (!b || b->breakpoints.size() != a.breakpoints.size()) continue;
        for (std::size_t i = 0; i < a.breakpoints.size(); ++i) {
            CHECK(a.breakpoints[i].count == b->breakpoints[i].count && a.breakpoints[i].effects.size() == b->breakpoints[i].effects.size() &&
                  a.breakpoints[i].triggers.size() == b->breakpoints[i].triggers.size());
        }
    }
}

static void TestProductionDataMatchesDesignerSpec() {
    // A snapshot of the designer's latest numbers. It WILL need updating when the designer changes them --
    // that is the point: a change to data/champions.json shows up here as a deliberate, reviewed edit.
    std::string err;
    auto db = w2f::LoadChampionDatabaseFromFile(sample::SpecChampionsPath(), &err);
    CHECK(db != nullptr);
    if (!db) { std::printf("  %s\n", err.c_str()); return; }
    {   // The whole roster of the design doc: 54 champions (11 / 12 / 11 / 11 / 9 per cost tier; Sept. 2026: + Tide, Sunna, Kael, Aphel, Sola, Morrah, Aureon,
        // Nihila; trait system v2: + Rivet, Hexa and the 9 Nature champions; roster pass v3: + Pulsar, Rampart, Skarn, Maren, Vector), 4 summons (Skeleton, Lost Soul, Baron Nashor, the Invention), 3 plants and
        // 2 special units (the Rift Herald and the Phaisa Queen).
        int perTier[kMaxCostTier + 1] = {}, summons = 0, plants = 0, specials = 0;
        for (const ChampionDefinition& c : db->All()) {
            if (c.summon) ++summons;
            else if (c.plant) ++plants;
            else if (c.special) ++specials;
            else ++perTier[c.cost];
        }
        CHECK(db->All().size() == 63 && summons == 4 && plants == 3 && specials == 2);
        CHECK(perTier[1] == 10 && perTier[2] == 11 && perTier[3] == 12 && perTier[4] == 14 && perTier[5] == 7);   // Roster v2 costs (2026-12)
        CHECK(db->Find(9101) && db->Find(9101)->summon && db->Find(9102) && db->Find(9102)->summon && db->Find(9102)->stats.attackType == DamageType::Magic);
        const ChampionDefinition* queen = db->Find(9043);
        CHECK(queen && queen->special && queen->Price() == 7 && queen->teamSlots == 2 && !queen->IsPooled());
        const ChampionDefinition* hexa = db->Find(9045);
        CHECK(hexa && hexa->pilot.enabled && hexa->pilot.hpPercent == 80 && hexa->pilot.bonuses.size() == 5);
        for (ChampionId plant : {9110u, 9111u, 9112u}) CHECK(db->Find(plant) && db->Find(plant)->plant && db->Find(plant)->teamSlots == 0);
        // TFT-style: every champion has an origin and one or two classes (Rivet: only Gunslinger).
        for (const ChampionDefinition& c : db->All()) {
            if (!c.IsPooled()) continue;
            CHECK(c.traits.size() >= (c.id == 9040 ? 1u : 2u) && c.traits.size() <= 3);
        }
    }
    CHECK(db->Find(kChampionDyno) == nullptr);

    auto trait = [](const ChampionDefinition* c, const char* name) {
        return c && std::find(c->traits.begin(), c->traits.end(), name) != c->traits.end();
    };

    const ChampionDefinition* alesk = db->Find(kChampionAlesk);
    CHECK(alesk && alesk->name == "Alesk" && alesk->cost == 4 && alesk->role == ChampionRole::Tank && alesk->stats.attackRange == 1);
    if (alesk) {
        CHECK((alesk->traits == std::vector<std::string>{"Helios", "Bastion"}));
        CHECK(alesk->stats.maxHp == StarValue({{325, 475, 650}}) && alesk->stats.armor == StarValue({{31, 45, 63}}));
        CHECK(alesk->stats.magicResist == StarValue({{17, 24, 29}}) && alesk->stats.attackDamage == StarValue({{30, 35, 40}}));
        CHECK(alesk->stats.maxMana == 60 && alesk->stats.manaRegenMilli == 10000 && alesk->stats.attackSpeedMilli == 1000);   // 100-scale
        CHECK(alesk->ability.trigger == CastTrigger::Mana && alesk->ability.castLockTicks == 15 && alesk->ability.effects.size() == 1);
        const auto* shield = std::get_if<ShieldEffect>(&alesk->ability.effects[0].payload);
        CHECK(shield && shield->amount.terms.size() == 1 && shield->amount.terms[0].source == StatSource::SelfMaxHp &&
              shield->amount.terms[0].percent == StarValue({{7, 15, 30}}));
        CHECK(shield && shield->duration.flat == StarValue({{53, 60, 68}}));   // 1.75 / 2.0 / 2.25 s
        CHECK(shield && shield->damageReductionPercent == StarValue({{5, 12, 25}}));
        CHECK(alesk->passive.trigger == CastTrigger::StartOfCombat && alesk->passive.effects.size() == 3);
    }

    const ChampionDefinition* baira = db->Find(kChampionBaira);   // Sept. 2026: moved to Selini as a mage (Crashing Tide)
    CHECK(baira && baira->name == "Baira" && baira->cost == 3 && baira->role == ChampionRole::Damage && baira->stats.attackRange == 4);
    if (baira) {
        CHECK((baira->traits == std::vector<std::string>{"Selini", "Sorcerer"}));
        CHECK(baira->stats.maxHp == StarValue({{600, 1080, 1944}}) && baira->stats.armor == Same(25) && baira->stats.magicResist == Same(25));
        CHECK(baira->stats.abilityDamage == Same(55) && baira->stats.maxMana == 80 && baira->stats.attackSpeedMilli == 700);
        CHECK(baira->ability.trigger == CastTrigger::Mana && baira->ability.effects.size() == 2 && baira->passive.effects.empty());
        CHECK(baira->ability.effects[0].target.mode == TargetMode::AreaAroundDensestEnemy && baira->ability.effects[0].target.radius == 1 &&
              baira->ability.effects[0].repeatCount == 3);
    }
    {   // the Blade Brothers: Sola's ability calls Lunis in
        const ChampionDefinition* sola = db->Find(9036);
        CHECK(sola && sola->ability.effects.size() == 3);
        const auto* strike = sola && sola->ability.effects.size() == 3 ? std::get_if<AllyStrikeEffect>(&sola->ability.effects[2].payload) : nullptr;
        CHECK(strike && strike->ally == kChampionLunis && strike->percentOfAllyAttackDamage == Same(120));
    }

    const ChampionDefinition* cyla = db->Find(kChampionCyla);
    CHECK(cyla && cyla->name == "Cyla" && cyla->cost == 3 && cyla->role == ChampionRole::Damage && cyla->stats.attackRange == 4);
    if (cyla) {   // September 2026: Fishbones (no mana; after 18/18/16 attacks each attack is 3 rockets at random enemies)
        CHECK((cyla->traits == std::vector<std::string>{"Hexagon", "Gunslinger"}));
        CHECK(!cyla->ability.HasAbility() && cyla->stats.maxMana == 0 && cyla->stats.attackSpeedMilli == 750 && cyla->triggers.size() == 2);
        if (cyla->triggers.size() == 2) {
            const AbilityDefinition& swap = cyla->triggers[0];
            const AbilityDefinition& rockets = cyla->triggers[1];
            CHECK(swap.trigger == EventTrigger::OnBasicAttack && swap.maxTriggers == 1 && swap.afterAttacks == StarValue({{17, 17, 15}}));
            CHECK(rockets.trigger == EventTrigger::OnBasicAttack && rockets.afterAttacks == StarValue({{18, 18, 16}}) && rockets.effects.size() == 1 &&
                  rockets.effects[0].repeatCount == 3 && rockets.effects[0].target.mode == TargetMode::RandomEnemy);
        }
    }

    const ChampionDefinition* faire = db->Find(kChampionFaire);
    CHECK(faire && faire->name == "Faire" && faire->cost == 3 && trait(faire, "Hexagon"));
    if (faire) {
        CHECK(faire->stats.attackSpreadTicks == 30 && faire->ability.castOnDeath && faire->stats.maxMana == 50 && faire->stats.attackRange == 3);   // range 3 per the designer
        const auto* stun = std::get_if<StatusEffect>(&faire->ability.effects[1].payload);
        // Stun = 0.2 s per 10 damage dealt to the target in the LAST 5 SECONDS (150 ticks): 60% of that damage, in ticks.
        CHECK(stun && stun->status == StatusType::Stun && stun->duration.terms.size() == 1 &&
              stun->duration.terms[0].source == StatSource::DamageDealtToTargetInWindow && stun->duration.terms[0].windowTicks == 150 &&
              stun->duration.terms[0].percent == Same(60));
    }

    const ChampionDefinition* les = db->Find(kChampionLes);
    CHECK(les && les->name == "Les" && les->cost == 5 && les->role == ChampionRole::Tank && !trait(les, "Omnilium") && trait(les, "Protector"));   // roster pass v3 dropped Omnilium
    if (les) {
        CHECK(les->stats.maxHp == StarValue({{1000, 2000, 3500}}) && les->stats.armor == StarValue({{60, 80, 300}}));
        CHECK(les->stats.magicResist == StarValue({{50, 70, 285}}) && les->stats.attackDamage == StarValue({{40, 60, 70}}));
        CHECK(les->stats.maxMana == 70 && les->stats.manaRegenMilli == 10000 && les->stats.attackSpeedMilli == 1000 && les->stats.attackRange == 1);
        CHECK(les->ability.effects.size() == 7);
        const auto& root = les->ability.effects[0];
        CHECK(root.target.mode == TargetMode::ClosestEnemies && root.target.count == 3);
        const auto* rootStatus = std::get_if<StatusEffect>(&root.payload);
        CHECK(rootStatus && rootStatus->status == StatusType::Root && rootStatus->duration.flat == StarValue({{30, 45, 90}}));   // 1 / 1.5 / 3 s
        const auto* regen = std::get_if<StatusEffect>(&les->ability.effects[5].payload);
        CHECK(regen && regen->status == StatusType::DamageTakenRegen && regen->percent == StarValue({{10, 10, 20}}) &&
              regen->duration.flat == StarValue({{90, 150, 450}}));   // wall mode: 3 / 5 / 15 s
        const auto* immune = std::get_if<StatusEffect>(&les->ability.effects[6].payload);
        CHECK(immune && immune->status == StatusType::CcImmunity && les->ability.effects[6].target.mode == TargetMode::AlliesInStartLine);
    }

    const ChampionDefinition* lum = db->Find(kChampionLum);
    CHECK(lum && lum->name == "Lum" && lum->cost == 4 && !trait(lum, "Omnilium") && trait(lum, "Protector"));
    if (lum) {
        CHECK(lum->stats.maxHp == StarValue({{600, 1000, 2500}}) && lum->stats.armor == StarValue({{45, 50, 100}}));
        CHECK(lum->stats.magicResist == StarValue({{35, 40, 100}}) && lum->stats.attackDamage == StarValue({{40, 60, 70}}));
        CHECK(lum->ability.effects.size() == 3);
        const auto* hit = std::get_if<DamageEffect>(&lum->ability.effects[0].payload);
        const auto* collide = std::get_if<DamageEffect>(&lum->ability.effects[1].payload);
        const auto* knock = std::get_if<StatusEffect>(&lum->ability.effects[2].payload);
        CHECK(hit && hit->type == DamageType::Physical && hit->amount.terms[0].source == StatSource::SelfAttackDamage &&
              hit->amount.terms[0].percent == StarValue({{15, 30, 100}}));
        CHECK(collide && collide->amount.terms[0].percent == StarValue({{7, 15, 50}}) && lum->ability.effects[1].target.mode == TargetMode::LineBehindTarget);
        CHECK(knock && knock->status == StatusType::Knockup && knock->duration.flat == StarValue({{30, 45, 150}}));   // 1 / 1.5 / 5 s
        // Passive (design doc): starts combat with 15 / 30 / 100% bonus Armor, Magic Resist and Attack Damage.
        CHECK(lum->passive.effects.size() == 3);
        const StatusType expected[3] = {StatusType::Armor, StatusType::MagicResist, StatusType::AttackDamage};
        for (std::size_t i = 0; i < lum->passive.effects.size() && i < 3; ++i) {
            const auto* might = std::get_if<StatusEffect>(&lum->passive.effects[i].payload);
            CHECK(might && might->status == expected[i] && might->permanent && might->percent == StarValue({{15, 30, 100}}));
        }
    }
}

static std::unique_ptr<TraitDatabase> MustLoadTraits(const std::string& json) {
    std::string err;
    auto db = w2f::LoadTraitDatabaseFromJson(json, &err);
    if (!db) std::printf("  traits: %s\n", err.c_str());
    return db;
}
// (Despite the name: the DESIGNER SPEC roster, so retuning data/champions.json never breaks a mechanics test -- see tests/data/designer_spec_champions.json.)
static std::unique_ptr<ChampionDatabase> ProdDb() { return w2f::LoadChampionDatabaseFromFile(sample::SpecChampionsPath()); }

static void TestHexLineDirection() {
    // From any hex, the direction toward each of its 6 neighbours is that neighbour's direction, and stepping
    // that way keeps going in a straight line: the k-th hex is exactly k away from the start.
    bool ok = true, straight = true;
    for (HexCoord start : {HexCoord{3, 3}, HexCoord{3, 4}, HexCoord{2, 1}, HexCoord{10, 10}, HexCoord{10, 11}}) {
        for (int d = 0; d < hex::kDirections; ++d) {
            ok = ok && hex::DirectionToward(start, hex::Neighbor(start, d)) == d;
            HexCoord cursor = start;
            for (int k = 1; k <= 5; ++k) {
                cursor = hex::Neighbor(cursor, d);
                straight = straight && hex::Distance(start, cursor) == k;
            }
        }
    }
    CHECK(ok && straight);
    // Toward a far hex it picks the direction that gets closest.
    CHECK(hex::DirectionToward({3, 3}, {6, 3}) == 0);   // due east
    CHECK(hex::DirectionToward({3, 3}, {0, 3}) == 3);   // due west
    CHECK(hex::DirectionToward({3, 3}, {3, 7}) == 4 || hex::DirectionToward({3, 3}, {3, 7}) == 5);   // south-ish
}

static void TestTraitDataAndLoader() {
    auto ok = MustLoadTraits(R"({"version": 1, "traits": [ {"id": 1, "name": "A"},
        {"id": 2, "name": "B", "breakpoints": [ {"count": 2, "effects": [ {"scope": "AllAllies", "type": "Status", "status": "Armor", "percent": 5, "permanent": true},
                                                                            {"scope": "TraitHolders", "type": "Heal", "amount": 10},
                                                                            {"scope": "AllAllies", "type": "Shield", "amount": 20, "durationTicks": 30} ]} ]} ]})");
    CHECK(ok != nullptr);
    if (ok) {
        CHECK(ok->All().size() == 2 && ok->FindByName("B") && ok->FindById(2) && !ok->FindByName("Z") && ok->FindByName("A")->breakpoints.empty());
        const TraitDefinition* b = ok->FindByName("B");
        CHECK(b->breakpoints[0].count == 2 && b->breakpoints[0].effects.size() == 3 && b->breakpoints[0].effects[1].scope == TraitScope::TraitHolders);
        CHECK(b->breakpoints[0].effects[0].effect.target.mode == TargetMode::Self);   // implied
    }

    // Production file: Protector (1/2) with the numbers from the design sheet; roster pass v3 added the one-Protector tier (15% less damage taken).
    auto prod = sample::LoadProductionTraits();
    CHECK(prod != nullptr);
    if (prod) {
        const TraitDefinition* protector = prod->FindByName("Protector");
        CHECK(protector && protector->breakpoints.size() == 2 && protector->breakpoints[0].count == 1 && protector->breakpoints[1].count == 2);
        if (protector && protector->breakpoints.size() == 2) {
            int allAllies = 0, holders = 0, reduction = 0;
            for (const TraitEffect& te : protector->breakpoints[1].effects) {
                const auto* st = std::get_if<StatusEffect>(&te.effect.payload);
                CHECK(st && st->permanent);
                if (st && st->status == StatusType::DamageTaken) { CHECK(st->percent == Same(-15) && te.scope == TraitScope::TraitHolders); ++reduction; continue; }
                CHECK(st && st->percent == Same(10));
                (te.scope == TraitScope::AllAllies ? allAllies : holders) += 1;
            }
            CHECK(allAllies == 3 && holders == 3 && reduction == 1);   // amp + armor + MR for everyone, the same again for the holders, and they keep (1)
            const auto& one = protector->breakpoints[0].effects;
            const auto* st = one.size() == 1 ? std::get_if<StatusEffect>(&one[0].effect.payload) : nullptr;
            CHECK(st && st->status == StatusType::DamageTaken && st->percent == Same(-15) && one[0].scope == TraitScope::TraitHolders);
        }
        // Every trait tag used by the production champions is declared.
        auto champs = ProdDb();
        std::string err;
        CHECK(champs && w2f::ValidateChampionTraits(*champs, *prod, &err));
    }

    struct Case { const char* label; std::string json; std::vector<const char*> expect; };
    auto effect = [](const std::string& body) { return R"({"version": 1, "traits": [ {"id": 1, "name": "T", "breakpoints": [ {"count": 2, "effects": [ )" + body + " ]} ]} ]}"; };
    const std::vector<Case> cases = {
        {"missing scope", effect(R"({"type": "Status", "status": "Armor", "percent": 5, "permanent": true})"), {"traits[0].breakpoints[0].effects[0]", "scope"}},
        {"unknown scope", effect(R"({"scope": "Everyone", "type": "Status", "status": "Armor", "percent": 5, "permanent": true})"), {".scope", "Everyone", "AllAllies"}},
        {"scope on an ability-style key typo", effect(R"({"scope": "AllAllies", "type": "Status", "status": "Armor", "percent": 5, "permanent": true, "colour": 1})"), {"colour", "unknown key"}},
        {"damage is not a synergy effect", effect(R"({"scope": "AllAllies", "type": "Damage", "damageType": "True", "amount": 5})"), {"only be Status, Shield, Heal, Mana or Summon"}},
        {"a synergy effect that isn't Self", effect(R"({"scope": "AllAllies", "target": "CurrentTarget", "type": "Status", "status": "Armor", "percent": 5, "permanent": true})"), {"target Self"}},
        {"no effects", R"({"version": 1, "traits": [ {"id": 1, "name": "T", "breakpoints": [ {"count": 2, "effects": []} ]} ]})", {"no effects"}},
        {"breakpoints not ascending", R"({"version": 1, "traits": [ {"id": 1, "name": "T", "breakpoints": [
            {"count": 3, "effects": [ {"scope": "AllAllies", "type": "Status", "status": "Armor", "percent": 5, "permanent": true} ]},
            {"count": 2, "effects": [ {"scope": "AllAllies", "type": "Status", "status": "Armor", "percent": 5, "permanent": true} ]} ]} ]})", {"ascending"}},
        {"duplicate ids", R"({"version": 1, "traits": [ {"id": 1, "name": "A"}, {"id": 1, "name": "B"} ]})", {"duplicate trait id"}},
        {"duplicate names", R"({"version": 1, "traits": [ {"id": 1, "name": "A"}, {"id": 2, "name": "A"} ]})", {"duplicate trait name"}},
        {"wrong version", R"({"version": 3, "traits": []})", {"$.version"}},
        {"unknown top-level key", R"({"version": 1, "traits": [], "champions": []})", {"$.champions", "unknown key"}},
        {"trait with a bad key", R"({"version": 1, "traits": [ {"id": 1, "name": "A", "tier": 3} ]})", {"traits[0].tier", "unknown key"}},
    };
    for (const Case& c : cases) {
        std::string err;
        const bool loaded = w2f::LoadTraitDatabaseFromJson(c.json, &err) != nullptr;
        bool good = !loaded;
        for (const char* part : c.expect) good = good && err.find(part) != std::string::npos;
        if (!good) std::printf("  case \"%s\": loaded=%d err=%s\n", c.label, loaded, err.c_str());
        CHECK(good);
    }

    // A champion whose trait isn't declared is caught when the two files are checked together (typo protection).
    auto champs = ChampionDatabase::Create([] { ChampionDefinition d = Def(1, "X", 1); d.traits = {"Protecter"}; d.stats.maxHp = Same(10); return std::vector<ChampionDefinition>{d}; }());
    auto declared = MustLoadTraits(R"({"version": 1, "traits": [ {"id": 1, "name": "Protector"} ]})");
    std::string err;
    CHECK(champs && declared && !w2f::ValidateChampionTraits(*champs, *declared, &err) && Has(err, {"Protecter", "not defined"}));

    // New champion-side loader features: the new targets / statuses / effect, with path-precise errors.
    struct ChampCase { const char* label; std::string ability; std::vector<const char*> expect; };
    const std::vector<ChampCase> champCases = {
        {"ClosestEnemies without count", Ability(R"({"type": "Status", "target": {"mode": "ClosestEnemies"}, "status": "Root", "durationTicks": 5})"), {"champions[0].ability.effects[0].target", "count"}},
        {"count on the wrong mode", Ability(R"({"type": "Status", "target": {"mode": "Self", "count": 2}, "status": "Root", "durationTicks": 5})"), {"only applies to ClosestEnemies"}},
        {"LineBehindTarget without length", Ability(R"({"type": "Damage", "target": {"mode": "LineBehindTarget"}, "damageType": "True", "amount": 1})"), {"length"}},
        {"length on the wrong mode", Ability(R"({"type": "Damage", "target": {"mode": "CurrentTarget", "length": 2}, "damageType": "True", "amount": 1})"), {"only applies to LineBehindTarget"}},
        {"BonusAttackDamage without value", Ability(R"({"type": "Status", "target": "Self", "status": "BonusAttackDamage", "durationTicks": 5})"), {"value"}},
        {"BonusAttackDamage with percent", Ability(R"({"type": "Status", "target": "Self", "status": "BonusAttackDamage", "percent": 5, "value": 5, "durationTicks": 5})"), {"not \"percent\""}},
        {"value on another status", Ability(R"({"type": "Status", "target": "Self", "status": "Armor", "percent": 5, "value": 5, "durationTicks": 5})"), {"only applies to the flat bonus statuses"}},
        {"Heal without amount", Ability(R"({"type": "Heal", "target": "Self"})"), {"champions[0].ability.effects[0]", "amount"}},
        {"windowed source without a window", Ability(R"({"type": "Status", "target": "CurrentTarget", "status": "Stun",
            "duration": {"terms": [ {"source": "DamageDealtToTargetInWindow", "percent": 60} ]}})"), {"windowSeconds"}},
        {"permanent knockup", Ability(R"({"type": "Status", "target": "Self", "status": "Knockup", "permanent": true})"), {"permanent"}},
        {"bad stacking value", Ability(R"({"type": "Status", "target": "Self", "status": "Armor", "percent": 5, "durationTicks": 5, "stacking": "multiply"})"), {".stacking", "refresh"}},
    };
    for (const ChampCase& c : champCases) {
        const std::string err2 = LoadErr(Doc(Champ("\"ability\": " + c.ability)));
        bool good = err2.find("loaded without error") == std::string::npos;
        for (const char* part : c.expect) good = good && err2.find(part) != std::string::npos;
        if (!good) std::printf("  champion case \"%s\": %s\n", c.label, err2.c_str());
        CHECK(good);
    }
    // ...and the happy path parses all of them.
    std::vector<ChampionDefinition> defs;
    std::string perr;
    CHECK(w2f::ParseChampionsJson(Doc(Champ("\"ability\": " + Ability(R"({"type": "Heal", "target": {"mode": "AreaAroundSelf", "radius": 1, "includeCenter": true, "side": "Allies"},
        "amount": {"terms": [ {"source": "TargetMaxHp", "percent": 5} ]}},
        {"type": "Status", "target": {"mode": "ClosestEnemies", "count": 3}, "status": "Root", "durationSeconds": 1.5},
        {"type": "Status", "target": "AlliesInStartLine", "status": "CcImmunity", "durationTicks": 30},
        {"type": "Damage", "target": {"mode": "LineBehindTarget", "length": 2}, "damageType": "Physical", "amount": {"terms": [ {"source": "SelfArmor", "percent": 10} ]}})"))), defs, &perr));
    if (defs.size() == 1) {
        const auto& fx = defs[0].ability.effects;
        CHECK(fx.size() == 4 && std::holds_alternative<HealEffect>(fx[0].payload));
        CHECK(fx[1].target.mode == TargetMode::ClosestEnemies && fx[1].target.count == 3 && fx[2].target.mode == TargetMode::AlliesInStartLine);
        CHECK(fx[3].target.mode == TargetMode::LineBehindTarget && fx[3].target.radius == 2);
        CHECK(std::get<StatusEffect>(fx[1].payload).duration.flat == Same(45));
    } else {
        std::printf("  %s\n", perr.c_str());
    }
}

static void TestConeGeometry() {
    // The cone is the two 60-degree wedges either side of an axis: 3 hexes at range 1, 5 more at range 2 (2k+1 per ring).
    // Checked against an independent CONSTRUCTIVE definition: walk out a*axis_i + b*axis_(i+1) in axial coordinates.
    const HexCoord origins[] = {{3, 3}, {3, 4}, {10, 10}, {10, 11}};
    bool matches = true, neverBehind = true;
    for (HexCoord origin : origins) {
        for (int dir = 0; dir < hex::kDirections; ++dir) {
            for (int length = 1; length <= 4; ++length) {
                std::set<std::pair<int, int>> built;
                const hex::Axial o = hex::ToAxial(origin);
                auto axis = [&](int d) { const hex::Axial a = hex::ToAxial(hex::Neighbor(origin, d)); return hex::Axial{a.q - o.q, a.r - o.r}; };
                for (int wedge = 0; wedge < 2; ++wedge) {
                    const int i = wedge == 0 ? dir : (dir + 5) % 6;
                    const int j = wedge == 0 ? (dir + 1) % 6 : dir;
                    for (int k = 1; k <= length; ++k) {
                        for (int a = 0; a <= k; ++a) {
                            const int b = k - a;
                            const HexCoord h = hex::FromAxial({o.q + a * axis(i).q + b * axis(j).q, o.r + a * axis(i).r + b * axis(j).r});
                            built.insert({h.x, h.y});
                        }
                    }
                }
                std::set<std::pair<int, int>> tested;
                for (int y = origin.y - 8; y <= origin.y + 8; ++y) {
                    for (int x = origin.x - 8; x <= origin.x + 8; ++x) {
                        if (hex::InCone(origin, dir, {x, y}, length)) tested.insert({x, y});
                    }
                }
                matches = matches && built == tested;
                const HexCoord behind = hex::Neighbor(origin, (dir + 3) % 6);   // straight opposite: never inside
                neverBehind = neverBehind && !hex::InCone(origin, dir, behind, length);
            }
        }
    }
    CHECK(matches);
    CHECK(neverBehind);
    CHECK(!hex::InCone({3, 3}, 0, {3, 3}, 3));   // the origin itself is not part of its own cone
    // Sizes: ring k has 2k+1 hexes, so length 1 -> 3, length 2 -> 3+5 = 8, length 3 -> 8+7 = 15.
    for (int length : {1, 2, 3}) {
        int n = 0;
        for (int y = -10; y <= 20; ++y) for (int x = -10; x <= 20; ++x) n += hex::InCone({5, 5}, 2, {x, y}, length) ? 1 : 0;
        CHECK(n == (length == 1 ? 3 : length == 2 ? 8 : 15));
    }
}

// ---- Bots ---------------------------------------------------------------------------------

// ==== Phase 7: items ==============================================================================

static const char* kTestItemsJson = R"({"version": 1, "items": [
  {"id": 1, "name": "Sword", "stats": {"attackDamage": 15}},
  {"id": 2, "name": "Belt", "stats": {"hp": 200}},
  {"id": 3, "name": "Coregons Emblem", "grantsTraits": ["Coregons"]},
  {"id": 4, "name": "Protector Emblem", "grantsTraits": ["Protector"]},
  {"id": 5, "name": "Mana Orb", "stats": {"startMana": 20}},
  {"id": 6, "name": "Everything", "stats": {"armor": 10, "magicResist": 10, "abilityDamage": 5, "attackSpeedPercent": 20, "critChance": 10}}
]})";

static std::unique_ptr<ItemDatabase> MustLoadItems(const std::string& json) {
    std::string err;
    auto db = w2f::LoadItemDatabaseFromJson(json, &err);
    if (!db) std::printf("  items: %s\n", err.c_str());
    return db;
}

static void TestItemData() {
    std::string err;
    auto prod = w2f::LoadItemDatabaseFromFile(sample::ProductionItemsPath(), &err);
    CHECK(prod != nullptr);
    if (!prod) { std::printf("  %s\n", err.c_str()); return; }
    {   // The design doc's whole item system: 8 components + the Seed and the Orb, 28 legendaries, 16 emblems (Sept. 2026: Selini replaced Omnilium,
        // + Nature; the Orb's 7 class emblems).
        int components = 0, seeds = 0, legendaries = 0, emblems = 0, consumables = 0;
        for (const ItemDefinition& item : prod->All()) {
            if (item.IsConsumable()) ++consumables;
            else if (!item.IsCombined()) { (item.HasEffect() ? components : seeds) += 1; }
            else if (!item.grantsTraits.empty()) ++emblems;
            else ++legendaries;
        }
        CHECK(prod->All().size() == 63 && components == 8 && seeds == 2 && legendaries == 36 && emblems == 16 && consumables == 1);   // Items v2: the full 8x8 grid   // ... + the Item Remover
        // Every trait with a synergy has an emblem (Omnilium has none of its own; Hexa and Plant are tags).
        auto traits = sample::LoadProductionTraits();
        CHECK(traits != nullptr);
        if (traits) {
            for (const TraitDefinition& t : traits->All()) {
                if (t.breakpoints.empty() && t.paths.empty()) continue;
                bool found = false;
                for (const ItemDefinition& item : prod->All()) found = found || (item.grantsTraits.size() == 1 && item.grantsTraits[0] == t.name);
                if (!found) std::printf("  no emblem for %s\n", t.name.c_str());
                CHECK(found);
            }
        }
        // Class emblems come from the Omnilium Orb (51).
        for (ItemId id = 52; id <= 58; ++id) CHECK(prod->Find(id) && prod->Find(id)->components[0] == 51);
    }
    const ItemDefinition* sword = prod->Find(3);
    const ItemDefinition* heart = prod->Find(8);
    CHECK(sword && sword->name == "Coregons Sword" && sword->stats.attackDamage == 15 && sword->grantsTraits.empty());
    CHECK(heart && heart->stats.maxHp == 180 && heart->stats.attackDamage == 0);
    // Emblems are "+1 to the trait" and nothing else (the old placeholder carried +300 HP / +25 AD).
    const char* emblemTraits[9] = {"Coregons", "Helios", "Najmi", "Selini", "Phaisa", "Hexagon", "Assassin", "Protector", "Nature"};
    for (int i = 0; i < 9; ++i) {
        const ItemDefinition* emblem = prod->Find(static_cast<ItemId>(40 + i));
        CHECK(emblem && emblem->stats.IsEmpty() && emblem->IsCombined() && emblem->grantsTraits == std::vector<std::string>{emblemTraits[i]} && emblem->components[0] == 9);
    }
    CHECK(prod->Find(0) == nullptr && prod->Find(99) == nullptr);

    auto traits = sample::LoadProductionTraits();
    CHECK(traits != nullptr);
    if (traits) CHECK(w2f::ValidateItemTraits(*prod, *traits, &err));

    // Every stat key parses, and the hash sees every field.
    auto all = MustLoadItems(kTestItemsJson);
    CHECK(all != nullptr);
    if (all) {
        const ItemStats& s = all->Find(6)->stats;
        CHECK(s.armor == 10 && s.magicResist == 10 && s.abilityDamage == 5 && s.attackSpeedPercent == 20 && s.critChance == 10 && s.maxHp == 0);
        CHECK(all->Find(5)->stats.startMana == 20);
        CHECK(all->ContentHash() == MustLoadItems(kTestItemsJson)->ContentHash());
        CHECK(all->ContentHash() != prod->ContentHash());
        auto tweaked = MustLoadItems(R"({"version": 1, "items": [{"id": 1, "name": "Sword", "stats": {"attackDamage": 16}}]})");
        auto original = MustLoadItems(R"({"version": 1, "items": [{"id": 1, "name": "Sword", "stats": {"attackDamage": 15}}]})");
        CHECK(tweaked && original && tweaked->ContentHash() != original->ContentHash());
    }
    // A trait an item grants must exist in the trait data.
    auto ghost = MustLoadItems(R"({"version": 1, "items": [{"id": 1, "name": "Ghost Emblem", "grantsTraits": ["Nonexistent"]}]})");
    CHECK(ghost != nullptr);
    if (ghost && traits) {
        CHECK(!w2f::ValidateItemTraits(*ghost, *traits, &err) && err.find("Nonexistent") != std::string::npos && err.find("Ghost Emblem") != std::string::npos);
    }

    struct Bad { const char* json; const char* expect; };
    const Bad bad[] = {
        {R"({"version": 2, "items": []})", "version"},
        {R"({"version": 1})", "items"},
        {R"({"version": 1, "items": {}})", "array"},
        {R"({"version": 1, "items": [{"id": 1, "name": "a", "stats": {"hp": 1}, "colour": "red"}]})", "colour"},
        {R"({"version": 1, "items": [{"id": 1, "name": "a", "stats": {"hitpoints": 5}}]})", "hitpoints"},
        {R"({"version": 1, "items": [{"id": 1, "name": "a", "stats": {"critChance": 101}}]})", "critChance"},
        {R"({"version": 1, "items": [{"id": 0, "name": "a", "stats": {"hp": 1}}]})", "items[0].id"},
        {R"({"version": 1, "items": [{"id": 1, "stats": {"hp": 1}}]})", "name"},
        {R"({"version": 1, "items": [{"id": 1, "name": "a", "stats": {"hp": 1}}, {"id": 1, "name": "b", "stats": {"hp": 2}}]})", "duplicate item id"},
        {R"({"version": 1, "items": [{"id": 1, "name": "a"}]})", "does nothing"},
        {R"({"version": 1, "items": [{"id": 1, "name": "a", "grantsTraits": ["X", "X"]}]})", "twice"},
        {R"({"version": 1, "items": [{"id": 1, "name": "a", "stats": {"hp": 1.5}}]})", "hp"},
        {R"({"version": 1, "items": [{"id": 1, "name": "a", "grantsTraits": [3]}]})", "grantsTraits"},
    };
    for (const Bad& b : bad) {
        std::string e;
        auto db = w2f::LoadItemDatabaseFromJson(b.json, &e);
        const bool ok = db == nullptr && e.find(b.expect) != std::string::npos;
        if (!ok) std::printf("  wanted an error mentioning '%s' for %s, got: '%s'\n", b.expect, b.json, e.c_str());
        CHECK(ok);
    }
}

namespace {
struct ItemEventLog : IMatchListener {
    struct Entry { PlayerId player; UnitId unit; ItemId item; std::array<ItemId, kMaxItemsPerUnit> unitItems; };
    std::vector<Entry> equipped, unequipped;
    std::vector<std::vector<ItemId>> overflows;
    void OnItemEquipped(PlayerId p, const UnitInstance& u, ItemId item) override { equipped.push_back({p, u.id, item, u.items}); }
    void OnItemUnequipped(PlayerId p, const UnitInstance& u, ItemId item) override { unequipped.push_back({p, u.id, item, u.items}); }
    void OnUnitMerged(PlayerId, const UnitMerge& m) override { overflows.push_back(m.overflowItems); }
};

int CountAllItems(const MatchManager& match) {
    int n = 0;
    for (int i = 0; i < match.Players().PlayerCount(); ++i) {
        const PlayerState* p = match.Players().Get(static_cast<PlayerId>(i));
        n += static_cast<int>(p->ItemBag().size());
        for (const UnitInstance& u : p->Roster().Units()) n += u.ItemCount();
    }
    return n;
}

std::unique_ptr<MatchManager> PlanningMatch(const ChampionDatabase& db, const ItemDatabase* items, std::uint64_t seed = 1, int players = 4) {
    TestGameConfig cfg;
    cfg.match.playerCount = players;
    cfg.player.startingGold = 100;
    std::string err;
    auto match = MatchManager::Create(cfg, db, seed, nullptr, &err, items);
    if (!match) { std::printf("  PlanningMatch: %s\n", err.c_str()); return nullptr; }
    match->Start();
    while (match->Phase() != MatchPhase::Planning) match->Tick();
    return match;
}
}  // namespace

static void TestItemInventory() {
    // One champion of one cost: every shop slot is that champion, so buying three of them merges.
    std::string err;
    auto db = ChampionDatabase::Create({Def(101, "A", 1)}, &err);
    auto items = MustLoadItems(kTestItemsJson);
    CHECK(db != nullptr && items != nullptr);
    if (!db || !items) return;

    auto script = [&](ItemEventLog* log, std::vector<std::string>* trace) {
        auto match = PlanningMatch(*db, items.get());
        if (log) match->AddListener(log);
        PlayerState* p = match->PlayersMutable().Get(0);
        PlayerState* other = match->PlayersMutable().Get(1);
        auto note = [&](const char* what, ActionResult r) { if (trace) trace->push_back(std::string(what) + ":" + ToString(r)); return r; };

        CHECK(match->TryBuyShopUnit(0, 0) == ActionResult::Ok && match->TryBuyShopUnit(0, 1) == ActionResult::Ok);
        const UnitId u1 = p->Roster().BenchAt(0)->id;
        const UnitId u2 = p->Roster().BenchAt(1)->id;

        for (ItemId item : {1u, 2u, 2u, 1u, 5u}) CHECK(p->AddItemToBag(item));
        CHECK(!p->AddItemToBag(0) && !p->AddItemToBag(99));       // id 0 / unknown: refused, bag untouched
        CHECK((p->ItemBag() == std::vector<ItemId>{1, 2, 2, 1, 5}));
        const std::uint64_t before = match->StateHash();

        CHECK(note("equip1", match->TryEquipItem(0, u1, 1)) == ActionResult::Ok);
        CHECK(match->StateHash() != before);
        CHECK((p->ItemBag() == std::vector<ItemId>{2, 2, 1, 5}));           // first matching copy leaves the bag
        CHECK(note("equip1b", match->TryEquipItem(0, u1, 1)) == ActionResult::Ok);
        CHECK(note("equip4", match->TryEquipItem(0, u1, 4)) == ActionResult::InvalidItem);   // not in the bag
        CHECK(match->TryEquipItem(0, u2, 2) == ActionResult::Ok && match->TryEquipItem(0, u2, 2) == ActionResult::Ok &&
              match->TryEquipItem(0, u2, 5) == ActionResult::Ok);
        CHECK((p->Roster().Find(u1)->items == std::array<ItemId, 3>{1, 1, 0}));
        CHECK((p->Roster().Find(u2)->items == std::array<ItemId, 3>{2, 2, 5}) && p->ItemBag().empty());

        CHECK(p->AddItemToBag(1));
        CHECK(note("full", match->TryEquipItem(0, u2, 1)) == ActionResult::ItemsFull);
        CHECK((p->ItemBag() == std::vector<ItemId>{1}));                                     // a rejected equip changes nothing
        CHECK(match->TryEquipItem(0, 0xDEAD, 1) == ActionResult::InvalidUnit);
        CHECK(match->TryEquipItem(1, u1, 1) == ActionResult::InvalidItem);                  // player 1 has no such item...
        CHECK(other->AddItemToBag(1) && match->TryEquipItem(1, u1, 1) == ActionResult::InvalidUnit);   // ...and no such unit
        CHECK(match->TryEquipItem(9, u1, 1) == ActionResult::InvalidPlayer);

        CHECK(match->TryUnequipItem(0, u2, 1) == ActionResult::Ok);                          // takes the 2 from slot 1
        CHECK((p->ItemBag() == std::vector<ItemId>{1, 2}));
        CHECK((p->Roster().Find(u2)->items == std::array<ItemId, 3>{2, 0, 5}));
        CHECK(match->TryUnequipItem(0, u2, 1) == ActionResult::InvalidSlot);                 // empty slot
        CHECK(match->TryUnequipItem(0, u2, 3) == ActionResult::InvalidSlot && match->TryUnequipItem(0, u2, -1) == ActionResult::InvalidSlot);
        CHECK(match->TryUnequipItem(0, 0xDEAD, 0) == ActionResult::InvalidUnit);
        CHECK(match->TryEquipItem(0, u2, 2) == ActionResult::Ok);                            // refills the first free slot (1)
        CHECK((p->Roster().Find(u2)->items == std::array<ItemId, 3>{2, 2, 5}));

        // Merge: the third copy arrives, u1 survives (first bench slot); it keeps its items and takes the others up to
        // three; what does not fit goes to the bag. Nothing is lost.
        const int totalBefore = CountAllItems(*match);
        CHECK(match->TryBuyShopUnit(0, 2) == ActionResult::Ok);
        CHECK(p->Roster().Count() == 1);
        const UnitInstance* merged = p->Roster().Find(u1);
        CHECK(merged && merged->starLevel == 2 && (merged->items == std::array<ItemId, 3>{1, 1, 2}));
        CHECK((p->ItemBag() == std::vector<ItemId>{1, 2, 5}));
        CHECK(CountAllItems(*match) == totalBefore);       // the merge lost none
        CHECK(match->VerifyPoolIntegrity() && match->VerifyRosterLayouts());

        // Selling returns the unit's items too (in slot order).
        const int gold = p->Gold();
        CHECK(match->TrySellUnit(0, u1) == ActionResult::Ok);
        CHECK(p->Gold() == gold + PlayerState::SellValue(1, 2));
        CHECK((p->ItemBag() == std::vector<ItemId>{1, 2, 5, 1, 1, 2}) && p->Roster().Count() == 0);
        CHECK(match->VerifyPoolIntegrity());

        // (u1 was sold above.) Items follow the unit rules: in Combat only a BENCH unit may be handled -- see TestShopAndBenchDuringCombat.
        while (match->Phase() != MatchPhase::Combat) match->Tick();
        CHECK(match->TryEquipItem(0, u1, 1) == ActionResult::InvalidUnit && match->TryUnequipItem(0, u1, 0) == ActionResult::InvalidUnit);
        return match->StateHash();
    };

    ItemEventLog log;
    std::vector<std::string> traceA, traceB;
    const std::uint64_t a = script(&log, &traceA);
    const std::uint64_t b = script(nullptr, &traceB);
    CHECK(a == b && traceA == traceB);                           // same actions, same result, same state

    // The listener saw exactly the successful changes, each with the unit as it stood afterwards.
    CHECK(log.equipped.size() == 6 && log.unequipped.size() == 1);
    CHECK(log.equipped.size() >= 1 && log.equipped[0].player == 0 && log.equipped[0].item == 1 && (log.equipped[0].unitItems == std::array<ItemId, 3>{1, 0, 0}));
    CHECK(log.unequipped.size() == 1 && log.unequipped[0].item == 2 && (log.unequipped[0].unitItems == std::array<ItemId, 3>{2, 0, 5}));
    CHECK(log.overflows.size() == 1 && (log.overflows[0] == std::vector<ItemId>{2, 5}));

    // Without an item database anything non-zero may be carried (no validation is possible), and a merge still conserves.
    auto blind = PlanningMatch(*db, nullptr);
    CHECK(blind != nullptr);
    if (blind) CHECK(blind->PlayersMutable().Get(0)->AddItemToBag(77) && !blind->PlayersMutable().Get(0)->AddItemToBag(0));
}

// ==== Phase 7: snapshot / restore =================================================================

namespace {

}  

static void TestShopAndBenchDuringCombat() {
    std::string err;
    auto items = w2f::LoadItemDatabaseFromFile(sample::ProductionItemsPath(), &err);
    auto db = ChampionDatabase::Create({Def(101, "A", 1)}, &err);   // every shop slot is an A
    CHECK(items != nullptr && db != nullptr);
    if (!items || !db) return;

    {   // The exact rules, one at a time. Two A's: one fights (on the board), one waits on the bench.
        auto match = PlanningMatch(*db, items.get(), 3, 2);
        PlayerState* p = match->PlayersMutable().Get(0);
        p->AddGold(300);
        CHECK(match->TryBuyShopUnit(0, 0) == ActionResult::Ok && match->TryBuyShopUnit(0, 1) == ActionResult::Ok);
        const UnitId onBoard = p->Roster().BenchAt(0)->id;
        const UnitId onBench = p->Roster().BenchAt(1)->id;
        CHECK(match->TryMoveUnit(0, onBoard, LocationType::Board, 3, 3) == ActionResult::Ok);
        for (ItemId item : {7u, 4u, 8u, 50u, 50u, 3u}) CHECK(p->AddItemToBag(item));
        CHECK(match->TryEquipItem(0, onBoard, 7) == ActionResult::Ok && match->TryEquipItem(0, onBench, 4) == ActionResult::Ok);
        while (match->Phase() != MatchPhase::Combat) match->Tick();

        // The shop is open: reroll and XP cost gold as usual.
        const int gold = p->Gold();
        CHECK(match->TryRerollShop(0) == ActionResult::Ok && match->TryBuyXp(0) == ActionResult::Ok && p->Gold() == gold - 2 - 4);
        // A third A would have to merge with the fighter: refused (nothing changes: no gold, no unit, the slot stays).
        const int goldBefore = p->Gold();
        const std::uint64_t before = match->StateHash();
        CHECK(match->TryBuyShopUnit(0, 2) == ActionResult::UnitInCombat && p->Gold() == goldBefore && match->StateHash() == before);
        // The board is locked: no selling, moving or unequipping a unit that is on it ...
        CHECK(match->TrySellUnit(0, onBoard) == ActionResult::UnitInCombat);
        CHECK(match->TryMoveUnit(0, onBoard, LocationType::Bench, 5, 0) == ActionResult::UnitInCombat);
        CHECK(match->TryMoveUnit(0, onBench, LocationType::Board, 2, 3) == ActionResult::UnitInCombat);
        CHECK(match->TryUnequipItem(0, onBoard, 0) == ActionResult::UnitInCombat);
        CHECK(match->StateHash() == before);
        // ... but items may go onto it (demo 1.1, FEEDBACK V1): they count from the next fight. Here an Item Remover takes its gloves back.
        CHECK(match->TryEquipItem(0, onBoard, 50) == ActionResult::Ok && p->Roster().Find(onBoard)->ItemCount() == 0);
        // ... but the bench is free: equip (4 + 3 combine into Deadbeat), an Item Remover, unequip, moving between bench slots, selling.
        CHECK(match->TryEquipItem(0, onBench, 3) == ActionResult::Ok && p->Roster().Find(onBench)->items[0] == 25);
        CHECK(match->TryEquipItem(0, onBench, 50) == ActionResult::Ok && p->Roster().Find(onBench)->ItemCount() == 0);
        CHECK(match->TryEquipItem(0, onBench, 8) == ActionResult::Ok && match->TryUnequipItem(0, onBench, 0) == ActionResult::Ok);
        CHECK(match->TryMoveUnit(0, onBench, LocationType::Bench, 6, 0) == ActionResult::Ok && p->Roster().BenchAt(6) != nullptr);
        CHECK(match->TrySellUnit(0, onBench) == ActionResult::Ok && match->VerifyPoolIntegrity());
        // With the twin gone a second A is fine: it waits on the bench (one A fighting, one A benched).
        CHECK(match->TryBuyShopUnit(0, 2) == ActionResult::Ok);
        CHECK(p->Roster().BoardCount() == 1 && p->Roster().BenchCount() == 1 && p->Roster().Count() == 2);
        // Resolution locks the board the same way, and the shop is still open; Planning opens the board again.
        while (match->Phase() != MatchPhase::Resolution) match->Tick();
        CHECK(match->TrySellUnit(0, onBoard) == ActionResult::UnitInCombat && match->TryRerollShop(0) == ActionResult::Ok);
        while (match->Phase() != MatchPhase::Planning) match->Tick();
        CHECK(match->TrySellUnit(0, onBoard) == ActionResult::Ok);
    }
    {   // Copies that are all on the bench merge on the bench: two A's benched, a third bought in Combat.
        auto match = PlanningMatch(*db, items.get(), 5, 2);
        PlayerState* p = match->PlayersMutable().Get(0);
        p->AddGold(300);
        CHECK(match->TryBuyShopUnit(0, 0) == ActionResult::Ok && match->TryBuyShopUnit(0, 1) == ActionResult::Ok);
        while (match->Phase() != MatchPhase::Combat) match->Tick();
        CHECK(p->Roster().BoardCount() == 0 && match->TryBuyShopUnit(0, 2) == ActionResult::Ok);
        CHECK(p->Roster().Count() == 1 && p->Roster().Units()[0].starLevel == 2 && p->Roster().Units()[0].location == LocationType::Bench);
        CHECK(match->VerifyPoolIntegrity());
    }
    {   // No room: a full bench refuses a purchase in Combat even with empty board cells (in Planning it would have been fielded).
        auto champs = ChampionDatabase::Create([] { std::vector<ChampionDefinition> d; for (ChampionId id = 101; id <= 120; ++id) d.push_back(Def(id, "F", 1)); return d; }());
        auto match = PlanningMatch(*champs, items.get(), 9, 2);
        PlayerState* p = match->PlayersMutable().Get(0);
        p->AddGold(1000);
        for (ChampionId id = 101; p->Roster().BenchCount() < kBenchSlots; ++id) CHECK(p->AcquireUnit(champs->Find(id)) == ActionResult::Ok);
        while (match->Phase() != MatchPhase::Combat) match->Tick();
        std::size_t slot = 5;
        for (int tries = 0; tries < 60 && slot == 5; ++tries) {
            for (std::size_t i = 0; i < p->Shop().Slots().size() && slot == 5; ++i) {
                if (p->Shop().Slots()[i] != nullptr && p->Roster().CountOf(p->Shop().Slots()[i], 1) == 0) slot = i;   // one that is not a copy of what she owns
            }
            if (slot == 5) CHECK(match->TryRerollShop(0) == ActionResult::Ok);
        }
        CHECK(slot < 5 && match->TryBuyShopUnit(0, slot) == ActionResult::RosterFull);
    }
    {   // The shop rule (demo 1.1): open in every round, round 1 and Mother Nature's included; only her gift phase has no shop.
        auto motherNature = w2f::LoadMotherNatureDatabaseFromFile(sample::ProductionMotherNaturePath(), items.get(), &err);
        auto roster = w2f::LoadChampionDatabaseFromFile(sample::ProductionDataPath());
        GameConfig cfg;
        cfg.match.playerCount = 2;
        cfg.player.startingGold = 100;
        auto match = MatchManager::Create(cfg, *roster, 4, nullptr, &err, items.get(), nullptr, motherNature.get());
        CHECK(match != nullptr && motherNature != nullptr);
        if (!match) return;
        match->Start();
        while (match->Phase() != MatchPhase::Combat) match->Tick();
        CHECK(match->Round() == 1 && match->TryRerollShop(0) == ActionResult::Ok && match->TryBuyXp(0) == ActionResult::Ok);
        while (match->Round() < 2 || match->Phase() != MatchPhase::Combat) match->Tick();
        CHECK(match->Round() == 2 && match->TryRerollShop(0) == ActionResult::Ok);   // round 2: open in Combat
        while (match->Round() < 3 || match->Phase() != MatchPhase::MotherNature) match->Tick();
        CHECK(match->TryBuyXp(0) == ActionResult::WrongPhase && match->TryRerollShop(0) == ActionResult::WrongPhase);   // her phase: gifts only
        while (match->Phase() != MatchPhase::Combat) match->Tick();
        CHECK(match->Round() == 3 && match->TryRerollShop(0) == ActionResult::Ok);
        while (match->Phase() != MatchPhase::Resolution) match->Tick();
        CHECK(match->TryRerollShop(0) == ActionResult::Ok);
    }
}

// ---- golden fights ---------------------------------------------------------------------------------------------------------------------
// A dozen fixed fights on the PRODUCTION data (the real champions, synergies and items) with their exact results recorded in tests/golden/fights.golden:
// the event count, the last tick, the winner and the log's checksum. CI runs this on every platform and compiler: the fights must come out the same
// everywhere, byte for byte, and no engine change may alter a fight unnoticed. After an INTENDED change to the combat rules or to data/*.json,
// run `make golden` (or `w2f_tests --update-golden`) and commit the new file together with the change.
#ifndef W2F_GOLDEN_DIR
#define W2F_GOLDEN_DIR "tests/golden"
#endif

namespace {

}  

static void TestSnapshotChainedActionFuzz() {
    // Shop/roster/item actions chosen at random (from the test's own generator) and applied to two matches: A is never
    // restored; B is snapshotted and replaced by its own restored copy every 25 actions. Every result and every state hash
    // must agree, the pool must balance, and eventually a player is eliminated while the chain keeps going. A tiny roster
    // (two 1-cost, one 2-cost champions) makes merges, sold-out pools and full benches routine.
    std::string err;
    auto db = ChampionDatabase::Create({Def(101, "A", 1), Def(102, "B", 1), Def(201, "C", 2)}, &err);
    auto items = MustLoadItems(kTestItemsJson);
    CHECK(db != nullptr && items != nullptr);
    if (!db || !items) return;

    TestGameConfig cfg;
    cfg.match.playerCount = 4;
    cfg.match.motherNatureTicks = 1;
    cfg.match.planningTicks = 1'000'000;   // stay in Planning for the whole fuzz
    cfg.player.startingGold = 200;
    cfg.pool.copiesPerTier = {{9, 6, 18, 12, 10}};   // scarce: sell-outs happen
    for (auto& row : cfg.shop.dropRatesByLevel) row = {{70, 30, 0, 0, 0}};
    auto make = [&]() {
        auto m = MatchManager::Create(cfg, *db, 555, nullptr, &err, items.get());
        m->Start();
        m->Tick();
        return m;
    };
    auto a = make();
    auto b = make();
    CHECK(a && b && a->Phase() == MatchPhase::Planning);
    if (!a || !b || a->Phase() != MatchPhase::Planning) return;

    Rng dice(2024, 77);
    int restores = 0, mismatches = 0, merges = 0, sells = 0, equips = 0, unequips = 0, soldOut = 0, eliminated = 0, refused = 0, accepted = 0;
    std::string firstProblem;
    auto both = [&](auto&& action) {
        const auto ra = action(*a);
        const auto rb = action(*b);
        if (ra != rb) { ++mismatches; if (firstProblem.empty()) firstProblem = "results differ"; }
        if (ra == ActionResult::Ok) ++accepted; else ++refused;
        return ra;
    };
    ItemEventLog mergeCounter;
    a->AddListener(&mergeCounter);

    for (int step = 0; step < 3000; ++step) {
        const PlayerId who = static_cast<PlayerId>(dice.NextBelow(4));
        const std::uint32_t kind = dice.NextBelow(11);
        const PlayerState& pa = *a->Players().Get(who);
        const std::size_t unitCount = pa.Roster().Count();
        const UnitId unit = unitCount == 0 ? 0xBAD : pa.Roster().Units()[dice.NextBelow(static_cast<std::uint32_t>(unitCount))].id;
        switch (kind) {
            case 0: both([&](MatchManager& m) { return m.TryRerollShop(who); }); break;
            case 1: case 2: {
                const std::size_t slot = dice.NextBelow(6);   // slot 5 does not exist: rejected identically
                both([&](MatchManager& m) { return m.TryBuyShopUnit(who, slot); });
                break;
            }
            case 3: both([&](MatchManager& m) { return m.TryBuyXp(who); }); break;
            case 4: if (both([&](MatchManager& m) { return m.TrySellUnit(who, unit); }) == ActionResult::Ok) ++sells; break;
            case 5: {
                const bool bench = dice.NextBelow(2) == 0;
                const int x = static_cast<int>(dice.NextBelow(bench ? kBenchSlots : kBoardColumns));
                const int y = bench ? 0 : static_cast<int>(dice.NextBelow(kBoardRows));
                both([&](MatchManager& m) { return m.TryMoveUnit(who, unit, bench ? LocationType::Bench : LocationType::Board, x, y); });
                break;
            }
            case 6: {
                const ItemId item = static_cast<ItemId>(1 + dice.NextBelow(6));
                a->PlayersMutable().Get(who)->AddItemToBag(item);
                b->PlayersMutable().Get(who)->AddItemToBag(item);
                break;
            }
            case 7: case 8: {
                const auto& bag = pa.ItemBag();
                const ItemId item = bag.empty() ? 1 : bag[dice.NextBelow(static_cast<std::uint32_t>(bag.size()))];
                if (both([&](MatchManager& m) { return m.TryEquipItem(who, unit, item); }) == ActionResult::Ok) ++equips;
                break;
            }
            case 9: {
                const int slot = static_cast<int>(dice.NextBelow(4));
                if (both([&](MatchManager& m) { return m.TryUnequipItem(who, unit, slot); }) == ActionResult::Ok) ++unequips;
                break;
            }
            default:
                a->PlayersMutable().Get(who)->AddGold(30);
                b->PlayersMutable().Get(who)->AddGold(30);
                break;
        }
        soldOut += a->Pool().RemainingInTier(1) == 0 ? 1 : 0;
        if (step == 1800) {   // a player is knocked out mid-fuzz (units and shop go back to the pool); the chain must carry on
            for (MatchManager* m : {a.get(), b.get()}) m->PlayersMutable().EliminatePlayer(3, 4);
            ++eliminated;
        }

        if (step % 25 == 24) {
            const auto bytes = b->Snapshot();
            auto next = MatchManager::Restore(bytes, cfg, *db, nullptr, &err, items.get());
            if (!next) { ++mismatches; if (firstProblem.empty()) firstProblem = "restore failed: " + err; break; }
            if (next->Snapshot() != bytes) { ++mismatches; if (firstProblem.empty()) firstProblem = "re-snapshot differs"; }
            b = std::move(next);
            ++restores;
            if (a->Snapshot() != b->Snapshot()) { ++mismatches; if (firstProblem.empty()) firstProblem = "A and B snapshots differ"; }
        }
        if (a->StateHash() != b->StateHash()) { ++mismatches; if (firstProblem.empty()) firstProblem = "state hashes differ at step " + std::to_string(step); }
        if (!a->VerifyPoolIntegrity() || !b->VerifyPoolIntegrity() || !a->VerifyRosterLayouts() || !b->VerifyRosterLayouts()) {
            ++mismatches;
            if (firstProblem.empty()) firstProblem = "integrity broke at step " + std::to_string(step);
        }
        if (mismatches > 0) break;
    }
    merges = static_cast<int>(mergeCounter.overflows.size());
    if (!firstProblem.empty()) std::printf("  %s\n", firstProblem.c_str());
    CHECK(mismatches == 0);
    CHECK(restores >= 100);
    CHECK(merges > 10 && sells > 20 && equips > 20 && unequips > 5 && eliminated == 1 && soldOut > 0);
    CHECK(accepted > 500 && refused > 300);
    std::printf("  %d restores; %d merges, %d sells, %d equips, %d unequips; %d accepted / %d refused actions\n", restores, merges, sells, equips, unequips, accepted, refused);
}

// ==== Phase 8: stages, PvE rounds, drops, player damage, streaks, automatic snapshots ==================

namespace {

struct RoundRecorder : IMatchListener {
    struct Damage { PlayerId player; int damage; int health; int round; };
    struct Drop { PlayerId player; PveDrop drop; int round; };
    struct Income { PlayerId player; int round; IncomeBreakdown income; };
    struct Snap { int round; std::vector<std::uint8_t> bytes; std::uint64_t matchHashAtThatMoment; MatchPhase phase; int ticks; };
    const MatchManager* match = nullptr;
    std::vector<Damage> damages;
    std::vector<Drop> drops;
    std::vector<Income> incomes;
    std::vector<Snap> snaps;
    std::vector<PlayerId> eliminated;
    int freeUnits = 0;
    void OnPlayerDamaged(PlayerId p, int damage, int health) override { damages.push_back({p, damage, health, match ? match->Round() : 0}); }
    void OnPveDrop(PlayerId p, const PveDrop& d) override { drops.push_back({p, d, match ? match->Round() : 0}); }
    void OnIncomeGranted(PlayerId p, int round, const IncomeBreakdown& i) override { incomes.push_back({p, round, i}); }
    void OnPlayerEliminated(PlayerId p, int) override { eliminated.push_back(p); }
    void OnUnitBought(PlayerId, const UnitInstance&, int gold) override { freeUnits += gold == 0 ? 1 : 0; }
    void OnAutoSnapshot(int round, const std::vector<std::uint8_t>& bytes) override {
        snaps.push_back({round, bytes, match ? match->StateHash() : 0, match ? match->Phase() : MatchPhase::NotStarted, match ? match->TicksInPhase() : -1});
    }
};

// A stand-in simulator with scripted results, so the rules around a fight can be tested without fighting.
// PvP: the lower seat wins (or everything is a draw); PvE: everyone wins or everyone loses. The winner keeps 1 + round % 5 units.
class RuleSimulator : public ICombatSimulator {
public:
    bool drawAll = false;
    bool winPve = true;
    std::vector<CombatOutcome> Simulate(const CombatContext& ctx) override {
        std::vector<CombatOutcome> out;
        for (const Matchup& m : ctx.matchups) {
            CombatOutcome o;
            o.matchup = m;
            if (!drawAll) {
                if (m.awayIsMonsters) o.winner = winPve ? CombatWinner::Home : CombatWinner::Away;
                else o.winner = m.home < m.away ? CombatWinner::Home : CombatWinner::Away;
                o.winnerSurvivors = 1 + ctx.round % 5;
            }
            out.push_back(std::move(o));
        }
        return out;
    }
};

int Survivors(int round) { return 1 + round % 5; }

}  // namespace

static void TestStageStructureAndPveRounds() {
    MatchConfig m;   // defaults: stage 1 = 3 rounds, later stages = 7; PvE = 1-1, 1-2, 1-3 and X-7
    struct Case { int round, stage, inStage; bool pve; };
    const Case cases[] = {{1, 1, 1, true}, {2, 1, 2, true}, {3, 1, 3, true}, {4, 2, 1, false}, {9, 2, 6, false}, {10, 2, 7, true},
                          {11, 3, 1, false}, {16, 3, 6, false}, {17, 3, 7, true}, {24, 4, 7, true}, {25, 5, 1, false}, {0, 1, 1, true}};
    for (const Case& c : cases) {
        const StageRound sr = m.StageOf(c.round);
        const bool ok = sr.stage == c.stage && sr.roundInStage == c.inStage && m.IsPveRound(c.round) == c.pve;
        if (!ok) std::printf("  round %d -> %d-%d pve=%d (wanted %d-%d pve=%d)\n", c.round, sr.stage, sr.roundInStage, m.IsPveRound(c.round), c.stage, c.inStage, c.pve);
        CHECK(ok);
    }
    // Every stage has exactly one PvE round after stage 1 (the seventh).
    int pveInLaterStages = 0;
    for (int r = 4; r <= 4 + 7 * 10 - 1; ++r) pveInLaterStages += m.IsPveRound(r) ? 1 : 0;
    CHECK(pveInLaterStages == 10);

    MatchConfig custom;
    custom.firstStageRounds = 4;
    custom.roundsPerStage = 5;
    custom.firstStagePveRounds = 2;
    custom.pveRoundInLaterStages = 3;
    CHECK(custom.IsPveRound(1) && custom.IsPveRound(2) && !custom.IsPveRound(3) && !custom.IsPveRound(4));
    CHECK(custom.StageOf(5).stage == 2 && custom.StageOf(5).roundInStage == 1 && custom.IsPveRound(7) && !custom.IsPveRound(6));
    CHECK(custom.StageOf(9).stage == 2 && custom.StageOf(9).roundInStage == 5 && custom.StageOf(10).stage == 3 && custom.IsPveRound(12) && !custom.IsPveRound(11));
    custom.pveRoundInLaterStages = 0;
    CHECK(!custom.IsPveRound(7) && custom.IsPveRound(1));   // 0 = no PvE after stage 1

    // Validation.
    const auto rejects = [](auto edit, const char* mention) {
        GameConfig c;
        edit(c);
        std::string e;
        const bool bad = !c.Validate(&e) && e.find(mention) != std::string::npos;
        if (!bad) std::printf("  config edit not rejected as expected (%s): '%s'\n", mention, e.c_str());
        return bad;
    };
    CHECK(rejects([](GameConfig& c) { c.match.firstStageRounds = 0; }, "stages"));
    CHECK(rejects([](GameConfig& c) { c.match.roundsPerStage = 0; }, "stages"));
    CHECK(rejects([](GameConfig& c) { c.match.firstStagePveRounds = 4; }, "firstStagePveRounds"));
    CHECK(rejects([](GameConfig& c) { c.match.pveRoundInLaterStages = 8; }, "pveRoundInLaterStages"));
    CHECK(rejects([](GameConfig& c) { c.damage.baseDamageByStage.clear(); }, "baseDamageByStage"));
    CHECK(rejects([](GameConfig& c) { c.damage.baseDamageByStage = {2, -1}; }, "baseDamageByStage"));
    CHECK(rejects([](GameConfig& c) { c.damage.perSurvivingUnit = -1; }, "perSurvivingUnit"));
    CHECK(GameConfig{}.Validate());
}

static void TestPlayerDamageFormula() {
    GameConfig cfg;   // baseDamageByStage = {0, 2, 5, 8, 11, 14, 18} (demo 1.1: steeper), +1 per surviving unit
    CHECK(cfg.PlayerDamage(4, 0) == 2 && cfg.PlayerDamage(4, 3) == 5);       // 2-1: stage 2
    CHECK(cfg.PlayerDamage(10, 4) == 6);                                     // 2-7 is still stage 2
    CHECK(cfg.PlayerDamage(11, 0) == 5 && cfg.PlayerDamage(18, 2) == 8 + 2); // stage 3 / stage 4
    CHECK(cfg.PlayerDamage(25, 1) == 11 + 1 && cfg.PlayerDamage(32, 1) == 14 + 1);
    CHECK(cfg.PlayerDamage(39, 0) == 18 && cfg.PlayerDamage(500, 5) == 18 + 5);   // stage 7; beyond the table: the last entry repeats
    CHECK(cfg.PlayerDamage(4, -3) == 2);                                     // nonsense survivor counts never heal
    cfg.damage.baseDamageByStage = {7};
    cfg.damage.perSurvivingUnit = 3;
    CHECK(cfg.PlayerDamage(1, 2) == 13 && cfg.PlayerDamage(99, 0) == 7);
    CHECK(GameConfig{}.ContentHash() != cfg.ContentHash());
}

static void TestPvpDamageAndElimination() {
    auto db = sample::MakeCombatDatabase();
    CHECK(db != nullptr);
    if (!db) return;
    TestGameConfig cfg;
    cfg.match.playerCount = 4;
    cfg.player.startingHealth = 30;
    cfg.player.startingGold = 20;
    cfg.match.planningTicks = 60;
    cfg.match.motherNatureTicks = 30;
    cfg.match.combatTicks = 60;
    cfg.match.resolutionTicks = 30;
    auto match = MatchManager::Create(cfg, *db, 77, std::make_unique<RuleSimulator>());
    RoundRecorder rec;
    rec.match = match.get();
    match->AddListener(&rec);
    std::vector<sample::ScriptedPlayer> players;
    for (int s = 0; s < 4; ++s) players.emplace_back(static_cast<PlayerId>(s));
    match->Start();

    std::map<PlayerId, int> lostSoFar;
    bool integrity = true, damagePerFightRight = true;
    std::vector<std::size_t> eventsAtResolution;
    for (int tick = 0; tick < 200000 && !match->IsFinished(); ++tick) {
        for (auto& p : players) p.Tick(*match);
        const std::size_t before = rec.damages.size();
        const MatchPhase phaseBefore = match->Phase();
        match->Tick();
        integrity = integrity && match->VerifyPoolIntegrity() && match->VerifyRosterLayouts();
        if (phaseBefore != MatchPhase::Resolution && match->Phase() == MatchPhase::Resolution) {
            // This tick resolved the round: one damage event per real loser, each exactly the formula's value.
            std::size_t expectedEvents = 0;
            for (const CombatOutcome& o : match->CurrentCombatOutcomes()) {
                const bool nobodyHurt = o.winner == CombatWinner::Draw || (o.winner == CombatWinner::Home && o.matchup.awayIsGhost);
                expectedEvents += nobodyHurt ? 0 : 1;
            }
            damagePerFightRight = damagePerFightRight && rec.damages.size() - before == expectedEvents;
            for (std::size_t i = before; i < rec.damages.size(); ++i) {
                damagePerFightRight = damagePerFightRight && rec.damages[i].damage == cfg.PlayerDamage(match->Round(), Survivors(match->Round()));
            }
        }
    }
    CHECK(match->IsFinished() && integrity && damagePerFightRight);
    CHECK(match->Winner() == 0);   // the lowest seat wins every fight it is in

    // Bookkeeping: health = start - everything taken; the eliminated are exactly the ones who reached 0 or less.
    std::map<PlayerId, int> taken;
    for (const auto& d : rec.damages) {
        taken[d.player] += d.damage;
        CHECK(d.health == cfg.player.startingHealth - taken[d.player]);
    }
    for (PlayerId p = 0; p < 4; ++p) {
        const PlayerState& ps = *match->Players().Get(p);
        CHECK(ps.Health() == cfg.player.startingHealth - taken[p]);
        CHECK(ps.IsAlive() == (p == 0) && ps.IsAlive() == (ps.Health() > 0));
        if (!ps.IsAlive()) {
            CHECK(ps.Roster().Count() == 0);   // their units went back to the shared pool
            for (const ChampionDefinition* slot : ps.Shop().Slots()) CHECK(slot == nullptr);
            CHECK(ps.Placement() >= 2 && ps.Placement() <= 4);
        }
    }
    CHECK(taken[0] == 0);
    CHECK(match->Players().Get(0)->Placement() == 1);
    CHECK(rec.eliminated.size() == 3);
    // Eliminations happen in order of who was hurt first / most, and the placements say so: earlier out = worse place.
    for (std::size_t i = 0; i < rec.eliminated.size(); ++i) {
        CHECK(match->Players().Get(rec.eliminated[i])->Placement() == 4 - static_cast<int>(i));
    }
    // With everything returned, the pool holds every copy the winner does not own.
    int winnerCopies = 0;
    for (const UnitInstance& u : match->Players().Get(0)->Roster().Units()) winnerCopies += SharedChampionPool::CopiesForStarLevel(u.starLevel);
    for (const ChampionDefinition* slot : match->Players().Get(0)->Shop().Slots()) winnerCopies += slot ? 1 : 0;
    int outside = 0;
    for (const ChampionDefinition& def : db->All()) outside += match->Pool().InitialCopies(def.id) - match->Pool().Remaining(def.id);
    CHECK(outside == winnerCopies);

    // A hit larger than the remaining health leaves it negative and still eliminates.
    for (PlayerId dead : rec.eliminated) {
        int lastHealth = 1;
        for (const auto& d : rec.damages) lastHealth = d.player == dead ? d.health : lastHealth;
        CHECK(lastHealth <= 0);   // the blow that removed them took them to 0 or below
    }
}

static void TestDrawsGhostsAndDamageAccounting() {
    auto db = sample::MakeCombatDatabase();
    CHECK(db != nullptr);
    if (!db) return;
    {   // Draws: nobody takes damage and streaks are untouched.
        TestGameConfig cfg;
        cfg.match.playerCount = 4;
        auto sim = std::make_unique<RuleSimulator>();
        sim->drawAll = true;
        auto match = MatchManager::Create(cfg, *db, 3, std::move(sim));
        RoundRecorder rec;
        rec.match = match.get();
        match->AddListener(&rec);
        match->Start();
        for (int tick = 0; tick < 100000 && match->Round() < 6; ++tick) match->Tick();
        CHECK(match->Round() >= 6 && rec.damages.empty());
        for (PlayerId p = 0; p < 4; ++p) CHECK(match->Players().Get(p)->Health() == 100 && match->Players().Get(p)->Streak() == 0);
    }
    {   // An odd table: the leftover player fights a ghost. A ghost's owner is never hurt and never earns a result; only the
        // real player in the fight can take damage.
        TestGameConfig cfg;
        cfg.match.playerCount = 3;
        cfg.player.startingHealth = 100000;
        auto match = MatchManager::Create(cfg, *db, 8, std::make_unique<RuleSimulator>());
        RoundRecorder rec;
        rec.match = match.get();
        match->AddListener(&rec);
        match->Start();
        bool accounting = true;
        int ghostFights = 0;
        for (int tick = 0; tick < 100000 && match->Round() < 40; ++tick) {
            const std::size_t before = rec.damages.size();
            const MatchPhase phaseBefore = match->Phase();
            match->Tick();
            if (phaseBefore != MatchPhase::Resolution && match->Phase() == MatchPhase::Resolution) {
                std::map<PlayerId, int> expected;
                for (const CombatOutcome& o : match->CurrentCombatOutcomes()) {
                    ghostFights += o.matchup.awayIsGhost ? 1 : 0;
                    const PlayerId loser = o.winner == CombatWinner::Home ? o.matchup.away : o.matchup.home;
                    const bool loserIsGhost = o.winner == CombatWinner::Home && o.matchup.awayIsGhost;
                    if (!loserIsGhost) expected[loser] += cfg.PlayerDamage(match->Round(), Survivors(match->Round()));
                    accounting = accounting && o.damageToLoser == (loserIsGhost ? 0 : cfg.PlayerDamage(match->Round(), Survivors(match->Round())));
                }
                std::map<PlayerId, int> seen;
                for (std::size_t i = before; i < rec.damages.size(); ++i) seen[rec.damages[i].player] += rec.damages[i].damage;
                accounting = accounting && seen == expected;
            }
        }
        CHECK(accounting && ghostFights > 20);
    }
}

static void TestStreakIncome() {
    auto db = sample::MakeCombatDatabase();
    CHECK(db != nullptr);
    if (!db) return;
    // Seat 0's results by round: W W W W L W D W W. (Every round is PvP here.)
    class Script : public ICombatSimulator {
    public:
        std::vector<CombatOutcome> Simulate(const CombatContext& ctx) override {
            static const char kResults[] = "WWWWLWDWW";
            const char r = kResults[(ctx.round - 1) % 9];
            std::vector<CombatOutcome> out;
            for (const Matchup& m : ctx.matchups) {
                CombatOutcome o;
                o.matchup = m;
                const bool seat0Home = m.home == 0;
                o.winner = r == 'D' ? CombatWinner::Draw : ((r == 'W') == seat0Home ? CombatWinner::Home : CombatWinner::Away);
                o.winnerSurvivors = 2;
                out.push_back(o);
            }
            return out;
        }
    };
    TestGameConfig cfg;
    cfg.match.playerCount = 2;
    cfg.player.startingHealth = 1'000'000;
    cfg.player.startingGold = 0;
    auto match = MatchManager::Create(cfg, *db, 1, std::make_unique<Script>());
    RoundRecorder rec;
    rec.match = match.get();
    match->AddListener(&rec);
    match->Start();
    std::vector<int> streaks0, streaks1;
    int lastRound = 0;
    for (int tick = 0; tick < 100000 && match->Round() <= 10; ++tick) {
        match->Tick();
        if (match->Phase() == MatchPhase::Planning && match->Round() != lastRound) {
            lastRound = match->Round();
            streaks0.push_back(match->Players().Get(0)->Streak());
            streaks1.push_back(match->Players().Get(1)->Streak());
        }
    }
    // Streak entering rounds 1..10: 0, 1, 2, 3, 4, -1(seat 0 lost round 5), 1, 1(draw), 2, 3.
    streaks0.resize(10);
    streaks1.resize(10);
    CHECK((streaks0 == std::vector<int>{0, 1, 2, 3, 4, -1, 1, 1, 2, 3}));
    CHECK((streaks1 == std::vector<int>{0, -1, -2, -3, -4, 1, -1, -1, -2, -3}));   // the mirror image: the other seat's streak is the opposite
    // The bonus paid at the start of each round follows the streak it starts with: |2-3| -> +1, 4 -> +2, 5+ -> +3, less -> 0,
    // for win AND loss streaks alike.
    std::map<PlayerId, std::vector<int>> paid;
    for (const auto& i : rec.incomes) paid[i.player].push_back(i.income.streakGold);
    CHECK(paid[0].size() >= 10 && paid[1].size() >= 10);
    const std::vector<int> expected = {0, 0, 1, 1, 2, 0, 0, 0, 1, 1};
    CHECK((std::vector<int>(paid[0].begin(), paid[0].begin() + 10) == expected));
    CHECK((std::vector<int>(paid[1].begin(), paid[1].begin() + 10) == expected));   // a loss streak pays the same as a win streak
    // The whole income is reported, and it is what the player really got.
    CHECK(rec.incomes[0].income.baseGold == 2 && rec.incomes[0].round == 1);

    // A longer streak reaches the top tier (+3 from 5 in a row) and stays there.
    PlayerConfig pc;
    CHECK(pc.streakBonuses.size() == 3 && pc.streakBonuses[0].minStreak == 2 && pc.streakBonuses[0].bonusGold == 1 &&
          pc.streakBonuses[1].minStreak == 4 && pc.streakBonuses[1].bonusGold == 2 && pc.streakBonuses[2].minStreak == 5 && pc.streakBonuses[2].bonusGold == 3);
}

namespace {

}  // namespace

static void TestEncounterDataAndSelection() {
    auto champions = ProdDb();
    auto items = w2f::LoadItemDatabaseFromFile(sample::ProductionItemsPath());
    std::string err;
    auto prod = w2f::LoadEncounterDatabaseFromFile(sample::ProductionPvePath(), champions.get(), items.get(), &err);
    CHECK(champions && items && prod != nullptr);
    if (!prod) { std::printf("  %s\n", err.c_str()); return; }
    CHECK(prod->Monsters().All().size() == 4 && prod->All().size() == 8 && prod->DefaultDrops().size() == 3);   // gold, champion, a component (demo 2.1)
    // 1-1 / 1-2 / 1-3 have their own boards; demo 1.7: X-7 has a boss board per stage (2..5) and stage 6+ falls to the any-stage one (id 8).
    CHECK(prod->Select(1, 1, 0)->id == 1 && prod->Select(1, 2, 0)->id == 2 && prod->Select(1, 3, 0)->id == 3);
    CHECK(prod->Select(2, 7, 0)->id == 4 && prod->Select(3, 7, 99)->id == 5 && prod->Select(4, 7, 1)->id == 6 && prod->Select(5, 7, 1)->id == 7);
    CHECK(prod->Select(6, 7, 0)->id == 8 && prod->Select(9, 7, 5)->id == 8);
    CHECK(prod->Select(2, 2, 0) == nullptr && prod->Select(1, 4, 0) == nullptr);
    // The boss has its own table (gold, a component, a rare Seed / Orb; from stage 4 also a finished item); the others use the defaults.
    CHECK(prod->DropsFor(*prod->Find(4)).size() == 3 && prod->DropsFor(*prod->Find(6)).size() == 4 && &prod->DropsFor(*prod->Find(1)) == &prod->DefaultDrops());
    // Demo 2.1 (FEEDBACK V11): every item line names its items (no "any item": that made 29% of the drops emblems) and no line drops an emblem, a finished
    // item before stage 4, or a random Item Remover after 1-1.
    for (const EncounterDefinition& e : prod->All()) {
        std::vector<const PveDropEntry*> lines;
        for (const PveDropEntry& d : prod->DropsFor(e)) lines.push_back(&d);
        for (const PveDropEntry& d : e.guaranteed) lines.push_back(&d);
        for (const PveDropEntry* d : lines) {
            if (d->type != PveDropType::Item) continue;
            CHECK(!d->items.empty());
            for (ItemId id : d->items) {
                const ItemDefinition* item = items->Find(id);
                CHECK(item != nullptr && item->grantsTraits.empty());
                if (item != nullptr && item->IsCombined()) CHECK(e.stage == 0 || e.stage >= 4);
                if (item != nullptr && item->IsConsumable()) CHECK(e.id == 1);
            }
        }
    }
    // Monsters are outside the champions' database and disjoint from it.
    for (const ChampionDefinition& m : prod->Monsters().All()) CHECK(champions->Find(m.id) == nullptr);
    CHECK(prod->ContentHash() == w2f::LoadEncounterDatabaseFromFile(sample::ProductionPvePath(), champions.get(), items.get())->ContentHash());

    // Specificity and seeded tie-breaks.
    auto mk = [&](std::vector<EncounterDefinition> encounters) {
        std::vector<ChampionDefinition> monsters = {Fighter(10001, 50, 0, 1)};
        monsters[0].name = "M";
        std::vector<PveDropEntry> drops(1);
        drops[0].minGold = drops[0].maxGold = 1;
        return EncounterDatabase::Create(monsters, std::move(encounters), drops, nullptr, nullptr, &err);
    };
    auto enc = [](std::uint32_t id, int stage, int round) {
        EncounterDefinition e;
        e.id = id;
        e.name = "E" + std::to_string(id);
        e.stage = stage;
        e.round = round;
        e.units = {MonsterPlacement{10001, 1, 3, 3}};
        return e;
    };
    auto db = mk({enc(1, 0, 0), enc(2, 0, 7), enc(3, 2, 0), enc(4, 2, 7), enc(5, 0, 7)});
    CHECK(db != nullptr);
    if (db) {
        CHECK(db->Select(2, 7, 0)->id == 4 && db->Select(2, 7, 1)->id == 4);         // exact stage+round beats everything
        CHECK(db->Select(2, 3, 0)->id == 3);                                        // exact stage beats "any"
        CHECK(db->Select(5, 7, 0)->id == 2 && db->Select(5, 7, 1)->id == 5 && db->Select(5, 7, 2)->id == 2);   // ties: the roll picks
        CHECK(db->Select(5, 1, 0)->id == 1 && db->Select(5, 1, 123456)->id == 1);   // only the catch-all matches
    }

    struct Bad { std::function<void(std::vector<ChampionDefinition>&, std::vector<EncounterDefinition>&, std::vector<PveDropEntry>&)> edit; const char* mention; };
    const Bad bad[] = {
        {[](auto&, auto& e, auto&) { e[0].id = 0; }, "id 0"},
        {[](auto&, auto& e, auto&) { e.push_back(e[0]); }, "reuses"},
        {[](auto&, auto& e, auto&) { e[0].units.clear(); }, "no monsters"},
        {[](auto&, auto& e, auto&) { e[0].units[0].monster = 424242; }, "not defined"},
        {[](auto&, auto& e, auto&) { e[0].units.push_back(e[0].units[0]); }, "same cell"},
        {[](auto&, auto& e, auto&) { e[0].units[0].x = kBoardColumns; }, "outside the board"},
        {[](auto&, auto& e, auto&) { e[0].units[0].starLevel = 4; }, "star level"},
        {[](auto&, auto& e, auto&) { e[0].stage = -1; }, "stage and round"},
        {[](auto&, auto&, auto& d) { d.clear(); }, "no drops"},
        {[](auto&, auto&, auto& d) { d[0].weight = 0; }, "weight"},
        {[](auto&, auto&, auto& d) { d[0].minGold = 5; d[0].maxGold = 2; }, "minGold"},
        {[](auto&, auto&, auto& d) { d[0].type = PveDropType::Champion; d[0].tiers = {6}; }, "tier"},
        {[](auto&, auto&, auto& d) { d[0].type = PveDropType::Champion; d[0].tiers.clear(); }, "at least one tier"},
        {[](auto&, auto&, auto& d) { d[0].type = PveDropType::Item; d[0].items = {77}; }, "not in the item data"},
        {[](auto& m, auto&, auto&) { m[0].traits = {"Helios"}; }, "traits"},
        {[](auto& m, auto&, auto&) { m[0].stats.maxHp = {{0, 0, 0}}; }, "combat stats"},
    };
    for (const Bad& b : bad) {
        std::vector<ChampionDefinition> monsters = {Fighter(10001, 50, 0, 1)};
        monsters[0].name = "M";
        std::vector<EncounterDefinition> encounters = {enc(1, 1, 1)};
        std::vector<PveDropEntry> drops(1);
        drops[0].minGold = drops[0].maxGold = 1;
        b.edit(monsters, encounters, drops);
        std::string e;
        auto made = EncounterDatabase::Create(monsters, encounters, drops, nullptr, nullptr, &e);
        const bool ok = made == nullptr && e.find(b.mention) != std::string::npos;
        if (!ok) std::printf("  expected an error mentioning '%s', got '%s'\n", b.mention, e.c_str());
        CHECK(ok);
    }
    {   // A monster with a champion's id is refused (ids appear in the event stream).
        std::vector<ChampionDefinition> monsters = {Fighter(kChampionAlesk, 50, 0, 1)};
        monsters[0].name = "Clash";
        std::vector<PveDropEntry> drops(1);
        drops[0].minGold = drops[0].maxGold = 1;
        std::string e;
        auto made = EncounterDatabase::Create(monsters, {enc(1, 1, 1)}, drops, champions.get(), nullptr, &e);
        CHECK(made == nullptr && e.find("same id as a champion") != std::string::npos);
    }

    // The loader: errors carry the JSON path.
    struct BadJson { std::string json; const char* mention; };
    const std::string okMonsters = R"("monsters": [{"id": 10001, "name": "M", "stats": {"hp": 50, "armor": 0, "magicResist": 0, "attackDamage": 1, "attackSpeed": 1.0, "range": 1}}])";
    const std::string okUnit = R"({"monster": 10001, "x": 1, "y": 1})";
    const auto wrap = [&](const std::string& encounterBody, const std::string& extra = "") {
        return R"({"version": 1, )" + okMonsters + extra + R"(, "encounters": [{"id": 1, "name": "E", "units": [)" + okUnit + R"(])" + encounterBody + R"(}]})";
    };
    const std::string drops = R"(, "defaultDrops": [{"type": "Gold", "minGold": 1, "maxGold": 2}])";
    const BadJson badJson[] = {
        {R"({"version": 2, "monsters": [], "encounters": []})", "version"},
        {R"({"version": 1, "encounters": []})", "monsters"},
        {R"({"version": 1, "monsters": []})", "encounters"},
        {R"({"version": 1, "monsters": {}, "encounters": []})", "array"},
        {R"({"version": 1, "monsters": [], "encounters": [], "colour": 1})", "colour"},
        {R"({"version": 1, "monsters": [{"id": 10001, "name": "M", "stats": {"hp": 5, "armor": 0, "magicResist": 0, "attackDamage": 1, "attackSpeed": 1.0}}], "encounters": []})", "range"},
        {wrap(R"(, "colour": "red")", drops), "colour"},
        {wrap(R"(, "stage": -1)", drops), "stage"},
        {wrap("", ""), "no drops"},
        {R"({"version": 1, "monsters": [], "encounters": [{"id": 1, "name": "E", "units": [{"monster": 10001, "x": 7, "y": 0}]}]})", "x"},
        {R"({"version": 1, "monsters": [], "encounters": [{"id": 1, "name": "E", "units": [{"monster": 10001, "x": 1, "y": 4}]}]})", "y"},
        {R"({"version": 1, "monsters": [], "encounters": [{"id": 1, "name": "E", "units": [{"monster": 10001, "y": 1}]}]})", "x"},
        {wrap(R"(, "drops": [{"type": "Loot", "weight": 1}])"), "Loot"},
        {wrap(R"(, "drops": [{"type": "Gold"}])"), "minGold"},
        {wrap(R"(, "drops": [{"type": "Item", "minGold": 1}])"), "minGold"},
        {wrap(R"(, "drops": [{"type": "Gold", "minGold": 1, "maxGold": 2, "tiers": [1]}])"), "tiers"},
        {wrap(R"(, "drops": [{"type": "Champion"}])"), "tiers"},
        {wrap(R"(, "drops": [{"type": "Champion", "tiers": [9]}])"), "tiers[0]"},
        {wrap(R"(, "drops": [{"type": "Gold", "weight": 0, "minGold": 1, "maxGold": 2}])"), "weight"},
        {wrap(R"(, "drops": [{"type": "Item", "items": [99]}])"), "not in the item data"},
    };
    for (const BadJson& b : badJson) {
        std::string e;
        auto made = w2f::LoadEncounterDatabaseFromJson(b.json, champions.get(), items.get(), &e);
        const bool ok = made == nullptr && e.find(b.mention) != std::string::npos;
        if (!ok) std::printf("  wanted an error mentioning '%s' for %.90s..., got '%s'\n", b.mention, b.json.c_str(), e.c_str());
        CHECK(ok);
    }
    // Monsters need no cost, and a cost is tolerated.
    CHECK(w2f::LoadEncounterDatabaseFromJson(wrap("", drops), champions.get(), items.get(), &err) != nullptr);
    CHECK(w2f::LoadEncounterDatabaseFromFile("/nonexistent/pve.json", nullptr, nullptr, &err) == nullptr && err.find("cannot open") != std::string::npos);
}

// ---------------------------------------------------------------------------------------------------------------------------------------------------
// Shop lock: a locked shop keeps its offer through the automatic refresh at the start of the next round; an unlocked one is refreshed. The lock is in the state hash and the snapshot.
// ---------------------------------------------------------------------------------------------------------------------------------------------------
static void TestShopLock() {
    auto db = sample::MakeCombatDatabase();
    auto match = PlanningMatch(*db, nullptr);
    const auto offer = [&](PlayerId id) {
        std::vector<ChampionId> ids;
        for (const ChampionDefinition* slot : match->Players().Get(id)->Shop().Slots()) ids.push_back(slot != nullptr ? slot->id : 0);
        return ids;
    };
    const auto nextPlanning = [&] {
        const int round = match->Round();
        for (int guard = 0; guard < 400000 && !(match->Phase() == MatchPhase::Planning && match->Round() > round); ++guard) match->Tick();
        return match->Phase() == MatchPhase::Planning && match->Round() > round;
    };
    const std::uint64_t hashBefore = match->StateHash();
    const auto bytesBefore = match->Snapshot();
    CHECK(match->TrySetShopLock(0, true) == ActionResult::Ok && match->Players().Get(0)->ShopLocked() && !match->Players().Get(1)->ShopLocked());
    CHECK(match->StateHash() != hashBefore && match->Snapshot() != bytesBefore);   // the lock is part of the state
    CHECK(match->TrySetShopLock(99, true) == ActionResult::InvalidPlayer);

    const std::vector<ChampionId> kept = offer(0), other = offer(1);
    CHECK(nextPlanning());
    CHECK(offer(0) == kept);        // locked: the same five champions
    CHECK(offer(1) != other);       // not locked: a fresh offer
    CHECK(match->VerifyPoolIntegrity());

    // Buying and rerolling still work while locked, and the lock stays.
    match->PlayersMutable().Get(0)->AddGold(50);
    CHECK(match->TryRerollShop(0) == ActionResult::Ok && match->Players().Get(0)->ShopLocked());
    const std::vector<ChampionId> rerolled = offer(0);
    CHECK(nextPlanning());
    CHECK(offer(0) == rerolled && match->Players().Get(0)->ShopLocked());   // it keeps the rerolled offer, not the old one

    // Unlocked: refreshed again.
    CHECK(match->TrySetShopLock(0, false) == ActionResult::Ok && !match->Players().Get(0)->ShopLocked());
    CHECK(nextPlanning());
    CHECK(offer(0) != rerolled);
    CHECK(match->VerifyPoolIntegrity());
}

// ---------------------------------------------------------------------------------------------------------------------------------------------------
// Combining two components of the item BAG into a finished item (combine_items): recipes, either order, the same component twice, refusals change nothing.
// ---------------------------------------------------------------------------------------------------------------------------------------------------
static void TestCombineBagItems() {
    std::string err;
    auto items = w2f::LoadItemDatabaseFromFile(sample::ProductionItemsPath(), &err);
    auto db = ChampionDatabase::Create({Def(101, "A", 1)}, &err);
    CHECK(items != nullptr && db != nullptr);
    if (!items || !db) return;
    struct BagLog : ItemEventLog {
        struct Combo { PlayerId player; ItemId first, second, result; };
        std::vector<Combo> combos;
        void OnBagItemsCombined(PlayerId p, ItemId a, ItemId b, ItemId r) override { combos.push_back({p, a, b, r}); }
    } events;
    auto match = PlanningMatch(*db, items.get());
    match->AddListener(&events);
    PlayerState* p = match->PlayersMutable().Get(0);
    for (ItemId item : {3u, 4u, 3u, 9u, 6u, 24u}) CHECK(p->AddItemToBag(item));   // Sword, Vest, Sword, Seed, Stick, Soul's Sword (finished)
    const int total = CountAllItems(*match);

    // Refusals change nothing: not in the bag, no recipe, a finished item, a component with itself when only one copy, another player's bag.
    const std::uint64_t before = match->StateHash();
    CHECK(match->TryCombineItems(0, 3, 5) == ActionResult::InvalidItem);      // Bow is not in the bag
    CHECK(match->TryCombineItems(0, 9, 24) == ActionResult::InvalidItem);     // a Seed + a finished item is no recipe (Items v2: every component pair is one)
    CHECK(match->TryCombineItems(0, 24, 3) == ActionResult::InvalidItem);     // a finished item never combines
    CHECK(match->TryCombineItems(0, 9, 9) == ActionResult::InvalidItem);      // one Seed only
    CHECK(match->TryCombineItems(1, 3, 3) == ActionResult::InvalidItem);      // player 1's bag is empty
    CHECK(match->TryCombineItems(0, 0, 3) == ActionResult::InvalidItem);
    CHECK(match->StateHash() == before && events.combos.empty());

    // The real thing: either order, the finished item lands in the bag, the two components are gone.
    const ItemId sword = 3, seed = 9;
    const ItemDefinition* soulsSword = items->FindCombination(sword, sword);
    const ItemDefinition* emblem = items->FindCombination(seed, sword);
    CHECK(soulsSword != nullptr && emblem != nullptr);
    if (!soulsSword || !emblem) return;
    const ItemDefinition* vestEmblem = items->FindCombination(seed, 4);
    CHECK(vestEmblem != nullptr && match->TryCombineItems(0, 4, seed) == ActionResult::Ok);   // the other order works too (a Seed and a Vest make an Emblem)
    CHECK(vestEmblem && std::count(p->ItemBag().begin(), p->ItemBag().end(), vestEmblem->id) == 1);
    const std::size_t bagBefore = p->ItemBag().size();
    CHECK(match->TryCombineItems(0, sword, sword) == ActionResult::Ok);          // the same component twice needs two copies: it has two
    CHECK(std::count(p->ItemBag().begin(), p->ItemBag().end(), soulsSword->id) == 2);   // (it already held one Soul's Sword, id 24)
    CHECK(p->ItemBag().size() == bagBefore - 1);
    CHECK(match->TryCombineItems(0, sword, sword) == ActionResult::InvalidItem);   // both Swords are used up now
    CHECK(events.combos.size() == 2 && events.combos[1].first == sword && events.combos[1].second == sword && events.combos[1].result == soulsSword->id);
    CHECK(CountAllItems(*match) == total - 2);   // each combination consumes two items and creates one
    CHECK(match->VerifyPoolIntegrity());
}

// ==== Phase 10: item combination, auras, unified event triggers, summons, ability crits ====================================

namespace {

std::unique_ptr<ItemDatabase> P10Items() {
    std::string err;
    auto db = w2f::LoadItemDatabaseFromFile(sample::Phase10ItemsPath(), &err);
    if (!db) std::printf("  phase10_items.json: %s\n", err.c_str());
    return db;
}

AbilityDefinition Hook(AbilityId id, CastTrigger trigger, std::vector<AbilityEffect> effects, int count = 0, int maxTriggers = 0) {
    AbilityDefinition a;
    a.id = id;
    a.name = "hook";
    a.trigger = trigger;
    a.attackCount = count;
    a.maxTriggers = maxTriggers;
    a.effects = std::move(effects);
    return a;
}

struct ComboLog : IMatchListener {
    struct Entry { PlayerId player; ItemCombination combination; std::array<ItemId, 3> unitItems; };
    std::vector<Entry> combined;
    std::vector<ItemId> equipped;
    void OnItemEquipped(PlayerId, const UnitInstance&, ItemId item) override { equipped.push_back(item); }
    void OnItemsCombined(PlayerId p, const UnitInstance& u, const ItemCombination& c) override { combined.push_back({p, c, u.items}); }
};

}  // namespace

static void TestItemRecipeData() {
    auto items = P10Items();
    CHECK(items != nullptr);
    if (!items) return;
    // Lookups: either order, same-with-same, and finished items never combine.
    CHECK(items->FindCombination(1, 2) && items->FindCombination(1, 2)->id == 10 && items->FindCombination(2, 1)->id == 10);
    CHECK(items->FindCombination(1, 1) && items->FindCombination(1, 1)->id == 16);   // Helmet + Helmet = Big Helmet
    CHECK(items->FindCombination(9, 3)->id == 40 && items->FindCombination(3, 9)->id == 40);   // Seed + Sword = Coregons Emblem
    CHECK(items->FindCombination(10, 1) == nullptr && items->FindCombination(1, 99) == nullptr && items->FindCombination(0, 1) == nullptr && items->FindCombination(2, 9) && items->FindCombination(2, 9)->id == 42);
    CHECK(items->IsComponent(1) && items->IsComponent(9) && !items->IsComponent(10) && !items->IsComponent(99));
    CHECK(items->Find(10)->IsCombined() && !items->Find(1)->IsCombined() && !items->Find(9)->HasEffect());
    // The Seed has no effect of its own but is legal, because recipes use it.
    // Every stat / aura / hook of Sayona's Casket arrived.
    const ItemDefinition* casket = items->Find(10);
    CHECK(casket->stats.armor == 13 && casket->stats.magicResist == 13 && casket->stats.manaRegenMilli == 2000 && casket->auras.size() == 1 &&
          casket->auras[0].side == TargetSide::Enemies && casket->auras[0].radius == 2 && casket->auras[0].status == StatusType::MagicResist && casket->auras[0].amount == -30);
    const ItemDefinition* guardians = items->Find(12);
    CHECK(guardians->abilities.size() == 1 && guardians->abilities[0].trigger == CastTrigger::OnTakeBasicAttackDamage && guardians->abilities[0].attackCount == 6);
    CHECK(items->Find(14)->abilities[0].trigger == CastTrigger::OnTakeAbilityDamage && items->Find(21)->abilities[0].trigger == CastTrigger::OnDealDamage &&
          items->Find(23)->abilities[1].trigger == CastTrigger::OnHpDropBelowPercent && items->Find(23)->abilities[1].thresholdPercent == 30 &&
          items->Find(27)->abilities[0].damageFilter == DamageFilter::Basic && items->Find(36)->abilities[0].effects.size() == 1);

    // The database refuses broken recipes.
    struct Bad { std::function<void(std::vector<ItemDefinition>&)> edit; const char* mention; };
    static const auto base = [](ItemId id, const char* name, int armor) {   // static: the table's captureless lambdas below use it
        ItemDefinition d;
        d.id = id;
        d.name = name;
        d.stats.armor = armor;
        return d;
    };
    const Bad bad[] = {
        {[](auto& v) { v[2].components = {1, 99}; }, "does not exist"},
        {[](auto& v) { v[2].components = {1, 0}; }, "two components"},
        {[](auto& v) { v.push_back(v[2]); v.back().id = 4; v.back().name = "Twin"; }, "same two components"},
        {[](auto& v) { v.push_back(base(5, "Twin2", 0)); v.back().components = {2, 1}; }, "same two components"},   // the same recipe written the other way round
        {[](auto& v) { v.push_back(base(4, "Third", 0)); v.back().components = {3, 1}; v.push_back(base(5, "Fourth", 1)); v.back().components = {4, 2}; }, "itself a combination"},
        {[](auto& v) { v[2].components = {3, 3}; }, "made from itself"},
        {[](auto& v) { v.push_back(base(4, "Nothing", 0)); }, "does nothing"},
        {[](auto& v) { v[0].abilities.push_back(Hook(0, CastTrigger::OnCast, {Eff(TargetSpec::Self(), Stat(StatusType::Armor, 30, 5))})); }, "without an id"},
        {[](auto& v) { v[0].abilities.push_back(Hook(5, CastTrigger::Mana, {Eff(TargetSpec::Self(), Stat(StatusType::Armor, 30, 5))})); }, "mana"},   // an item has no mana bar
        {[](auto& v) { v[0].abilities.push_back(Hook(5, CastTrigger::OnHpDropBelowPercent, {Eff(TargetSpec::Self(), Stat(StatusType::Armor, 30, 5))})); }, "thresholdPercent"},
        {[](auto& v) { AuraDefinition a; a.radius = 0; a.amount = -30; v[0].auras.push_back(a); }, "radius"},
        {[](auto& v) { AuraDefinition a; a.radius = 2; a.amount = 0; v[0].auras.push_back(a); }, "does nothing"},
        {[](auto& v) { AuraDefinition a; a.radius = 2; a.amount = 5; a.status = StatusType::Stun; v[0].auras.push_back(a); }, "cannot apply Stun"},
    };
    int index = 0;
    for (const Bad& b : bad) {
        std::vector<ItemDefinition> v = {base(1, "A", 5), base(2, "B", 5), base(3, "AB", 0)};
        v[2].components = {1, 2};
        b.edit(v);
        std::string err;
        auto made = ItemDatabase::Create(v, &err);
        const bool ok = made == nullptr && err.find(b.mention) != std::string::npos;
        if (!ok) std::printf("  recipe case %d: wanted an error mentioning '%s', got '%s'\n", index, b.mention, err.c_str());
        CHECK(ok);
        ++index;
    }
    // The hash notices recipes, hooks and auras (a snapshot refuses different item data).
    std::vector<ItemDefinition> v1 = {base(1, "A", 5), base(2, "B", 5), base(3, "AB", 1)};
    v1[2].components = {1, 2};
    std::vector<ItemDefinition> v2 = v1;
    v2[2].components = {2, 1};   // same recipe, other order: it is the SAME item...
    std::vector<ItemDefinition> v3 = v1;
    v3[2].abilities.push_back(Hook(9, CastTrigger::OnCast, {Eff(TargetSpec::Self(), Stat(StatusType::Armor, 30, 5))}));
    std::vector<ItemDefinition> v4 = v1;
    AuraDefinition aura;
    aura.radius = 2;
    aura.amount = -10;
    v4[2].auras.push_back(aura);
    const auto h1 = ItemDatabase::Create(v1)->ContentHash();
    CHECK(ItemDatabase::Create(v3)->ContentHash() != h1 && ItemDatabase::Create(v4)->ContentHash() != h1 && ItemDatabase::Create(v2)->ContentHash() != h1);   // ...but written differently, so hashed differently
}

static void TestItemCombinationOnUnits() {
    auto items = P10Items();
    auto db = ChampionDatabase::Create({Def(101, "A", 1), Def(102, "B", 1)});
    CHECK(items != nullptr && db != nullptr);
    if (!items || !db) return;

    // ---- roster level: the rules of combining ----
    {
        UnitRoster roster(0, items.get());
        const UnitId u = roster.Add(db->Find(101)).unit.id;
        ItemCombination c;
        CHECK(roster.EquipItem(u, 1, &c) == ActionResult::Ok && c.result == 0);                       // the first component just sits there
        CHECK((roster.Find(u)->items == std::array<ItemId, 3>{1, 0, 0}));
        CHECK(roster.EquipItem(u, 2, &c) == ActionResult::Ok && c.first == 1 && c.second == 2 && c.result == 10);   // the second one completes it
        CHECK((roster.Find(u)->items == std::array<ItemId, 3>{10, 0, 0}));                             // both consumed, ONE item left
        // A finished item does not combine further; an unrelated component takes the next slot.
        CHECK(roster.EquipItem(u, 1, &c) == ActionResult::Ok && c.result == 0 && (roster.Find(u)->items == std::array<ItemId, 3>{10, 1, 0}));
        // Order does not matter, and the result lands in the partner's slot.
        CHECK(roster.EquipItem(u, 4, &c) == ActionResult::Ok && c.first == 1 && c.result == 12 && (roster.Find(u)->items == std::array<ItemId, 3>{10, 12, 0}));
        // Full unit (3 items) + a component that combines with one of them: allowed, it needs no free slot.
        CHECK(roster.EquipItem(u, 2, &c) == ActionResult::Ok && c.result == 0 && (roster.Find(u)->items == std::array<ItemId, 3>{10, 12, 2}));   // Water has no partner among 10 / 12
        CHECK(roster.EquipItem(u, 1, &c) == ActionResult::Ok && c.first == 2 && c.result == 10);                                          // Helmet + Water: the 3rd slot combined
        CHECK((roster.Find(u)->items == std::array<ItemId, 3>{10, 12, 10}));
        CHECK(roster.EquipItem(u, 5, &c) == ActionResult::ItemsFull && c.result == 0);                                                     // ...but Bow has no partner and no room
        CHECK((roster.Find(u)->items == std::array<ItemId, 3>{10, 12, 10}));
        // Same-with-same, and Seed + component = emblem.
        const UnitId v = roster.Add(db->Find(102)).unit.id;
        CHECK(roster.EquipItem(v, 1) == ActionResult::Ok && roster.EquipItem(v, 1, &c) == ActionResult::Ok && c.result == 16);
        CHECK(roster.EquipItem(v, 9) == ActionResult::Ok && roster.EquipItem(v, 3, &c) == ActionResult::Ok && c.first == 9 && c.result == 40);
        CHECK((roster.Find(v)->items == std::array<ItemId, 3>{16, 40, 0}));
        // Without an item database nothing ever combines.
        UnitRoster plain(0);
        const UnitId w = plain.Add(db->Find(101)).unit.id;
        CHECK(plain.EquipItem(w, 1, &c) == ActionResult::Ok && plain.EquipItem(w, 2, &c) == ActionResult::Ok && c.result == 0 && (plain.Find(w)->items == std::array<ItemId, 3>{1, 2, 0}));
    }

    // ---- through the match: bag, events, merges, sells ----
    {
        auto match = PlanningMatch(*db, items.get());
        CHECK(match != nullptr);
        if (!match) return;
        ComboLog log;
        match->AddListener(&log);
        PlayerState* p = match->PlayersMutable().Get(0);
        CHECK(match->TryBuyShopUnit(0, 0) == ActionResult::Ok);
        const UnitId u = p->Roster().BenchAt(0)->id;
        for (ItemId item : {1u, 2u, 1u, 3u}) CHECK(p->AddItemToBag(item));
        CHECK(match->TryEquipItem(0, u, 1) == ActionResult::Ok);
        CHECK(log.combined.empty());
        CHECK(match->TryEquipItem(0, u, 2) == ActionResult::Ok);
        CHECK(log.combined.size() == 1 && log.combined[0].player == 0 && log.combined[0].combination.result == 10 && (log.combined[0].unitItems == std::array<ItemId, 3>{10, 0, 0}));
        CHECK((log.equipped == std::vector<ItemId>{1, 2}));                                   // the equip events still fire for both, then the combination
        CHECK((p->ItemBag() == std::vector<ItemId>{1, 3}));                                    // both consumed from the bag side; the result lives on the unit
        CHECK(match->TryEquipItem(0, u, 3) == ActionResult::Ok && match->TryEquipItem(0, u, 1) == ActionResult::Ok);   // Sword + Helmet -> Soldiers' Soul
        CHECK(log.combined.size() == 2 && log.combined[1].combination.result == 11);
        CHECK((p->Roster().Find(u)->items == std::array<ItemId, 3>{10, 11, 0}) && p->ItemBag().empty());
        // Unequipping gives back the FINISHED item (combinations are not undone).
        CHECK(match->TryUnequipItem(0, u, 1) == ActionResult::Ok && (p->ItemBag() == std::vector<ItemId>{11}));
        CHECK(match->TryEquipItem(0, u, 11) == ActionResult::Ok);
        // Selling brings the finished item home too.
        const int gold = p->Gold();
        CHECK(match->TrySellUnit(0, u) == ActionResult::Ok && p->Gold() > gold);
        CHECK((p->ItemBag() == std::vector<ItemId>{10, 11}) && match->VerifyPoolIntegrity());
        // A snapshot with combined items in a bag and on units restores exactly.
        CHECK(match->TryBuyShopUnit(0, 1) == ActionResult::Ok);
        CHECK(match->TryEquipItem(0, p->Roster().BenchAt(0)->id, 10) == ActionResult::Ok);
        std::string err;
        auto again = MatchManager::Restore(match->Snapshot(), match->Config(), *db, nullptr, &err, items.get());
        CHECK(again != nullptr && again->StateHash() == match->StateHash());
    }

    // ---- merges: items carried onto the survivor combine too, and nothing is lost ----
    {
        UnitRoster roster(0, items.get());
        const UnitId a = roster.Add(db->Find(101)).unit.id;
        const UnitId b = roster.Add(db->Find(101)).unit.id;
        CHECK(roster.EquipItem(a, 1) == ActionResult::Ok && roster.EquipItem(b, 2) == ActionResult::Ok);
        const auto added = roster.Add(db->Find(101));
        CHECK(added.merges.size() == 1);
        const UnitInstance* merged = roster.Find(a);
        CHECK(merged && merged->starLevel == 2 && (merged->items == std::array<ItemId, 3>{10, 0, 0}));   // Helmet (survivor) + Water (carried) = Casket
        CHECK(added.merges[0].combinations.size() == 1 && added.merges[0].combinations[0].result == 10 && added.merges[0].overflowItems.empty());
        // Conservation with overflow: the survivor is already full of unrelated items.
        UnitRoster r2(0, items.get());
        const UnitId x = r2.Add(db->Find(102)).unit.id;
        r2.Add(db->Find(102));
        for (ItemId item : {10u, 11u, 12u}) CHECK(r2.EquipItem(x, item) == ActionResult::Ok);   // three finished items: nothing combines (Items v2: every component pair does)
        const UnitId y = r2.Units()[1].id;
        CHECK(r2.EquipItem(y, 13) == ActionResult::Ok);
        const auto merged2 = r2.Add(db->Find(102));
        CHECK(merged2.merges.size() == 1 && (merged2.merges[0].overflowItems == std::vector<ItemId>{13}) && merged2.merges[0].combinations.empty());
    }
}

namespace {

ChampionDefinition SoulDef(ChampionId id, int hp = 100, int damage = 10) {
    ChampionDefinition d = Fighter(id, hp, 0, damage);
    d.name = "Soul";
    d.summon = true;
    return d;
}

}  

static void TestSummonsAreNotSoldOrOwned() {
    // A summon-only champion is in the database (so effects can find it) but not in the shop, the pool, or any roster.
    std::vector<ChampionDefinition> defs;
    for (int i = 0; i < 5; ++i) {
        ChampionDefinition d = Def(static_cast<ChampionId>(101 + i), "One", 1);
        d.stats.maxHp = Same(100);
        d.stats.attackDamage = Same(10);
        defs.push_back(d);
    }
    ChampionDefinition soul = SoulDef(9101);
    soul.cost = 1;   // even claiming a cost in the shop's tier changes nothing
    defs.push_back(soul);
    auto db = ChampionDatabase::Create(defs);
    CHECK(db != nullptr);
    if (!db) return;
    auto match = PlanningMatch(*db, nullptr, 3, 2);
    CHECK(match != nullptr);
    if (!match) return;
    CHECK(match->Pool().InitialCopies(9101) == 0 && match->Pool().Remaining(9101) == 0);
    int sellable = 0;
    for (ChampionId id = 101; id <= 105; ++id) sellable += match->Pool().InitialCopies(id);
    CHECK(sellable == 5 * 29);   // only the five sellable champions have copies: 29 each
    PlayerState* p = match->PlayersMutable().Get(0);
    p->AddGold(10000);
    bool everOffered = false;
    for (int i = 0; i < 300; ++i) {
        if (match->TryRerollShop(0) != ActionResult::Ok) break;
        for (const ChampionDefinition* slot : p->Shop().Slots()) everOffered = everOffered || (slot != nullptr && slot->id == 9101);
    }
    CHECK(!everOffered);
    CHECK(match->VerifyPoolIntegrity());
}

static void TestPhase10Loader() {
    const char* full = R"({"version": 1, "champions": [
      { "id": 9101, "name": "Ghoul", "summon": true,
        "stats": { "hp": 100, "armor": 0, "magicResist": 0, "attackDamage": 10, "attackSpeed": 1.0, "range": 1 },
        "passive": { "id": 1, "name": "Ghostly", "effects": [ { "type": "Status", "target": "Self", "status": "Untargetable", "permanent": true } ] },
        "triggers": [ { "id": 2, "name": "Echo", "trigger": "OnAllyDealDamage", "damageFilter": "Any", "effects": [
            { "type": "Damage", "target": "TriggerVictim", "damageType": "Magic", "amount": { "terms": [ { "source": "TriggerDamage", "percent": 5 } ] } } ] } ] },
      { "id": 1, "name": "Necro", "cost": 3,
        "stats": { "hp": 500, "armor": 10, "magicResist": 10, "attackDamage": 30, "attackSpeed": 0.8, "range": 2, "maxMana": 60 },
        "ability": { "id": 3, "name": "Raise", "trigger": "Mana", "effects": [
            { "type": "Summon", "target": "Self", "champion": 9101, "count": [1, 2, 3], "maxHp": { "terms": [ { "source": "HighestAllyMaxHp", "percent": 25 } ] }, "attackDamage": 50 } ] },
        "triggers": [
          { "id": 4, "name": "Thorns", "trigger": "OnTakeBasicAttackDamage", "attackCount": 3, "maxTriggers": 2, "effects": [
              { "type": "Damage", "target": "TriggerAttacker", "damageType": "Magic", "amount": 10 } ] },
          { "id": 5, "name": "Last stand", "trigger": "OnHpDropBelowPercent", "thresholdPercent": 30, "maxTriggers": 1, "effects": [
              { "type": "Shield", "target": "Self", "amount": 100, "durationSeconds": 3 } ] },
          { "id": 6, "name": "Feast", "trigger": "OnDealDamage", "damageFilter": "Basic", "effects": [ { "type": "Mana", "target": "Self", "amount": 2 } ] },
          { "id": 7, "name": "Spellproof", "trigger": "OnCritTaken", "effects": [ { "type": "Status", "target": "Self", "status": "SpellShield", "durationSeconds": 4 } ] },
          { "id": 8, "name": "Cast", "trigger": "OnCast", "effects": [ { "type": "Status", "target": "Self", "status": "AbilityCrit", "durationSeconds": 2 } ] },
          { "id": 9, "name": "Nth", "trigger": "EveryNthAttack", "attackCount": 4, "effects": [ { "type": "Status", "target": "Self", "status": "AbilityPower", "percent": 5, "permanent": true } ] },
          { "id": 10, "name": "OnAtk", "trigger": "OnBasicAttack", "effects": [ { "type": "Status", "target": "Self", "status": "BonusManaRegen", "value": 250, "permanent": true } ] } ],
        "auras": [ { "side": "Enemies", "radius": 2, "status": "Armor", "amount": -10 }, { "side": "Allies", "radius": 1, "status": "BonusArmor", "amount": 5, "includeSelf": true } ] } ]})";
    std::string err;
    auto db = w2f::LoadChampionDatabaseFromJson(full, &err);
    CHECK(db != nullptr);
    if (!db) { std::printf("  %s\n", err.c_str()); return; }
    const ChampionDefinition* ghoul = db->Find(9101);
    const ChampionDefinition* necro = db->Find(1);
    CHECK(ghoul && ghoul->summon && ghoul->cost == 1 && ghoul->triggers.size() == 1 && ghoul->triggers[0].trigger == CastTrigger::OnAllyDealDamage);   // a summon needs no cost
    CHECK(necro && !necro->summon && necro->triggers.size() == 7 && necro->auras.size() == 2);
    if (!necro) return;
    const auto* summon = std::get_if<SummonEffect>(&necro->ability.effects[0].payload);
    CHECK(summon && summon->champion == 9101 && summon->count.flat == StarValue({{1, 2, 3}}) && summon->maxHp.terms.size() == 1 &&
          summon->maxHp.terms[0].source == StatSource::HighestAllyMaxHp && summon->attackDamage.flat == Same(50));
    const auto& t = necro->triggers;
    CHECK(t[0].trigger == CastTrigger::OnTakeBasicAttackDamage && t[0].attackCount == 3 && t[0].maxTriggers == 2 && t[0].effects[0].target.mode == TargetMode::TriggerAttacker);
    CHECK(t[1].trigger == CastTrigger::OnHpDropBelowPercent && t[1].thresholdPercent == 30 && t[1].maxTriggers == 1);
    CHECK(t[2].damageFilter == DamageFilter::Basic && std::holds_alternative<ManaEffect>(t[2].effects[0].payload));
    CHECK(t[3].trigger == CastTrigger::OnCritTaken && t[4].trigger == CastTrigger::OnCast && t[5].trigger == CastTrigger::EveryNthAttack && t[6].trigger == CastTrigger::OnBasicAttack);
    CHECK(necro->auras[0].side == TargetSide::Enemies && necro->auras[0].radius == 2 && necro->auras[0].status == StatusType::Armor && necro->auras[0].amount == -10 &&
          necro->auras[1].includeSelf && necro->auras[1].amount == 5);
    // The hash notices a changed trigger.
    std::string changed = full;
    changed.replace(changed.find("\"thresholdPercent\": 30"), std::string("\"thresholdPercent\": 30").size(), "\"thresholdPercent\": 31");
    auto db2 = w2f::LoadChampionDatabaseFromJson(changed, &err);
    CHECK(db2 != nullptr && db2->ContentHash() != db->ContentHash());

    // The mistakes a designer can make, each with a specific message.
    const std::string effect = R"({"type": "Status", "target": "Self", "status": "BonusArmor", "value": 1, "permanent": true})";
    const auto champion = [&](const std::string& extra) {
        return R"({"version": 1, "champions": [
          { "id": 9101, "name": "Ghoul", "summon": true, "stats": { "hp": 100, "armor": 0, "magicResist": 0, "attackDamage": 10, "attackSpeed": 1.0, "range": 1 } },
          { "id": 1, "name": "X", "cost": 1, "stats": { "hp": 100, "armor": 0, "magicResist": 0, "attackDamage": 10, "attackSpeed": 1.0, "range": 1, "maxMana": 50 }, )" + extra + "} ]}";
    };
    const auto trig = [&](const std::string& fields, const std::string& eff = "") {
        return champion(R"("triggers": [ { "id": 4, "name": "t", )" + fields + R"(, "effects": [ )" + (eff.empty() ? effect : eff) + " ] } ]");
    };
    struct Bad { std::string json; const char* mention; };
    const std::vector<Bad> bad = {
        {trig(R"("trigger": "OnRespawn")"), "OnRespawn"},
        {trig(R"("trigger": "OnDealDamage", "thresholdPercent": 30)"), "thresholdPercent only applies"},
        {trig(R"("trigger": "OnHpDropBelowPercent")"), "thresholdPercent must be 1..99"},
        {trig(R"("trigger": "OnHpDropBelowPercent", "thresholdPercent": 100)"), ".thresholdPercent"},
        {trig(R"("trigger": "OnCast", "damageFilter": "Basic")"), "damageFilter only applies"},
        {trig(R"("trigger": "OnDealDamage", "damageFilter": "Physical")"), "Physical"},
        {trig(R"("trigger": "OnDealDamage", "maxTriggers": 0)"), ".maxTriggers"},
        {trig(R"("trigger": "OnDealDamage", "castLockTicks": 5)"), "cannot have a cast lock"},
        {trig(R"("trigger": "Mana")"), "'triggers' holds hooks"},
        {trig(R"("trigger": "OnCast")", R"({"type": "Damage", "target": "TriggerVictim", "damageType": "True", "amount": 5})"), "only exist for damage hooks"},
        {trig(R"("trigger": "OnCast")", R"({"type": "Heal", "target": "Self", "amount": { "terms": [ { "source": "TriggerDamage", "percent": 10 } ] }})"), "TriggerDamage source only exists"},
        {trig(R"("trigger": "OnCast")", R"({"type": "Summon", "target": "CurrentTarget", "champion": 9101})"), "must target Self"},
        {trig(R"("trigger": "OnCast")", R"({"type": "Summon", "target": "Self", "champion": 9101, "count": 0})"), "summons nothing"},
        {trig(R"("trigger": "OnCast")", R"({"type": "Summon", "target": "Self", "champion": 9101, "count": 9})"), "0..8"},
        {trig(R"("trigger": "OnCast")", R"({"type": "Summon", "target": "Self"})"), "champion"},
        {trig(R"("trigger": "OnCast")", R"({"type": "Summon", "target": "Self", "champion": 1})"), "not marked"},
        {trig(R"("trigger": "OnCast")", R"({"type": "Summon", "target": "Self", "champion": 4242})"), "does not exist"},
        {trig(R"("trigger": "OnCast")", R"({"type": "Mana", "target": "Self"})"), "amount"},
        {champion(R"("auras": [ { "side": "Enemies", "radius": 2, "status": "Stun", "amount": 5 } ])"), "cannot apply Stun"},
        {champion(R"("auras": [ { "side": "Enemies", "radius": 0, "status": "Armor", "amount": -5 } ])"), ".radius"},
        {champion(R"("auras": [ { "radius": 2, "status": "Armor", "amount": -5 } ])"), "side"},
        {champion(R"("auras": [ { "side": "Enemies", "radius": 2, "status": "Armor", "amount": -5, "colour": 1 } ])"), "colour"},
        {champion(R"("summon": 3)"), "summon"},
        {champion(R"("traits": ["Coregons"], "summon": true)"), "no synergy"},
    };
    int index = 0;
    for (const Bad& b : bad) {
        std::string e;
        const bool loaded = w2f::LoadChampionDatabaseFromJson(b.json, &e) != nullptr;
        const bool ok = !loaded && e.find(b.mention) != std::string::npos;
        if (!ok) std::printf("  loader case %d: wanted an error mentioning '%s', got %s'%s'\n", index, b.mention, loaded ? "NO ERROR " : "", e.c_str());
        CHECK(ok);
        ++index;
    }
    // (the last case above listed a summon WITH traits on champion X, so it fails on X's own `summon` + `traits`)

    // Items: components / abilities / auras / manaRegen in items.json, and their mistakes.
    struct BadItem { const char* json; const char* mention; };
    const BadItem badItems[] = {
        {R"({"version": 1, "items": [ {"id": 1, "name": "A", "stats": {"armor": 1}}, {"id": 2, "name": "B", "stats": {"armor": 1}}, {"id": 3, "name": "C", "components": [1, 2, 1], "stats": {"armor": 1}} ]})", "exactly two"},
        {R"({"version": 1, "items": [ {"id": 1, "name": "A", "stats": {"armor": 1}}, {"id": 3, "name": "C", "components": [1, 9], "stats": {"armor": 1}} ]})", "does not exist"},
        {R"({"version": 1, "items": [ {"id": 1, "name": "A", "stats": {"armor": 1}}, {"id": 3, "name": "C", "components": [1, "x"], "stats": {"armor": 1}} ]})", "components[1]"},
        {R"({"version": 1, "items": [ {"id": 1, "name": "A", "stats": {"manaRegen": 1.2345}} ]})", "3 decimal"},
        {R"({"version": 1, "items": [ {"id": 1, "name": "A", "auras": [ {"side": "Enemies", "radius": 2, "status": "Armor", "amount": 0} ]} ]})", "amount 0"},
        {R"({"version": 1, "items": [ {"id": 1, "name": "A", "abilities": [ {"id": 5, "name": "x", "trigger": "Mana", "effects": [ {"type": "Status", "target": "Self", "status": "BonusArmor", "value": 1, "permanent": true} ]} ]} ]})", "mana"},
        {R"({"version": 1, "items": [ {"id": 1, "name": "A", "abilities": [ {"id": 5, "name": "x", "effects": [ {"type": "Status", "target": "Self", "status": "BonusArmor", "value": 1, "permanent": true} ]} ]} ]})", "trigger"},
    };
    for (const BadItem& b : badItems) {
        std::string e;
        const bool loaded = w2f::LoadItemDatabaseFromJson(b.json, &e) != nullptr;
        const bool ok = !loaded && e.find(b.mention) != std::string::npos;
        if (!ok) std::printf("  item case: wanted an error mentioning '%s', got %s'%s'\n", b.mention, loaded ? "NO ERROR " : "", e.c_str());
        CHECK(ok);
    }
    auto goodItems = w2f::LoadItemDatabaseFromJson(R"({"version": 1, "items": [ {"id": 1, "name": "A", "stats": {"manaRegen": 1.5}}, {"id": 2, "name": "B", "stats": {"armor": 3}}, {"id": 3, "name": "AB", "components": [2, 1], "stats": {"armor": 3, "manaRegen": 2.25}} ]})", &err);
    CHECK(goodItems != nullptr && goodItems->Find(1)->stats.manaRegenMilli == 1500 && goodItems->Find(3)->stats.manaRegenMilli == 2250 && goodItems->FindCombination(1, 2)->id == 3);

    // Traits: hooks handed to units in scope, and a Team-scoped summon.
    const char* traitJson = R"({"version": 1, "traits": [ { "id": 1, "name": "Coregons", "breakpoints": [ { "count": 2,
        "effects": [ { "scope": "Team", "type": "Summon", "champion": 9101, "count": 3 } ],
        "triggers": [ { "scope": "TraitHolders", "ability": { "id": 20, "name": "Heal", "trigger": "OnDealDamage", "effects": [ { "type": "Heal", "target": "Self", "amount": { "terms": [ { "source": "TriggerDamage", "percent": 10 } ] } } ] } } ] } ] } ]})";
    auto traits = w2f::LoadTraitDatabaseFromJson(traitJson, &err);
    CHECK(traits != nullptr);
    if (traits) {
        const TraitBreakpoint& bp = traits->FindByName("Coregons")->breakpoints[0];
        CHECK(bp.effects.size() == 1 && bp.effects[0].scope == TraitScope::Team && bp.triggers.size() == 1 && bp.triggers[0].scope == TraitScope::TraitHolders &&
              bp.triggers[0].ability.trigger == CastTrigger::OnDealDamage);
        CHECK(w2f::ValidateSummonReferences(*db, nullptr, traits.get(), &err));
        auto noGhoul = ChampionDatabase::Create({Fighter(1, 10, 0, 1)});
        CHECK(!w2f::ValidateSummonReferences(*noGhoul, nullptr, traits.get(), &err) && err.find("9101") != std::string::npos);
    }
    const char* badTraits[][2] = {
        {R"({"version": 1, "traits": [ { "id": 1, "name": "T", "breakpoints": [ { "count": 2, "effects": [ { "scope": "Team", "type": "Status", "target": "CurrentTarget", "status": "Armor", "percent": 5, "permanent": true } ] } ] } ]})", "scope-Team effect targets Self, AllEnemies or AllAllies"},
        {R"({"version": 1, "traits": [ { "id": 1, "name": "T", "breakpoints": [ { "count": 2, "effects": [ { "scope": "AllAllies", "type": "Status", "target": "AllEnemies", "status": "Armor", "percent": 5, "permanent": true } ] } ] } ]})", "apply to each unit itself"},
        {R"({"version": 1, "traits": [ { "id": 1, "name": "T", "breakpoints": [ { "count": 2, "effects": [ { "scope": "Team", "type": "Status", "target": "AllEnemies", "status": "ExecuteBelow", "percent": 80, "permanent": true } ] } ] } ]})", "ExecuteBelow"},
        {R"({"version": 1, "traits": [ { "id": 1, "name": "T", "breakpoints": [ { "count": 2, "triggers": [ { "scope": "TraitHolders", "ability": { "id": 20, "name": "p", "trigger": "StartOfCombat", "effects": [ { "type": "Status", "target": "Self", "status": "BonusArmor", "value": 1, "permanent": true } ] } } ] } ] } ]})", "must be hooks"},
        {R"({"version": 1, "traits": [ { "id": 1, "name": "T", "breakpoints": [ { "count": 2, "triggers": [ { "scope": "Team", "ability": { "id": 20, "name": "p", "trigger": "OnCast", "effects": [ { "type": "Status", "target": "Self", "status": "BonusArmor", "value": 1, "permanent": true } ] } } ] } ] } ]})", "AllAllies or TraitHolders"},
        {R"({"version": 1, "traits": [ { "id": 1, "name": "T", "breakpoints": [ { "count": 2 } ] } ]})", "effects"},
    };
    for (const auto& b : badTraits) {
        std::string e;
        const bool loaded = w2f::LoadTraitDatabaseFromJson(b[0], &e) != nullptr;
        const bool ok = !loaded && e.find(b[1]) != std::string::npos;
        if (!ok) std::printf("  trait case: wanted an error mentioning '%s', got %s'%s'\n", b[1], loaded ? "NO ERROR " : "", e.c_str());
        CHECK(ok);
    }
}

namespace {

}  

// A bot that leaves its level alone (the tests that count gold do not want XP purchases in the sums).
static BotProfile NoLevelProfile() {
    BotProfile profile;
    profile.targetLevelByStage.fill(1);
    return profile;
}

static void TestOpeningRoundAndBoardLimit() {
    auto db = MakeDb();
    const auto planningOf = [&](GameConfig cfg, std::uint64_t seed) {
        cfg.match.playerCount = 4;
        std::string err;
        auto match = MatchManager::Create(cfg, *db, seed, nullptr, &err);
        CHECK(match != nullptr);
        return match;
    };

    {   // Demo 1.1 defaults: the shop is open in round 1 too (every Planning phase has a shop), next to the free opening unit.
        GameConfig cfg;
        auto match = planningOf(cfg, 11);
        match->Start();
        CHECK(match->Round() == 1 && match->Phase() == MatchPhase::Planning && !match->IsShopClosed());
        int filled = 0;
        for (const ChampionDefinition* slot : match->Players().Get(0)->Shop().Slots()) filled += slot != nullptr ? 1 : 0;
        CHECK(filled == cfg.shop.slotCount && match->Players().Get(0)->Roster().Count() == 1);
    }
    {   // A configured opening (shopClosedOpeningRounds = 1, the rule before demo 1.1): round 1 has no shop, and every player has been dealt one
        // random 1-cost unit, free.
        GameConfig cfg;
        cfg.match.shopClosedOpeningRounds = 1;
        auto match = planningOf(cfg, 11);
        EventLog log;
        match->AddListener(&log);
        match->Start();
        CHECK(match->Round() == 1 && match->Phase() == MatchPhase::Planning && match->IsShopClosed() && !match->IsMotherNatureRound());
        CHECK(log.Count(UnitEvent::Bought) == 4);   // one per player, announced like any unit that enters a roster
        for (const UnitEvent& e : log.events) CHECK(e.kind == UnitEvent::Bought && e.number == 0);   // for 0 gold
        for (PlayerId p = 0; p < 4; ++p) {
            const PlayerState* me = match->Players().Get(p);
            CHECK(me->Roster().Count() == 1 && me->Roster().BenchCount() == 1 && me->Roster().Units()[0].champion->cost == 1);
            for (const ChampionDefinition* slot : me->Shop().Slots()) CHECK(slot == nullptr);   // the shop is closed
            CHECK(me->Level() == 1 && me->Gold() == 2);   // round 1's income only
        }
        CHECK(match->VerifyPoolIntegrity());
        PlayerState* p0 = match->PlayersMutable().Get(0);
        CHECK(match->TryBuyShopUnit(0, 0) == ActionResult::ShopClosed && match->TryRerollShop(0) == ActionResult::ShopClosed);
        CHECK(p0->Gold() == 2);   // refused actions change nothing
        // The unit can be fielded (level 1 = one unit on the board) ...
        const UnitId first = p0->Roster().Units()[0].id;
        CHECK(match->TryMoveUnit(0, first, LocationType::Board, 3, 3) == ActionResult::Ok);
        // ... and the shop opens with round 2.
        while (match->Round() == 1) match->Tick();
        CHECK(match->Round() == 2 && match->Phase() == MatchPhase::Planning && !match->IsShopClosed());
        for (PlayerId p = 0; p < 4; ++p) {
            int filled = 0;
            for (const ChampionDefinition* slot : match->Players().Get(p)->Shop().Slots()) filled += slot != nullptr ? 1 : 0;
            CHECK(filled == cfg.shop.slotCount);
        }
        CHECK(match->TryRerollShop(0) == ActionResult::Ok && match->VerifyPoolIntegrity());
    }
    {   // Same seed = same units; the deal is part of the match seed, not of the tick.
        GameConfig cfg;
        auto a = planningOf(cfg, 5);
        auto b = planningOf(cfg, 5);
        a->Start();
        b->Start();
        CHECK(a->StateHash() == b->StateHash());
        bool differs = false;
        for (std::uint64_t seed = 6; seed < 16 && !differs; ++seed) {
            auto c = planningOf(cfg, seed);
            c->Start();
            differs = c->StateHash() != a->StateHash();
        }
        CHECK(differs);
    }
    {   // Configurable: several costs, none, a longer closed-shop opening, and bad values refused.
        GameConfig cfg;
        cfg.match.openingUnitCosts = {1, 2};
        auto two = planningOf(cfg, 3);
        two->Start();
        for (PlayerId p = 0; p < 4; ++p) {
            const PlayerState* me = two->Players().Get(p);
            CHECK(me->Roster().Count() == 2 && me->Roster().CountOf(nullptr, 1) == 0);
            int cost1 = 0, cost2 = 0;
            for (const UnitInstance& u : me->Roster().Units()) (u.champion->cost == 1 ? cost1 : cost2) += 1;
            CHECK(cost1 == 1 && cost2 == 1);
        }
        cfg.match.openingUnitCosts.clear();
        cfg.match.shopClosedOpeningRounds = 2;
        auto none = planningOf(cfg, 3);
        none->Start();
        CHECK(none->Players().Get(0)->Roster().Count() == 0 && none->IsShopClosed());
        while (none->Round() < 2) none->Tick();
        CHECK(none->IsShopClosed());
        while (none->Round() < 3) none->Tick();
        CHECK(!none->IsShopClosed());
        cfg.match.shopClosedOpeningRounds = 0;
        auto open = planningOf(cfg, 3);
        open->Start();
        CHECK(!open->IsShopClosed() && open->Players().Get(0)->Shop().Slots()[0] != nullptr);
        std::string err;
        GameConfig bad;
        bad.match.openingUnitCosts = {0};
        CHECK(!bad.Validate(&err) && err.find("openingUnitCosts") != std::string::npos);
        bad.match.openingUnitCosts = {kMaxCostTier + 1};
        CHECK(!bad.Validate(&err));
        bad.match.openingUnitCosts = {1};
        bad.match.shopClosedOpeningRounds = -1;
        CHECK(!bad.Validate(&err));
        // ... and both settings are part of the rules a snapshot pins.
        GameConfig other;
        other.match.openingUnitCosts = {2};
        CHECK(other.ContentHash() != GameConfig{}.ContentHash());
        other = GameConfig{};
        other.match.shopClosedOpeningRounds = 2;
        CHECK(other.ContentHash() != GameConfig{}.ContentHash());
    }
    {   // A snapshot of a configured opening round restores it exactly (closed shop, dealt units) and the restored match plays on identically.
        GameConfig cfg;
        cfg.match.playerCount = 4;
        cfg.match.shopClosedOpeningRounds = 1;
        auto match = planningOf(cfg, 21);
        match->Start();
        const std::vector<std::uint8_t> bytes = match->Snapshot();
        std::string err;
        auto restored = MatchManager::Restore(bytes, cfg, *db, nullptr, &err);
        CHECK(restored != nullptr && restored->StateHash() == match->StateHash() && restored->IsShopClosed());
        if (restored) {
            for (int i = 0; i < 6000; ++i) { match->Tick(); restored->Tick(); }
            CHECK(match->StateHash() == restored->StateHash() && match->Round() > 2);
        }
    }
    {   // The board holds as many units as the player's level (10 at most); a level-up makes room.
        GameConfig cfg;
        cfg.match.shopClosedOpeningRounds = 0;
        cfg.match.openingUnitCosts.clear();
        cfg.player.startingGold = 100;
        auto match = planningOf(cfg, 2);
        match->Start();
        PlayerState* me = match->PlayersMutable().Get(0);
        CHECK(me->Level() == 1 && me->Roster().BoardCapacity() == 1);
        for (int i = 0; i < 12; ++i) CHECK(me->AcquireUnit(db->Find(static_cast<ChampionId>(100 + i % 5))) == ActionResult::Ok);
        std::vector<UnitId> benched;
        for (int slot = 0; slot < kBenchSlots; ++slot) {
            if (const UnitInstance* u = me->Roster().BenchAt(slot)) benched.push_back(u->id);
        }
        CHECK(benched.size() >= 5);
        int x = 0;
        CHECK(match->TryMoveUnit(0, benched[0], LocationType::Board, x++, 0) == ActionResult::Ok);
        CHECK(match->TryMoveUnit(0, benched[1], LocationType::Board, x, 0) == ActionResult::BoardFull);   // level 1 = 1 unit
        for (int level = 2; level <= kMaxPlayerLevel; ++level) {
            while (me->Level() < level) me->AddXp(1);
            CHECK(me->Roster().BoardCapacity() == level);
        }
        me->AddXp(1000);
        CHECK(me->Level() == kMaxPlayerLevel && me->Roster().BoardCapacity() == 10);
    }
}

static void TestBotEconomyAndPlacement() {
    auto db = sample::MakeCombatDatabase();

    {   // XP only while gold > 50.
        TestGameConfig cfg;
        cfg.match.playerCount = 2;
        auto match = MatchManager::Create(cfg, *db, 1, nullptr);
        match->Start();
        while (match->Phase() != MatchPhase::Planning) match->Tick();
        PlayerState* me = match->PlayersMutable().Get(0);
        me->AddGold(70 - me->Gold());  // exactly 70
        AIBotController bot(0, 1);
        bot.Tick(*match);
        CHECK(me->Level() == 5);  // 70 -> 66 -> 62 -> 58 -> 54 -> 50: five purchases = 20 XP = level 5
        CHECK(me->Roster().Count() > 0);  // the rest went on shop units
        // Acts once per round, not once per tick.
        const int gold = me->Gold();
        const std::size_t units = me->Roster().Count();
        bot.Tick(*match);
        CHECK(me->Gold() == gold && me->Roster().Count() == units);
    }
    {   // Exactly 50 is not "more than 50" (nothing is bought with the surplus rule) ...
        TestGameConfig cfg;
        cfg.match.playerCount = 2;
        auto match = MatchManager::Create(cfg, *db, 1, nullptr);
        match->Start();
        while (match->Phase() != MatchPhase::Planning) match->Tick();
        PlayerState* me = match->PlayersMutable().Get(0);
        me->AddGold(50 - me->Gold());
        AIBotController bot(0, 1, NoLevelProfile());
        bot.Tick(*match);
        CHECK(me->Level() == 1);
    }
    {   // ... but it does buy XP up to the level it wants for the stage (level 3 in stage 1): 2 XP a level, so one purchase.
        TestGameConfig cfg;
        cfg.match.playerCount = 2;
        auto match = MatchManager::Create(cfg, *db, 1, nullptr);
        match->Start();
        while (match->Phase() != MatchPhase::Planning) match->Tick();
        PlayerState* me = match->PlayersMutable().Get(0);
        me->AddGold(50 - me->Gold());
        AIBotController bot(0, 1);
        bot.Tick(*match);
        CHECK(me->Level() == 3);
    }
    {   // Only acts during Planning, and only while alive.
        TestGameConfig cfg;
        cfg.match.playerCount = 2;
        cfg.player.startingGold = 20;
        auto match = MatchManager::Create(cfg, *db, 1, nullptr);
        AIBotController bot(0, 1);
        bot.Tick(*match);  // the match has not started: nothing to act on
        CHECK(match->Players().Get(0)->Roster().Count() == 0);
        match->Start();
        while (match->Phase() != MatchPhase::Planning) match->Tick();
        bot.Tick(*match);
        CHECK(match->Players().Get(0)->Roster().Count() > 0);
    }
    {   // Tanks front, everyone else back. (No board limit here so every unit gets fielded.)
        TestGameConfig cfg;
        cfg.match.playerCount = 2;
        auto match = MatchManager::Create(cfg, *db, 1, nullptr);
        match->Start();
        while (match->Phase() != MatchPhase::Planning) match->Tick();
        PlayerState* me = match->PlayersMutable().Get(0);
        me->TrySpendGold(me->Gold());  // broke: the bot must not buy anything, only place
        std::vector<const ChampionDefinition*> picks = {db->Find(200), db->Find(201), db->Find(202), db->Find(204), db->Find(9001), db->Find(300)};
        for (auto* d : picks) CHECK(me->AcquireUnit(d) == ActionResult::Ok);
        AIBotController bot(0, 1);
        bot.Tick(*match);
        CHECK(me->Roster().BoardCount() == 6 && me->Roster().BenchCount() == 0);
        bool tanksFront = true, othersBack = true;
        for (const UnitInstance& u : me->Roster().Units()) {
            CHECK(u.location == LocationType::Board);
            if (u.champion->role == ChampionRole::Tank) tanksFront = tanksFront && u.y == kBoardRows - 1;
            else othersBack = othersBack && u.y == 0;
        }
        CHECK(tanksFront && othersBack);
        // Row 3 fills from the centre outward.
        CHECK(me->Roster().BoardAt(3, 3) != nullptr && me->Roster().BoardAt(2, 3) != nullptr && me->Roster().BoardAt(4, 3) != nullptr);
    }
    {   // With the level cap on, it fields exactly `level` units and leaves the rest on the bench.
        TestGameConfig cfg;
        cfg.match.playerCount = 2;
        cfg.player.limitBoardToLevel = true;
        auto match = MatchManager::Create(cfg, *db, 1, nullptr);
        match->Start();
        while (match->Phase() != MatchPhase::Planning) match->Tick();
        PlayerState* me = match->PlayersMutable().Get(0);
        me->AddXp(2);  // level 2
        me->TrySpendGold(me->Gold());
        for (int i = 0; i < 5; ++i) me->AcquireUnit(db->Find(static_cast<ChampionId>(200 + i)));
        AIBotController bot(0, 1);
        bot.Tick(*match);
        CHECK(me->Level() == 2 && me->Roster().BoardCount() == 2 && me->Roster().BenchCount() == 3);
    }
}

static void TestBotFieldsTheBestUnits() {
    auto db = sample::MakeCombatDatabase();
    auto traits = sample::LoadProductionTraits();
    CHECK(db != nullptr && traits != nullptr);
    if (!db || !traits) return;
    const auto planning = [&](int level) {
        TestGameConfig cfg;
        cfg.match.playerCount = 2;
        cfg.player.limitBoardToLevel = true;
        auto match = MatchManager::Create(cfg, *db, 1, nullptr);
        match->Start();
        while (match->Phase() != MatchPhase::Planning) match->Tick();
        PlayerState* me = match->PlayersMutable().Get(0);
        me->TrySpendGold(me->Gold());
        while (me->Level() < level) me->AddXp(1);
        return match;
    };
    const auto onBoard = [](const PlayerState& p, ChampionId id) {
        for (const UnitInstance& u : p.Roster().Units()) {
            if (u.champion->id == id && u.location == LocationType::Board) return true;
        }
        return false;
    };

    {   // The board holds `level` units and the bot fields the strongest ones (cost x star): the cheap one stays on the bench...
        auto match = planning(2);
        PlayerState* me = match->PlayersMutable().Get(0);
        for (ChampionId id : {101u, 201u, 301u}) CHECK(me->AcquireUnit(db->Find(id)) == ActionResult::Ok);
        AIBotController bot(0, 1, NoLevelProfile());
        bot.Tick(*match);
        CHECK(me->Roster().BoardCount() == 2 && onBoard(*me, 301) && onBoard(*me, 201) && !onBoard(*me, 101));
        // ...and when a stronger unit arrives it replaces the weakest fielded one, whatever cell that was.
        CHECK(me->AcquireUnit(db->Find(401)) == ActionResult::Ok);
        AIBotController again(0, 1, NoLevelProfile());
        again.Tick(*match);
        CHECK(me->Roster().BoardCount() == 2 && onBoard(*me, 401) && onBoard(*me, 301) && !onBoard(*me, 201));
        CHECK(me->Roster().CheckInvariants());
        // A star-2 unit beats a pricier 1-star (it is worth three copies).
        auto starMatch = planning(1);
        PlayerState* p = starMatch->PlayersMutable().Get(0);
        for (int i = 0; i < 3; ++i) CHECK(p->AcquireUnit(db->Find(101)) == ActionResult::Ok);   // merges into one 2-star 1-cost
        CHECK(p->AcquireUnit(db->Find(301)) == ActionResult::Ok);                                  // 12 points against the 2-star's 12: a tie, lowest id wins
        AIBotController star(0, 1, NoLevelProfile());
        star.Tick(*starMatch);
        CHECK(p->Roster().BoardCount() == 1);
    }
    {   // It counts synergies: Ravik (3-cost Assassin) always makes it; with trait data the second Assassin (Lunis, 2-cost) beats the
        // plain 2-cost units for the last place, without it the lowest-id 2-cost does.
        for (int aware = 0; aware < 2; ++aware) {
            auto match = planning(2);
            PlayerState* me = match->PlayersMutable().Get(0);
            for (ChampionId id : {ChampionId{202}, ChampionId{203}, ChampionId{9015}, sample::kChampionLunis}) CHECK(me->AcquireUnit(db->Find(id)) == ActionResult::Ok);
            AIBotController bot(0, 1, NoLevelProfile(), aware ? traits.get() : nullptr);
            bot.Tick(*match);
            CHECK(me->Roster().BoardCount() == 2);
            if (aware) CHECK(onBoard(*me, ChampionId{9015}) && onBoard(*me, sample::kChampionLunis));
            else CHECK(onBoard(*me, ChampionId{9015}) && onBoard(*me, 202));
        }
    }
}

static void TestBotEconomyRerollsAndLevels() {
    auto db = sample::MakeCombatDatabase();
    CHECK(db != nullptr);
    if (!db) return;
    const auto atRound = [&](int round, int gold) {
        TestGameConfig cfg;
        cfg.match.playerCount = 2;
        cfg.player.limitBoardToLevel = true;
        auto match = MatchManager::Create(cfg, *db, 3, nullptr);
        match->Start();
        while (!(match->Round() == round && match->Phase() == MatchPhase::Planning)) match->Tick();
        PlayerState* me = match->PlayersMutable().Get(0);
        me->TrySpendGold(me->Gold());
        me->AddGold(gold);
        return match;
    };

    {   // Stage 1 (rounds 1-3): nothing to save for and no rerolls -- it buys from the one shop it has and levels to 3.
        auto match = atRound(2, 40);
        const PlayerState* me = match->Players().Get(0);
        std::vector<const ChampionDefinition*> shop = me->Shop().Slots();
        AIBotController bot(0, 1);
        bot.Tick(*match);
        CHECK(me->Level() == 3 && me->Roster().Count() <= shop.size());
        for (const ChampionDefinition* slot : me->Shop().Slots()) CHECK(slot == nullptr || std::find(shop.begin(), shop.end(), slot) != shop.end());   // no reroll
    }
    {   // Stage 2 (round 4 on): it saves 10 gold for interest, levels to 5, and rerolls with the rest looking for units.
        auto match = atRound(4, 60);
        const PlayerState* me = match->Players().Get(0);
        CHECK(match->CurrentStageRound().stage == 2);
        AIBotController bot(0, 1);
        bot.Tick(*match);
        CHECK(me->Level() >= 5);
        if (!(me->Gold() >= 10 && me->Gold() <= 30)) std::printf("  stage 2 bot kept %d gold\n", me->Gold());
        CHECK(me->Gold() >= 10 && me->Gold() <= 30);   // the savings survive; at least half of the 60 was spent (with 38 champions in the pool it finds fewer copies worth a reroll)
        CHECK(me->Roster().Count() > me->Shop().Slots().size());   // more units than one shop holds: it rerolled
        CHECK(match->VerifyPoolIntegrity());
    }
    {   // Low on health it stops saving: the same 14 gold in stage 2 stays at 10 for a healthy bot and is spent by a hurt one.
        auto healthy = atRound(4, 14);
        auto hurt = atRound(4, 14);
        hurt->PlayersMutable().Get(0)->ApplyDamage(60);
        AIBotController a(0, 1);
        AIBotController b(0, 1);
        a.Tick(*healthy);
        b.Tick(*hurt);
        CHECK(healthy->Players().Get(0)->Gold() >= 10);
        CHECK(hurt->Players().Get(0)->Gold() < 10);
    }
    {   // Later stages save more (stage 3 = 20; at most 50).
        auto match = atRound(11, 45);
        const PlayerState* me = match->Players().Get(0);
        CHECK(match->CurrentStageRound().stage == 3);
        AIBotController bot(0, 1);
        bot.Tick(*match);
        CHECK(me->Gold() >= 20);
    }
    {   // A closed opening round (configured): the bot places the unit it was dealt and does nothing else with gold it cannot spend.
        GameConfig cfg;
        cfg.match.playerCount = 2;
        cfg.match.shopClosedOpeningRounds = 1;
        auto match = MatchManager::Create(cfg, *db, 9, nullptr);
        match->Start();
        const PlayerState* me = match->Players().Get(0);
        AIBotController bot(0, 1);
        bot.Tick(*match);
        CHECK(me->Roster().Count() == 1 && me->Roster().BoardCount() == 1 && match->VerifyPoolIntegrity());
    }
}

// Counts what a bot sold and bought, and the gold that moved.
class SaleTally : public IMatchListener {
public:
    int sold = 0, bought = 0, goldIn = 0, goldOut = 0;
    void OnUnitSold(PlayerId, const UnitInstance&, int gold) override { ++sold; goldIn += gold; }
    void OnUnitBought(PlayerId, const UnitInstance&, int gold) override { ++bought; goldOut += gold; }
};

static void TestBotEquipsItems() {
    std::string err;
    auto db = ChampionDatabase::Create(sample::LoadRosterFile(sample::ProductionDataPath()), &err);
    auto items = w2f::LoadItemDatabaseFromFile(sample::ProductionItemsPath(), &err);
    CHECK(db != nullptr && items != nullptr);
    if (!db || !items) return;
    const ChampionDefinition* alesk = db->Find(sample::kChampionAlesk);   // a tank (Helios)
    const ChampionDefinition* baira = db->Find(sample::kChampionBaira);   // a marksman (Phaisa)
    CHECK(alesk->role == ChampionRole::Tank && baira->role == ChampionRole::Damage);

    const auto planning = [&](bool limitBoard) {
        TestGameConfig cfg;
        cfg.match.playerCount = 2;
        cfg.player.limitBoardToLevel = limitBoard;
        std::string e;
        auto match = MatchManager::Create(cfg, *db, 1, nullptr, &e, items.get());
        match->Start();
        while (match->Phase() != MatchPhase::Planning) match->Tick();
        match->PlayersMutable().Get(0)->TrySpendGold(match->Players().Get(0)->Gold());   // broke: only equipping is on the menu
        return match;
    };
    const auto holds = [](const UnitInstance* u, ItemId item) {
        for (ItemId held : u->items) {
            if (held == item) return true;
        }
        return false;
    };

    {   // Damage items go to the damage dealer, durability to the tank.
        auto match = planning(false);
        PlayerState* me = match->PlayersMutable().Get(0);
        CHECK(me->AcquireUnit(alesk) == ActionResult::Ok && me->AcquireUnit(baira) == ActionResult::Ok);
        CHECK(me->AddItemToBag(7) && me->AddItemToBag(4));   // Selinis Gloves (+15 crit), Omnilium Vest (+25 armor): no recipe joins them
        AIBotController bot(0, 1);
        bot.Tick(*match);
        const UnitInstance* tank = nullptr;
        const UnitInstance* shooter = nullptr;
        for (const UnitInstance& u : me->Roster().Units()) (u.champion == alesk ? tank : shooter) = &u;
        CHECK(tank && shooter && holds(shooter, 7) && holds(tank, 4) && me->ItemBag().empty());
    }
    {   // Two components that make a finished item end up on one unit as that item (Soul's Sword = 3 + 3).
        auto match = planning(false);
        PlayerState* me = match->PlayersMutable().Get(0);
        CHECK(me->AcquireUnit(alesk) == ActionResult::Ok && me->AcquireUnit(baira) == ActionResult::Ok);
        CHECK(me->AddItemToBag(3) && me->AddItemToBag(3));
        AIBotController bot(0, 1);
        bot.Tick(*match);
        const UnitInstance* shooter = nullptr;
        for (const UnitInstance& u : me->Roster().Units()) shooter = u.champion == baira ? &u : shooter;
        CHECK(shooter && holds(shooter, 24) && shooter->ItemCount() == 1 && me->ItemBag().empty());
    }
    {   // Only fielded units are equipped: with room for one unit on the board, the benched one gets nothing.
        auto match = planning(true);
        PlayerState* me = match->PlayersMutable().Get(0);
        CHECK(me->AcquireUnit(baira) == ActionResult::Ok && me->AcquireUnit(alesk) == ActionResult::Ok);
        CHECK(me->AddItemToBag(12) && me->AddItemToBag(15));   // Guardians Armor + Mother's Hands: the tank's kind of items, but it is on the bench
        AIBotController bot(0, 1);
        bot.Tick(*match);
        CHECK(me->Roster().BoardCount() == 1 && me->Roster().BenchCount() == 1);
        for (const UnitInstance& u : me->Roster().Units()) CHECK(u.location == LocationType::Board ? u.ItemCount() == 2 : u.ItemCount() == 0);
    }
    {   // A unit stops at three items; the rest wait in the bag.
        auto match = planning(false);
        PlayerState* me = match->PlayersMutable().Get(0);
        CHECK(me->AcquireUnit(baira) == ActionResult::Ok);
        for (ItemId item : {12u, 15u, 16u, 25u}) CHECK(me->AddItemToBag(item));   // finished items: no recipe joins any two of these
        AIBotController bot(0, 1);
        bot.Tick(*match);
        CHECK(me->Roster().Units().size() == 1 && me->Roster().Units()[0].ItemCount() == kMaxItemsPerUnit && me->ItemBag().size() == 1);
    }
    {   // An emblem goes on a unit that does not already have that trait (Baira is a Phaisa, Alesk a Helios); the bare Seed waits for a recipe.
        auto match = planning(false);
        PlayerState* me = match->PlayersMutable().Get(0);
        CHECK(me->AcquireUnit(alesk) == ActionResult::Ok && me->AcquireUnit(baira) == ActionResult::Ok);
        CHECK(me->AddItemToBag(41) && me->AddItemToBag(9));   // Helios Emblem, Omnilium Seed
        AIBotController bot(0, 1);
        bot.Tick(*match);
        const UnitInstance* tank = nullptr;
        const UnitInstance* shooter = nullptr;
        for (const UnitInstance& u : me->Roster().Units()) (u.champion == alesk ? tank : shooter) = &u;
        CHECK(tank && shooter && holds(shooter, 41) && tank->ItemCount() == 0);
        CHECK((me->ItemBag() == std::vector<ItemId>{9}));
    }
    {   // No item database in the match: nothing to look items up in, nothing happens (and nothing breaks).
        TestGameConfig cfg;
        cfg.match.playerCount = 2;
        auto match = MatchManager::Create(cfg, *db, 1, nullptr);
        match->Start();
        while (match->Phase() != MatchPhase::Planning) match->Tick();
        AIBotController bot(0, 1);
        bot.Tick(*match);
        CHECK(match->Items() == nullptr);
    }
}

static void TestBotSellsUnits() {
    std::vector<ChampionDefinition> defs;
    for (int cost = 1; cost <= 3; ++cost) {
        for (ChampionId n = 1; n <= 12; ++n) defs.push_back(Def(static_cast<ChampionId>(cost * 100) + n, "Filler", cost));
    }
    auto db = ChampionDatabase::Create(defs);
    CHECK(db != nullptr);
    if (!db) return;

    // Units are bought for real (from the shop, so the pool stays balanced when the bot sells them again). Level 1 fields one unit, so ten
    // units fill the roster: nine on the bench, one on the board. The shop is then rerolled until `shopOk` holds, and the player is left with 20 gold.
    const auto fullRoster = [&](const std::vector<ChampionId>& ids, const std::function<bool(const PlayerState&)>& shopOk, SaleTally* tally,
                                const ItemDatabase* items = nullptr) {
        TestGameConfig cfg;
        cfg.match.playerCount = 2;
        cfg.player.limitBoardToLevel = true;
        cfg.shop.dropRatesByLevel[0] = {{40, 30, 30, 0, 0}};
        auto match = MatchManager::Create(cfg, *db, 5, nullptr, nullptr, items);
        match->Start();
        while (match->Phase() != MatchPhase::Planning) match->Tick();
        PlayerState* me = match->PlayersMutable().Get(0);
        me->AddGold(5000);
        for (ChampionId wanted : ids) {
            bool bought = false;
            for (int tries = 0; tries < 400 && !bought; ++tries) {
                for (std::size_t slot = 0; slot < me->Shop().Slots().size() && !bought; ++slot) {
                    const ChampionDefinition* offered = me->Shop().Slots()[slot];
                    bought = offered != nullptr && offered->id == wanted && match->TryBuyShopUnit(0, slot) == ActionResult::Ok;
                }
                if (!bought) CHECK(match->TryRerollShop(0) == ActionResult::Ok);
            }
            CHECK(bought);
        }
        for (int tries = 0; tries < 400 && !shopOk(*me); ++tries) CHECK(match->TryRerollShop(0) == ActionResult::Ok);
        CHECK(shopOk(*me));
        me->TrySpendGold(me->Gold());
        me->AddGold(20);
        if (tally) match->AddListener(tally);   // (attached last: the set-up purchases are not the bot's)
        return match;
    };
    const auto offersCostAtLeast = [](int cost) {
        return [cost](const PlayerState& p) {
            for (const ChampionDefinition* c : p.Shop().Slots()) {
                if (c != nullptr && c->cost >= cost) return true;
            }
            return false;
        };
    };
    const auto offersNothingAtLeast = [](int cost) {
        return [cost](const PlayerState& p) {
            for (const ChampionDefinition* c : p.Shop().Slots()) {
                if (c == nullptr || c->cost >= cost) return false;
            }
            return true;
        };
    };
    const auto countCost = [](const PlayerState& p, int cost) {
        int n = 0;
        for (const UnitInstance& u : p.Roster().Units()) n += u.champion->cost == cost ? 1 : 0;
        return n;
    };

    {   // A full roster and a shop with better units: it sells cheap ones to buy them, and the gold adds up.
        SaleTally tally;
        auto match = fullRoster({101, 102, 103, 104, 105, 106, 107, 108, 109, 110}, offersCostAtLeast(2), &tally);
        const PlayerState* me = match->Players().Get(0);
        CHECK(me->Roster().Count() == 10);
        AIBotController bot(0, 1, NoLevelProfile());
        bot.Tick(*match);
        CHECK(tally.sold >= 1 && tally.bought >= 1);
        CHECK(countCost(*me, 2) + countCost(*me, 3) >= 1 && me->Roster().Count() <= 10 && me->Roster().CheckInvariants());
        CHECK(me->Gold() == 20 + tally.goldIn - tally.goldOut);
        CHECK(tally.sold <= tally.bought);   // a sale only ever makes room for a purchase
        CHECK(match->VerifyPoolIntegrity());
        const int sales = tally.sold;
        bot.Tick(*match);   // acts once per round
        CHECK(tally.sold == sales);
    }
    {   // Two copies of one champion are about to merge: neither is sold, however many purchases follow.
        auto match = fullRoster({101, 101, 102, 103, 104, 105, 106, 107, 108, 109}, offersCostAtLeast(2), nullptr);
        const PlayerState* me = match->Players().Get(0);
        AIBotController bot(0, 1, NoLevelProfile());
        bot.Tick(*match);
        CHECK(me->Roster().CountOf(db->Find(101), 1) == 2);
    }
    {   // A star-2 unit is never sold to make room.
        auto match = fullRoster({101, 101, 101, 102, 103, 104, 105, 106, 107, 108, 109, 110}, offersCostAtLeast(2), nullptr);   // three 101s merge: ten units
        const PlayerState* me = match->Players().Get(0);
        CHECK(me->Roster().CountOf(db->Find(101), 2) == 1 && me->Roster().Count() == 10);
        AIBotController bot(0, 1, NoLevelProfile());
        bot.Tick(*match);
        CHECK(me->Roster().CountOf(db->Find(101), 2) == 1);
    }
    {   // Nothing better on offer than what it owns: it keeps its units and its gold.
        SaleTally tally;
        auto match = fullRoster({301, 302, 303, 304, 305, 306, 307, 308, 309, 310}, offersNothingAtLeast(3), &tally);
        const PlayerState* me = match->Players().Get(0);
        AIBotController bot(0, 1, NoLevelProfile());
        bot.Tick(*match);
        CHECK(tally.sold == 0 && tally.bought == 0 && me->Gold() == 20 && me->Roster().Count() == 10);
        CHECK(countCost(*me, 3) == 10);
    }
    {   // A unit that carries an item is the last one it would sell.
        std::string err;
        auto items = w2f::LoadItemDatabaseFromFile(sample::ProductionItemsPath(), &err);
        CHECK(items != nullptr);
        if (!items) return;
        SaleTally tally;
        auto match = fullRoster({101, 102, 103, 104, 105, 106, 107, 108, 109, 110}, offersCostAtLeast(2), &tally, items.get());
        PlayerState* me = match->PlayersMutable().Get(0);
        me->TrySpendGold(me->Gold());
        me->AddGold(2);   // one purchase: 2 gold, +1 from the sale, -2 for the unit
        const UnitId carrier = me->Roster().BenchAt(0)->id;   // lowest id: the first unit the bot would sell, were it not carrying anything
        CHECK(me->AddItemToBag(3) && match->TryEquipItem(0, carrier, 3) == ActionResult::Ok);
        AIBotController bot(0, 1, NoLevelProfile());
        bot.Tick(*match);
        CHECK(tally.sold == 1 && me->Roster().Find(carrier) != nullptr);
    }
}

static void TestFullBenchMergeViaMatchApi() {
    // A: 9/9 bench + full board, the shop offers a 3rd copy of something owned -> purchase allowed, merges.
    std::vector<ChampionDefinition> defs;
    defs.push_back(Def(1, "Solo", 1));
    for (ChampionId id = 100; id < 140; ++id) defs.push_back(Def(id, "Filler", 2));
    auto db = ChampionDatabase::Create(defs);
    TestGameConfig cfg;
    cfg.match.playerCount = 2;
    cfg.player.startingGold = 50;
    auto match = MatchManager::Create(cfg, *db, 3, nullptr);
    EventLog log;
    match->AddListener(&log);
    match->Start();
    while (match->Phase() != MatchPhase::Planning) match->Tick();

    PlayerState* me = match->PlayersMutable().Get(0);
    for (ChampionId id = 100; id < 135; ++id) CHECK(me->AcquireUnit(db->Find(id)) == ActionResult::Ok);
    CHECK(match->TryBuyShopUnit(0, 0) == ActionResult::Ok);  // Solo #1 -> 36/37
    CHECK(match->TryBuyShopUnit(0, 1) == ActionResult::Ok);  // Solo #2 -> 37/37: completely full
    CHECK(me->Roster().Count() == 37 && me->Roster().BenchCount() == 9 && me->Roster().BoardCount() == 28);
    const int gold = me->Gold();
    CHECK(match->TryBuyShopUnit(0, 2) == ActionResult::Ok);  // 3rd Solo: bought despite 37/37
    CHECK(me->Gold() == gold - 1);
    CHECK(me->Roster().Count() == 36 && me->Roster().CountOf(db->Find(1), 2) == 1);
    CHECK(log.Count(UnitEvent::Merged) == 1);
    // ...but a copy that would NOT complete a merge is still refused, and costs nothing.
    me->Shop().Refresh();                                    // 5 fresh Solo copies
    CHECK(match->TryBuyShopUnit(0, 0) == ActionResult::Ok);  // 36 -> 37 units: the last free slot
    CHECK(me->Roster().Count() == 37);
    const int gold2 = me->Gold();
    CHECK(match->TryBuyShopUnit(0, 1) == ActionResult::RosterFull);  // 2nd loose copy: no room, no merge
    CHECK(me->Gold() == gold2 && me->Shop().Slots()[1] != nullptr && me->Roster().Count() == 37);
}

   

static void TestPhase11PrimitiveLoaderErrors() {
    std::string err;
    const auto bad = [&](const char* json, const char* mention) {
        const bool loaded = w2f::LoadChampionDatabaseFromJson(json, &err) != nullptr;
        const bool ok = !loaded && err.find(mention) != std::string::npos;
        if (!ok) std::printf("  wanted an error mentioning '%s', got %s'%s'\n", mention, loaded ? "NO ERROR " : "", err.c_str());
        CHECK(ok);
    };
    const std::string head = R"({"version": 1, "champions": [ { "id": 1, "name": "A", "cost": 1, "stats": { "hp": 100, "armor": 0, "magicResist": 0, "attackDamage": 1, "attackSpeed": 1, "range": 1, "maxMana": 10 }, )";
    bad((head + R"("ability": { "id": 1, "name": "x", "trigger": "Mana", "effects": [ { "type": "Displace", "target": "CurrentTarget", "direction": "Sideways" } ] } } ]})").c_str(), "direction");
    bad((head + R"("ability": { "id": 1, "name": "x", "trigger": "Mana", "effects": [ { "type": "Displace", "target": "CurrentTarget", "direction": "Away", "hexes": 99 } ] } } ]})").c_str(), "hexes");
    bad((head + R"("ability": { "id": 1, "name": "x", "trigger": "Mana", "effects": [ { "type": "Damage", "target": "CurrentTarget", "damageType": "Physical", "amount": 5, "armorPenPercent": 101 } ] } } ]})").c_str(), "armorPenPercent");
    bad((head + R"("ability": { "id": 1, "name": "x", "trigger": "Mana", "requiresCharge": true, "effects": [ { "type": "Damage", "target": "CurrentTarget", "damageType": "Physical", "amount": 5 } ] } } ]})").c_str(), "requiresCharge");
    bad((head + R"("ability": { "id": 1, "name": "x", "trigger": "Mana", "effects": [ { "type": "Status", "target": "Self", "status": "BonusMaxMana", "value": 5, "durationSeconds": 3 } ] } } ]})").c_str(), "permanent");
    bad((head + R"("ability": { "id": 1, "name": "x", "trigger": "Mana", "effects": [ { "type": "Status", "target": "Self", "status": "ExecuteBelow", "percent": 80, "permanent": true } ] } } ]})").c_str(), "ExecuteBelow");
    bad((head + R"("ability": { "id": 1, "name": "x", "trigger": "Mana", "effects": [ { "type": "Status", "target": "Self", "status": "EmpoweredAttack", "percent": 0, "durationSeconds": 3 } ] } } ]})").c_str(), "charges");
    bad((head + R"("ability": { "id": 1, "name": "x", "trigger": "Mana", "effects": [ { "type": "Teleport", "target": "Self", "destination": "Sideways" } ] } } ]})").c_str(), "destination");
    bad((head + R"("ability": { "id": 1, "name": "x", "trigger": "Mana", "effects": [ { "type": "Damage", "target": { "mode": "CurrentTarget", "count": 2 }, "damageType": "Physical", "amount": 5 } ] } } ]})").c_str(), "count");
    bad((head + R"("passive": { "id": 1, "name": "x", "effects": [ { "type": "Teleport", "target": "Self", "destination": "BehindCurrentTarget" } ] } } ]})").c_str(), "current target");
    // ...and the same things written correctly load, and land in the definition.
    auto ok = w2f::LoadChampionDatabaseFromJson((head + R"("stats2": 0 } ]})").c_str(), &err);
    (void)ok;
    const std::string good = head + R"("ability": { "id": 1, "name": "x", "trigger": "Mana", "effects": [
        { "type": "Displace", "target": "CurrentTarget", "direction": "Toward", "hexes": 2 },
        { "type": "Damage", "target": { "mode": "AreaAroundTarget", "radius": 1, "includeCenter": false, "count": 1 }, "damageType": "Magic", "amount": 5, "armorPenPercent": 40 },
        { "type": "DoT", "target": "CurrentTarget", "damageType": "Magic", "amount": 9, "amountIsTotal": true, "durationSeconds": 2, "intervalSeconds": 0.5, "healPercent": 100 },
        { "type": "Teleport", "target": "Self", "destination": "NextToLowestHpEnemy" },
        { "type": "Damage", "target": "HighestHpEnemy", "damageType": "Physical", "amount": 5 } ] },
      "triggers": [ { "id": 2, "name": "hit", "trigger": "OnBasicAttack", "requiresCharge": true, "effects": [ { "type": "Damage", "target": "CurrentTarget", "damageType": "True", "amount": 1 } ] } ] } ]})";
    auto db = w2f::LoadChampionDatabaseFromJson(good, &err);
    CHECK(db != nullptr);
    if (!db) { std::printf("  %s\n", err.c_str()); return; }
    const ChampionDefinition* a = db->Find(1);
    CHECK(a && a->ability.effects.size() == 5 && a->triggers.size() == 1 && a->triggers[0].requiresCharge);
    if (a && a->ability.effects.size() == 5) {
        const auto* displace = std::get_if<DisplaceEffect>(&a->ability.effects[0].payload);
        CHECK(displace && displace->direction == DisplaceDirection::TowardCaster && displace->hexes == 2);
        CHECK(a->ability.effects[1].target.count == 1);
        const auto* dot = std::get_if<DotEffect>(&a->ability.effects[2].payload);
        CHECK(dot && dot->healPercent == 100);
        CHECK(a->ability.effects[4].target.mode == TargetMode::HighestHpEnemy);
    }
    // The new primitives change the data hash (a snapshot must not restore against retuned shapes).
    auto plain = w2f::LoadChampionDatabaseFromJson(head + R"("ability": { "id": 1, "name": "x", "trigger": "Mana", "effects": [ { "type": "Displace", "target": "CurrentTarget", "direction": "Toward", "hexes": 1 } ] } } ]})", &err);
    auto other = w2f::LoadChampionDatabaseFromJson(head + R"("ability": { "id": 1, "name": "x", "trigger": "Mana", "effects": [ { "type": "Displace", "target": "CurrentTarget", "direction": "Away", "hexes": 1 } ] } } ]})", &err);
    CHECK(plain && other && plain->ContentHash() != other->ContentHash());
}

static void TestProductionItemsAreTheWholeDesignDoc() {
    auto items = P10Items();
    auto traits = sample::LoadProductionTraits();
    auto prod = ProdDb();
    CHECK(items != nullptr && traits != nullptr && prod != nullptr);
    if (!items || !traits || !prod) return;
    std::string err;
    CHECK(w2f::ValidateItemTraits(*items, *traits, &err));
    CHECK(w2f::ValidateSummonReferences(*prod, items.get(), traits.get(), &err));
    // Every recipe of the doc resolves to the right finished item, in both orders.
    struct Recipe { ItemId a, b; const char* name; };
    const Recipe recipes[] = {
        {1, 2, "Sayona's Casket"}, {1, 3, "Soldiers' Soul"}, {1, 4, "Guardians Armor"}, {1, 5, "Gylachster"}, {1, 6, "Mage Shield"}, {1, 8, "Mother's Hands"}, {1, 1, "Big Helmet"}, {1, 7, "Head Shot"},
        {2, 2, "Tear Of Mother"}, {2, 3, "Unalive Sword"}, {2, 4, "Fishtank"}, {2, 5, "Water Gun"}, {2, 6, "Divine Magic"}, {2, 8, "Blue Whale"}, {2, 7, "Fishscale"},
        {3, 3, "Soul's Sword"}, {3, 4, "Deadbeat"}, {3, 5, "Gunfire"}, {3, 6, "Electroblade"}, {3, 8, "HeartBroke"}, {3, 7, "Full Kit"},
        {5, 5, "Twin Snipers"}, {5, 6, "Phaisa's Magic"}, {5, 8, "Betrayed Heart"}, {5, 7, "Guardian Destroyer"},
        {6, 6, "Overcharger"}, {6, 8, "Omnilium's Book"}, {6, 7, "Resist Puncher"},
        {4, 4, "Ironroot Plate"}, {4, 5, "Riposte Guard"}, {4, 6, "Sanctuary Stone"}, {4, 7, "Shatterguard"}, {4, 8, "Final Rampart"},
        {7, 7, "Hunter's Grip"}, {7, 8, "Fickle Heart"}, {8, 8, "Pulsing Heart"},
        {9, 3, "Coregons Emblem"}, {9, 1, "Helios Emblem"}, {9, 2, "Najmi Emblem"}, {9, 4, "Selini Emblem"}, {9, 5, "Phaisa Emblem"}, {9, 6, "Hexagon Emblem"}, {9, 7, "Assassin Emblem"}, {9, 8, "Protector Emblem"},
        {9, 9, "Nature Emblem"},
        {51, 4, "Bastion Emblem"}, {51, 8, "Bruiser Emblem"}, {51, 6, "Sorcerer Emblem"}, {51, 5, "Marksman Emblem"}, {51, 2, "Mystic Emblem"}, {51, 3, "Duelist Emblem"},
        {51, 7, "Gunslinger Emblem"},
    };
    int good = 0;
    for (const Recipe& r : recipes) {
        const ItemDefinition* ab = items->FindCombination(r.a, r.b);
        const ItemDefinition* ba = items->FindCombination(r.b, r.a);
        if (ab && ab == ba && ab->name == r.name) ++good;
        else std::printf("  recipe %u + %u should make %s\n", r.a, r.b, r.name);
    }
    CHECK(good == static_cast<int>(sizeof(recipes) / sizeof(recipes[0])));
    CHECK(sizeof(recipes) / sizeof(recipes[0]) == 36 + 16);   // Items v2: all 36 component pairs
    // Numbers of the latest doc.
    CHECK(items->Find(13)->abilities[0].effects.size() == 1);   // Gylachster (permanent immunity: see the hook test)
    const auto* tick = std::get_if<DamageEffect>(&items->Find(30)->abilities[1].effects[0].payload);   // Twin Snipers' 3% a second
    CHECK(tick && tick->type == DamageType::True && tick->amount.terms.size() == 1 && tick->amount.terms[0].source == StatSource::TargetMaxHp && tick->amount.terms[0].percent == Same(3));
    CHECK(items->Find(30)->abilities[1].trigger == CastTrigger::EveryInterval && items->Find(30)->abilities[1].intervalTicks == 30);
    const auto* omni = std::get_if<HealEffect>(&items->Find(37)->abilities[1].effects[0].payload);   // Fishscale's Omnivamp 25%
    CHECK(omni && omni->amount.terms.size() == 1 && omni->amount.terms[0].source == StatSource::TriggerDamage && omni->amount.terms[0].percent == Same(25));
    CHECK(items->Find(14)->abilities.size() == 2 && items->Find(14)->abilities[1].trigger == CastTrigger::OnShieldBreak && items->Find(14)->abilities[1].shieldFromAbility == 1401);
    CHECK(items->Find(18)->abilities[0].effects[1].condition == EffectCondition::NoDamageTakenSinceCast);
    // The data hash sees the new shapes.
    CHECK(items->ContentHash() != 0);
    const auto hasTrait = [&](ChampionId id, const char* t) { const auto& v = prod->Find(id)->traits; return std::find(v.begin(), v.end(), t) != v.end(); };
    CHECK(prod->Find(9015)->traits == std::vector<std::string>({"Phaisa", "Assassin"}) && hasTrait(9009, "Assassin") && hasTrait(9028, "Assassin"));
}

// ==== Phase 13: Mother Nature (gifts every 3rd round instead of a shop), refreshing burns, Assassin crit chance ==============================

namespace {

std::unique_ptr<MotherNatureDatabase> MnDb(const std::string& json, const ItemDatabase* items = nullptr) {
    std::string err;
    auto db = w2f::LoadMotherNatureDatabaseFromJson(json, items, &err);
    if (!db) std::printf("  Mother Nature data: %s\n", err.c_str());
    return db;
}
// options + one tier holding exactly the given gifts (JSON objects, comma separated).
std::string MnJson(int options, const std::string& gifts, int fromStage = 1) {
    return R"({"version": 1, "options": )" + std::to_string(options) + R"(, "tiers": [ { "id": 1, "name": "T", "fromStage": )" + std::to_string(fromStage) +
           R"(, "gifts": [ )" + gifts + R"( ] } ]})";
}

struct GiftLog : IMatchListener {
    struct Offered { PlayerId player; std::vector<GiftOffer> offers; };
    struct Picked { PlayerId player; int index; GiftOffer gift; bool automatic; int goldConverted; };
    std::vector<Offered> offered;
    std::vector<Picked> picked;
    void OnGiftsOffered(PlayerId p, const std::vector<GiftOffer>& o) override { offered.push_back({p, o}); }
    void OnGiftPicked(PlayerId p, int i, const GiftOffer& g, bool a, int c) override { picked.push_back({p, i, g, a, c}); }
};

// A 2-player match whose EVERY round is a Mother Nature round, started and sitting in the MotherNature phase of round 1.
struct MnMatch {
    std::unique_ptr<MatchManager> match;
    GiftLog log;
    std::unique_ptr<MotherNatureDatabase> data;
    static std::unique_ptr<MnMatch> Make(const ChampionDatabase& db, std::unique_ptr<MotherNatureDatabase> data, const ItemDatabase* items = nullptr,
                                         std::uint64_t seed = 7, const std::function<void(GameConfig&)>& tweak = {}) {
        auto m = std::make_unique<MnMatch>();
        TestGameConfig cfg;
        cfg.match.playerCount = 2;
        cfg.match.motherNatureEveryRounds = 1;
        cfg.match.motherNatureTicks = 30;
        cfg.match.planningTicks = 10;
        cfg.match.combatTicks = 5;
        cfg.match.resolutionTicks = 2;
        cfg.player.startingGold = 10;
        if (tweak) tweak(cfg);
        m->data = std::move(data);
        m->match = MatchManager::Create(cfg, db, seed, nullptr, nullptr, items, nullptr, m->data.get());
        if (!m->match) return nullptr;
        m->match->AddListener(&m->log);
        m->match->Start();
        return m;
    }
};

}  // namespace

static void TestMotherNatureDataFile() {
    auto items = w2f::LoadItemDatabaseFromFile(sample::ProductionItemsPath());
    std::string err;
    auto data = w2f::LoadMotherNatureDatabaseFromFile(sample::ProductionMotherNaturePath(), items.get(), &err);
    CHECK(items != nullptr && data != nullptr);
    if (!items || !data) { std::printf("  %s\n", err.c_str()); return; }
    CHECK(data->Options() == 2 && data->Tiers().size() == 3);
    const MotherNatureTier& early = data->Tiers()[0];
    const MotherNatureTier& mid = data->Tiers()[1];
    const MotherNatureTier& late = data->Tiers()[2];
    CHECK(early.id == 1 && early.fromStage == 1 && mid.id == 2 && mid.fromStage == 3 && late.id == 3 && late.fromStage == 5);
    CHECK(&data->TierFor(1) == &early && &data->TierFor(2) == &early && &data->TierFor(3) == &mid && &data->TierFor(4) == &mid && &data->TierFor(5) == &late && &data->TierFor(9) == &late);
    // Tier 1 (stages 1-2): a component, +5 gold, +4 XP, Mother's Blessing (+3 HP), a unit whose cost scales with the stage.
    CHECK(early.gifts.size() == 5);
    const auto find = [](const MotherNatureTier& t, GiftType type) { std::vector<const GiftDefinition*> out; for (const GiftDefinition& g : t.gifts) if (g.type == type) out.push_back(&g); return out; };
    CHECK(find(early, GiftType::Gold).size() == 1 && find(early, GiftType::Gold)[0]->amount == 5);
    CHECK(find(early, GiftType::Xp).size() == 1 && find(early, GiftType::Xp)[0]->amount == 4);
    CHECK(find(early, GiftType::Heal).size() == 1 && find(early, GiftType::Heal)[0]->amount == 3 && find(early, GiftType::Heal)[0]->name == "Mother's Blessing");
    CHECK(find(early, GiftType::Unit).size() == 1 && find(early, GiftType::Unit)[0]->costs.empty());
    const GiftDefinition& wanderer = *find(early, GiftType::Unit)[0];
    CHECK(wanderer.CostsAt(1) == std::vector<int>({1}) && wanderer.CostsAt(2) == std::vector<int>({1, 2}));   // stage 1: 1-cost; stage 2: 1- or 2-cost
    // Tier 2 (stages 3-4) gifts 3- or 4-cost units; tier 3 (stage 5+) 5-cost ones.
    CHECK(find(mid, GiftType::Unit).size() == 1 && find(mid, GiftType::Unit)[0]->CostsAt(3) == std::vector<int>({3, 4}) && find(mid, GiftType::Unit)[0]->CostsAt(4) == std::vector<int>({3, 4}));
    CHECK(find(early, GiftType::Item).size() == 1 && find(early, GiftType::Item)[0]->itemClass == ItemClass::Component);
    // Tier 3: a completed legendary item, an emblem (low chance), +15 gold, Mother's Miracle (+7 HP), a 5-cost unit.
    CHECK(late.gifts.size() == 5);
    CHECK(find(late, GiftType::Gold)[0]->amount == 15 && find(late, GiftType::Heal)[0]->amount == 7 && find(late, GiftType::Heal)[0]->name == "Mother's Miracle");
    CHECK(find(late, GiftType::Unit)[0]->CostsAt(5) == std::vector<int>({5}) && find(late, GiftType::Unit)[0]->CostsAt(9) == std::vector<int>({5}));
    int legendaryWeight = 0, emblemWeight = 0;
    for (const GiftDefinition* g : find(late, GiftType::Item)) (g->itemClass == ItemClass::Emblem ? emblemWeight : legendaryWeight) += g->weight;
    CHECK(emblemWeight > 0 && emblemWeight < legendaryWeight);   // "low chance"
    // The item classes resolve against the real items.json: 8 components, 36 legendaries, 16 emblems.
    GiftDefinition gift;
    gift.type = GiftType::Item;
    gift.itemClass = ItemClass::Component;
    CHECK((w2f::GiftItemChoices(gift, *items) == std::vector<ItemId>({1, 2, 3, 4, 5, 6, 7, 8})));   // never the Omnilium Seed (9)
    gift.itemClass = ItemClass::Legendary;
    const auto legendaries = w2f::GiftItemChoices(gift, *items);
    CHECK(legendaries.size() == 36 && legendaries.front() == 10 && legendaries.back() == 67);
    gift.itemClass = ItemClass::Emblem;
    CHECK((w2f::GiftItemChoices(gift, *items) == std::vector<ItemId>({40, 41, 42, 43, 44, 45, 46, 47, 48, 52, 53, 54, 55, 56, 57, 58})));
    gift.itemClass = ItemClass::Any;
    CHECK(w2f::GiftItemChoices(gift, *items).size() == items->All().size() - 1);   // "any" never means the Item Remover
    gift.items = {3, 4};
    CHECK((w2f::GiftItemChoices(gift, *items) == std::vector<ItemId>({3, 4})));   // an explicit list wins

    // The hash sees everything a designer can tweak.
    const std::string base = MnJson(1, R"({"id": 1, "name": "G", "type": "Gold", "amount": 5, "weight": 3})");
    const auto a = MnDb(base);
    CHECK(a && a->ContentHash() == MnDb(base)->ContentHash());
    for (const std::string& changed : {MnJson(1, R"({"id": 1, "name": "G", "type": "Gold", "amount": 6, "weight": 3})"), MnJson(1, R"({"id": 1, "name": "G", "type": "Gold", "amount": 5, "weight": 4})"),
                                       MnJson(1, R"({"id": 1, "name": "H", "type": "Gold", "amount": 5, "weight": 3})"), MnJson(1, R"({"id": 2, "name": "G", "type": "Gold", "amount": 5, "weight": 3})"),
                                       std::string(base).replace(base.find("\"T\""), 3, "\"U\"")}) {
        const auto b = MnDb(changed);
        CHECK(b && a && a->ContentHash() != b->ContentHash());
    }

    // A designer's mistakes are refused with the place and the reason.
    struct Bad { std::string json; const char* mention; };
    const std::string g1 = R"({"id": 1, "name": "G", "type": "Gold", "amount": 5})";
    const std::string g2 = R"({"id": 2, "name": "X", "type": "Xp", "amount": 4})";
    const Bad bad[] = {
        {MnJson(2, g1), "at least 2 gifts"},
        {MnJson(5, g1 + "," + g2), "options"},
        {MnJson(1, g1 + "," + R"({"id": 1, "name": "Dup", "type": "Xp", "amount": 4})"), "duplicate gift id"},
        {MnJson(1, g1, 2), "first tier must start at stage 1"},
        {MnJson(1, R"({"id": 1, "name": "G", "type": "Gold"})"), "amount"},
        {MnJson(1, R"({"id": 1, "name": "G", "type": "Gold", "amount": 0})"), "amount"},
        {MnJson(1, R"({"id": 1, "name": "G", "type": "Gold", "amount": 5, "weight": 0})"), "weight"},
        {MnJson(1, R"({"id": 1, "name": "G", "type": "Present", "amount": 5})"), "unknown value"},
        {MnJson(1, R"({"id": 1, "name": "G", "type": "Gold", "amount": 5, "costs": [2]})"), "costs"},
        {MnJson(1, R"({"id": 1, "name": "G", "type": "Gold", "amount": 5, "colour": "red"})"), "colour"},
        {MnJson(1, R"({"id": 1, "name": "U", "type": "Unit"})"), "costs"},
        {MnJson(1, R"({"id": 1, "name": "U", "type": "Unit", "costs": [6]})"), "costs"},
        {MnJson(1, R"({"id": 1, "name": "U", "type": "Unit", "costs": []})"), "costs"},
        {MnJson(1, R"({"id": 1, "name": "U", "type": "Unit", "costs": [1], "costsByStage": [ {"fromStage": 1, "costs": [1]} ]})"), "not both"},
        {MnJson(1, R"({"id": 1, "name": "U", "type": "Unit", "costsByStage": [ {"fromStage": 2, "costs": [1]} ]})"), "start at fromStage 1"},
        {MnJson(1, R"({"id": 1, "name": "U", "type": "Unit", "costsByStage": [ {"fromStage": 1, "costs": [1]}, {"fromStage": 1, "costs": [2]} ]})"), "ascend"},
        {MnJson(1, R"({"id": 1, "name": "U", "type": "Unit", "costsByStage": [ {"fromStage": 1, "costs": []} ]})"), "at least one cost"},
        {MnJson(1, R"({"id": 1, "name": "U", "type": "Unit", "costsByStage": [ {"fromStage": 1, "costs": [7]} ]})"), "costs"},
        {MnJson(1, R"({"id": 1, "name": "G", "type": "Gold", "amount": 5, "costsByStage": [ {"fromStage": 1, "costs": [1]} ]})"), "costsByStage"},
        {MnJson(1, R"({"id": 1, "name": "I", "type": "Item"})"), "itemClass"},
        {MnJson(1, R"({"id": 1, "name": "I", "type": "Item", "itemClass": "Component", "items": [1]})"), "either"},
        {MnJson(1, R"({"id": 1, "name": "I", "type": "Item", "itemClass": "Shiny"})"), "unknown value"},
        {MnJson(1, R"({"id": 1, "name": "I", "type": "Item", "items": [99999]})"), "not in the item data"},
        {MnJson(1, R"({"id": 1, "name": "G", "type": "Gold", "amount": 5, "itemClass": "Any"})"), "itemClass"},
        {R"({"version": 2, "tiers": []})", "version"},
        {R"({"version": 1})", "tiers"},
        {R"({"version": 1, "tiers": []})", "at least one tier"},
    };
    for (const Bad& b : bad) {
        std::string e;
        const bool loaded = w2f::LoadMotherNatureDatabaseFromJson(b.json, items.get(), &e) != nullptr;
        const bool ok = !loaded && e.find(b.mention) != std::string::npos;
        if (!ok) std::printf("  wanted an error mentioning '%s', got %s'%s'\n", b.mention, loaded ? "NO ERROR " : "", e.c_str());
        CHECK(ok);
    }
    // An item class with no member in the item data is refused too.
    auto few = w2f::LoadItemDatabaseFromJson(R"({"version": 1, "items": [ {"id": 1, "name": "A", "stats": {"armor": 1}} ]})");
    std::string e;
    CHECK(few && w2f::LoadMotherNatureDatabaseFromJson(MnJson(1, R"({"id": 1, "name": "I", "type": "Item", "itemClass": "Emblem"})"), few.get(), &e) == nullptr && e.find("no item of that class") != std::string::npos);
    CHECK(w2f::LoadMotherNatureDatabaseFromFile("/definitely/not/here.json", items.get(), &e) == nullptr && e.find("cannot open") != std::string::npos);
    CHECK(MnDb(base, items.get()) != nullptr);
}

static void TestMotherNatureRewards() {
    auto prod = ProdDb();
    auto items = w2f::LoadItemDatabaseFromFile(sample::ProductionItemsPath());
    CHECK(prod != nullptr && items != nullptr);
    if (!prod || !items) return;
    const auto only = [&](const std::string& gift, const std::function<void(GameConfig&)>& tweak = {}) {
        return MnMatch::Make(*prod, MnDb(MnJson(1, gift), items.get()), items.get(), 7, tweak);
    };
    {   // Gold: +5.
        auto m = only(R"({"id": 1, "name": "G", "type": "Gold", "amount": 5})");
        CHECK(m && m->match->Phase() == MatchPhase::MotherNature && m->match->GiftOffers(0).size() == 1);
        if (!m) return;
        const int before = m->match->Players().Get(0)->Gold();
        CHECK(m->match->TryPickGift(0, 0) == ActionResult::Ok);
        CHECK(m->match->Players().Get(0)->Gold() == before + 5 && m->match->GiftSettled(0) && m->match->GiftOffers(0).empty());
        CHECK(m->log.picked.size() == 1 && m->log.picked[0].player == 0 && m->log.picked[0].index == 0 && m->log.picked[0].gift.type == GiftType::Gold &&
              m->log.picked[0].gift.amount == 5 && !m->log.picked[0].automatic && m->log.picked[0].goldConverted == 0);
    }
    {   // XP: +4 XP (several level-ups on the early curve: 2 + 2 XP make level 3).
        auto m = only(R"({"id": 1, "name": "X", "type": "Xp", "amount": 4})");
        if (!m) return;
        const PlayerState& p = *m->match->Players().Get(0);
        const int levelBefore = p.Level(), xpBefore = p.Xp();
        CHECK(m->match->TryPickGift(0, 0) == ActionResult::Ok);
        CHECK(p.Level() > levelBefore || p.Xp() == xpBefore + 4);
        CHECK(p.Level() == 3 && p.Xp() == 0);
    }
    {   // Heal: +3 health, never above the starting health.
        auto m = only(R"({"id": 1, "name": "H", "type": "Heal", "amount": 3})");
        if (!m) return;
        m->match->PlayersMutable().Get(0)->ApplyDamage(10);
        m->match->PlayersMutable().Get(1)->ApplyDamage(1);
        CHECK(m->match->Players().Get(0)->Health() == 90);
        CHECK(m->match->TryPickGift(0, 0) == ActionResult::Ok && m->match->Players().Get(0)->Health() == 93);
        CHECK(m->match->TryPickGift(1, 0) == ActionResult::Ok && m->match->Players().Get(1)->Health() == 100);   // 99 + 3 = capped at 100
    }
    {   // Item: a random component, into the bag.
        auto m = only(R"({"id": 1, "name": "C", "type": "Item", "itemClass": "Component"})");
        if (!m) return;
        CHECK(m->match->GiftOffers(0).size() == 1 && m->match->GiftOffers(0)[0].item >= 1 && m->match->GiftOffers(0)[0].item <= 8);
        const ItemId promised = m->match->GiftOffers(0)[0].item;
        CHECK(m->match->TryPickGift(0, 0) == ActionResult::Ok);
        CHECK(m->match->Players().Get(0)->ItemBag() == std::vector<ItemId>({promised}));   // exactly what was shown
    }
    {   // Unit: a champion of an allowed cost, checked out of the pool while on offer.
        auto m = only(R"({"id": 1, "name": "U", "type": "Unit", "costs": [2, 3]})");
        if (!m) return;
        const GiftOffer offer = m->match->GiftOffers(0)[0];
        CHECK(offer.champion != nullptr && (offer.champion->cost == 2 || offer.champion->cost == 3) && !offer.champion->summon);
        CHECK(m->match->VerifyPoolIntegrity() && m->match->Pool().Remaining(offer.champion->id) < m->match->Pool().InitialCopies(offer.champion->id));
        CHECK(m->match->TryPickGift(0, 0) == ActionResult::Ok);
        CHECK(m->match->Players().Get(0)->Roster().Count() == 1 && m->match->Players().Get(0)->Roster().Units()[0].champion == offer.champion);
        CHECK(m->match->VerifyPoolIntegrity());
        CHECK(m->log.picked.size() == 1 && m->log.picked[0].gift.champion == offer.champion && m->log.picked[0].goldConverted == 0);
    }
    {   // A unit with no room for it is paid as gold (its cost) instead, and the copy goes back to the pool.
        auto m = only(R"({"id": 1, "name": "U", "type": "Unit", "costs": [5]})");
        if (!m) return;
        PlayerState* p = m->match->PlayersMutable().Get(0);
        int filled = 0;
        for (int round = 0; round < 2; ++round) {
            for (const ChampionDefinition& c : prod->All()) {
                if (c.summon || c.cost == 5 || !p->CanAcquire(&c)) continue;
                p->AcquireUnit(&c, 0);
                ++filled;
            }
        }
        const GiftOffer offer = m->match->GiftOffers(0)[0];
        CHECK(filled >= 20 && !p->CanAcquire(offer.champion));
        const int goldBefore = p->Gold();
        const int remainingBefore = m->match->Pool().Remaining(offer.champion->id);
        CHECK(m->match->TryPickGift(0, 0) == ActionResult::Ok);
        CHECK(p->Gold() == goldBefore + 5 && m->log.picked.size() == 1 && m->log.picked[0].goldConverted == 5);
        CHECK(m->match->Pool().Remaining(offer.champion->id) == remainingBefore + 1);   // the checked-out copy came back
    }
}

static void TestMotherNaturePhaseFlow() {
    auto prod = ProdDb();
    auto items = w2f::LoadItemDatabaseFromFile(sample::ProductionItemsPath());
    CHECK(prod != nullptr && items != nullptr);
    if (!prod || !items) return;
    // The whole production gift table, 3 players, Mother Nature every 3rd round: rounds 1-2 are ordinary, round 3 is hers.
    auto data = w2f::LoadMotherNatureDatabaseFromFile(sample::ProductionMotherNaturePath(), items.get());
    CHECK(data != nullptr);
    if (!data) return;
    TestGameConfig cfg;
    cfg.match.playerCount = 3;
    cfg.match.motherNatureTicks = 40;
    cfg.match.planningTicks = 12;
    cfg.match.combatTicks = 4;
    cfg.match.resolutionTicks = 2;
    cfg.player.startingGold = 20;
    auto match = MatchManager::Create(cfg, *prod, 99, nullptr, nullptr, items.get(), nullptr, data.get());
    GiftLog log;
    match->AddListener(&log);
    match->Start();
    CHECK(!match->IsMotherNatureRound() && match->Phase() == MatchPhase::Planning && match->Players().Get(0)->Shop().Slots()[0] != nullptr);
    CHECK(match->TryPickGift(0, 0) == ActionResult::WrongPhase);   // no gifts outside her phase
    while (match->Round() < 3) match->Tick();
    CHECK(match->Round() == 3 && match->IsMotherNatureRound() && match->Phase() == MatchPhase::MotherNature);

    // Everyone alive was offered 2 DISTINCT gifts from the early tier, in seat order, before the phase event.
    CHECK(log.offered.size() == 3 && log.offered[0].player == 0 && log.offered[1].player == 1 && log.offered[2].player == 2);
    for (const GiftLog::Offered& o : log.offered) {
        CHECK(o.offers.size() == 2 && o.offers[0].gift != o.offers[1].gift);
        for (const GiftOffer& g : o.offers) CHECK(g.gift >= 101 && g.gift <= 105);
    }
    CHECK(match->VerifyPoolIntegrity());
    // The phase is closed to everything but the pick: no shop, no XP, no moves.
    CHECK(match->TryBuyXp(0) == ActionResult::WrongPhase && match->TryRerollShop(0) == ActionResult::WrongPhase && match->TryBuyShopUnit(0, 0) == ActionResult::WrongPhase);
    CHECK(match->TryPickGift(0, 2) == ActionResult::InvalidSlot && match->TryPickGift(0, 99) == ActionResult::InvalidSlot);
    CHECK(match->TryPickGift(77, 0) == ActionResult::InvalidPlayer);

    // Player 0 picks their second offer; picking twice is refused; the rest of the table is untouched.
    const GiftOffer chosen = match->GiftOffers(0)[1];
    CHECK(match->TryPickGift(0, 1) == ActionResult::Ok && match->GiftSettled(0));
    CHECK(match->TryPickGift(0, 0) == ActionResult::AlreadyPicked && match->GiftOffers(0).empty());
    CHECK(log.picked.size() == 1 && log.picked[0].gift.gift == chosen.gift && log.picked[0].index == 1 && !log.picked[0].automatic);
    CHECK(match->Phase() == MatchPhase::MotherNature && !match->GiftSettled(1));   // still waiting for the others
    CHECK(match->VerifyPoolIntegrity());

    // Player 1 picks too; player 2 never does. The phase runs its full length, then player 2 gets their FIRST offer automatically.
    const GiftOffer firstOfThird = match->GiftOffers(2)[0];
    CHECK(match->TryPickGift(1, 0) == ActionResult::Ok);
    const int remaining = match->TicksRemainingInPhase();
    int ticks = 0;
    while (match->Phase() == MatchPhase::MotherNature) { match->Tick(); ++ticks; }
    CHECK(remaining > 1 && ticks == remaining);   // it waited for the player who never chose, for the whole rest of the phase
    CHECK(match->Phase() == MatchPhase::Planning && match->Round() == 3);
    CHECK(log.picked.size() == 3 && log.picked[2].player == 2 && log.picked[2].automatic && log.picked[2].index == 0 && log.picked[2].gift.gift == firstOfThird.gift);
    // The offers are gone, and (demo 1.1) the round's Planning phase has its shop like any other.
    for (PlayerId p = 0; p < 3; ++p) {
        CHECK(match->GiftOffers(p).empty());
        for (const ChampionDefinition* slot : match->Players().Get(p)->Shop().Slots()) CHECK(slot != nullptr);
    }
    CHECK(match->TryRerollShop(0) == ActionResult::Ok);
    CHECK(match->TryBuyXp(0) == ActionResult::Ok);
    CHECK(match->VerifyPoolIntegrity() && match->VerifyRosterLayouts());
    // The next round is ordinary again.
    while (match->Round() == 3) match->Tick();
    CHECK(match->Round() == 4 && !match->IsMotherNatureRound() && match->Phase() == MatchPhase::Planning);
    CHECK(match->Players().Get(0)->Shop().Slots()[0] != nullptr && match->TryRerollShop(0) == ActionResult::Ok);
}

static void TestMotherNatureEarlyEndAndDeterminism() {
    auto prod = ProdDb();
    auto items = w2f::LoadItemDatabaseFromFile(sample::ProductionItemsPath());
    CHECK(prod != nullptr && items != nullptr);
    if (!prod || !items) return;
    const std::string gifts = R"({"id": 1, "name": "G", "type": "Gold", "amount": 5}, {"id": 2, "name": "X", "type": "Xp", "amount": 4}, {"id": 3, "name": "U", "type": "Unit", "costs": [1, 2, 3, 4, 5]})";
    {   // Once everybody has chosen, the phase ends at once instead of running out its 30 ticks.
        auto m = MnMatch::Make(*prod, MnDb(MnJson(2, gifts), items.get()), items.get());
        CHECK(m && m->match->Phase() == MatchPhase::MotherNature);
        if (!m) return;
        m->match->Tick();
        CHECK(m->match->Phase() == MatchPhase::MotherNature);
        CHECK(m->match->TryPickGift(0, 0) == ActionResult::Ok);
        m->match->Tick();
        CHECK(m->match->Phase() == MatchPhase::MotherNature);
        CHECK(m->match->TryPickGift(1, 1) == ActionResult::Ok);
        m->match->Tick();
        CHECK(m->match->Phase() == MatchPhase::Planning && m->match->Round() == 1);
        CHECK(m->log.picked.size() == 2 && !m->log.picked[0].automatic && !m->log.picked[1].automatic);
        CHECK(m->match->VerifyPoolIntegrity());
    }
    {   // With nobody choosing, the phase lasts exactly motherNatureTicks and everyone gets their first offer.
        auto m = MnMatch::Make(*prod, MnDb(MnJson(2, gifts), items.get()), items.get());
        if (!m) return;
        for (int i = 0; i < 29; ++i) m->match->Tick();
        CHECK(m->match->Phase() == MatchPhase::MotherNature && m->match->TicksRemainingInPhase() == 1);
        m->match->Tick();
        CHECK(m->match->Phase() == MatchPhase::Planning && m->log.picked.size() == 2 && m->log.picked[0].automatic && m->log.picked[1].automatic);
        CHECK(m->log.picked[0].index == 0 && m->log.picked[0].gift.gift == m->log.offered[0].offers[0].gift);
        CHECK(m->match->VerifyPoolIntegrity());
    }
    {   // Same seed, same gifts and the same state on every tick; another seed, another table.
        const auto trace = [&](std::uint64_t seed) {
            auto m = MnMatch::Make(*prod, MnDb(MnJson(2, gifts), items.get()), items.get(), seed);
            std::vector<std::uint64_t> hashes;
            std::vector<std::uint32_t> offered;
            if (!m) return std::make_pair(hashes, offered);
            for (int i = 0; i < 200 && !m->match->IsFinished(); ++i) {
                hashes.push_back(m->match->StateHash());
                m->match->Tick();
            }
            for (const auto& o : m->log.offered) for (const GiftOffer& g : o.offers) offered.push_back(g.gift * 1000 + (g.champion != nullptr ? g.champion->id % 1000 : 0));
            return std::make_pair(hashes, offered);
        };
        const auto a = trace(11), b = trace(11), c = trace(12);
        CHECK(!a.second.empty() && a == b && a.first != c.first);
    }
    {   // Unit gifts are checked out of the pool one player at a time: with a pool of ONE copy per champion and only 5-cost gifts (7 champions in Roster v2),
        // 8 players cannot all be offered a unit when they take 2 options each -- nobody is offered a copy that is not there, nothing crashes, and every copy is accounted for.
        auto m = MnMatch::Make(*prod, MnDb(MnJson(2, R"({"id": 1, "name": "U", "type": "Unit", "costs": [5]}, {"id": 2, "name": "G", "type": "Gold", "amount": 5})"), items.get()), items.get(), 3,
                               [](GameConfig& cfg) { cfg.match.playerCount = 8; cfg.pool.copiesPerTier = {{1, 1, 1, 1, 1}}; });
        CHECK(m && m->match->Phase() == MatchPhase::MotherNature);
        if (!m) return;
        int unitOffers = 0;
        for (const auto& o : m->log.offered) for (const GiftOffer& g : o.offers) unitOffers += g.type == GiftType::Unit ? 1 : 0;
        CHECK(unitOffers == 7 && m->log.offered.size() == 8);   // exactly the 7 copies that exist
        CHECK(m->match->VerifyPoolIntegrity());
        for (int i = 0; i < 40 && m->match->Phase() == MatchPhase::MotherNature; ++i) m->match->Tick();
        CHECK(m->match->Phase() == MatchPhase::Planning && m->match->VerifyPoolIntegrity());
    }
    {   // The tier follows the STAGE: with one round per stage, round 4 is stage 4 and switches to the later tier.
        const std::string twoTiers = R"({"version": 1, "options": 1, "tiers": [
            { "id": 1, "name": "Early", "fromStage": 1, "gifts": [ {"id": 11, "name": "A", "type": "Gold", "amount": 1} ] },
            { "id": 3, "name": "Late", "fromStage": 4, "gifts": [ {"id": 33, "name": "B", "type": "Gold", "amount": 2} ] } ]})";
        auto m = MnMatch::Make(*prod, MnDb(twoTiers), nullptr, 5, [](GameConfig& cfg) { cfg.match.firstStageRounds = 1; cfg.match.roundsPerStage = 1; cfg.match.firstStagePveRounds = 0; cfg.match.pveRoundInLaterStages = 0; });
        if (!m) return;
        for (int i = 0; i < 400 && m->match->Round() < 5; ++i) m->match->Tick();
        std::vector<std::uint32_t> perRound;
        for (const auto& o : m->log.offered) if (o.player == 0) perRound.push_back(o.offers.empty() ? 0 : o.offers[0].gift);
        CHECK(perRound.size() >= 4 && perRound[0] == 11 && perRound[2] == 11 && perRound[3] == 33);
    }
}

static void TestMotherNatureSnapshotAndBots() {
    auto prod = ProdDb();
    auto items = w2f::LoadItemDatabaseFromFile(sample::ProductionItemsPath());
    CHECK(prod != nullptr && items != nullptr);
    if (!prod || !items) return;
    const std::string gifts = R"({"id": 1, "name": "G", "type": "Gold", "amount": 5}, {"id": 2, "name": "U", "type": "Unit", "costs": [2, 3]}, {"id": 3, "name": "C", "type": "Item", "itemClass": "Component"})";
    auto m = MnMatch::Make(*prod, MnDb(MnJson(2, gifts), items.get()), items.get(), 21);
    CHECK(m && m->match->Phase() == MatchPhase::MotherNature);
    if (!m) return;
    m->match->Tick();
    CHECK(m->match->TryPickGift(0, 0) == ActionResult::Ok);   // player 0 has chosen, player 1 has not: offers AND a settled flag are in the snapshot
    const std::vector<std::uint8_t> bytes = m->match->Snapshot();
    SnapshotInfo info;
    std::string err;
    CHECK(w2f::ReadSnapshotInfo(bytes, info, &err) && info.version == w2f::kSnapshotVersion && info.phase == static_cast<std::uint8_t>(MatchPhase::MotherNature) &&
          info.motherNatureHash == m->data->ContentHash() && info.stateHash == m->match->StateHash());
    const auto restore = [&](const MotherNatureDatabase* data, const RestoreOptions& options = RestoreOptions{}) {
        TestGameConfig cfg;
        cfg.match.playerCount = 2;
        cfg.match.motherNatureEveryRounds = 1;
        cfg.match.motherNatureTicks = 30;
        cfg.match.planningTicks = 10;
        cfg.match.combatTicks = 5;
        cfg.match.resolutionTicks = 2;
        cfg.player.startingGold = 10;
        return MatchManager::Restore(bytes, cfg, *prod, nullptr, &err, items.get(), nullptr, data, options);
    };
    auto twin = restore(m->data.get());
    CHECK(twin != nullptr && twin->StateHash() == m->match->StateHash() && twin->Snapshot() == bytes);
    if (twin) {
        CHECK(twin->GiftSettled(0) && !twin->GiftSettled(1) && twin->GiftOffers(1).size() == m->match->GiftOffers(1).size() && twin->VerifyPoolIntegrity());
        // The restored match plays on exactly like the original: same pick, same state, on every tick.
        CHECK(twin->TryPickGift(1, 0) == ActionResult::Ok && m->match->TryPickGift(1, 0) == ActionResult::Ok);
        bool same = twin->StateHash() == m->match->StateHash();
        for (int i = 0; i < 60; ++i) {
            twin->Tick();
            m->match->Tick();
            same = same && twin->StateHash() == m->match->StateHash();
        }
        CHECK(same && twin->Round() == m->match->Round());
    }
    // Different Mother Nature data (or none) cannot restore it, unless the caller forces it -- and a forced restore still checks every offer.
    auto other = MnDb(MnJson(2, gifts + R"(, {"id": 4, "name": "H", "type": "Heal", "amount": 3})"), items.get());
    CHECK(restore(other.get()) == nullptr && err.find("Mother Nature data") != std::string::npos);
    CHECK(restore(nullptr) == nullptr && err.find("Mother Nature data") != std::string::npos);
    RestoreOptions loose;
    loose.requireMatchingData = false;
    auto without = MnDb(MnJson(1, R"({"id": 1, "name": "G", "type": "Gold", "amount": 5}, {"id": 9, "name": "Z", "type": "Xp", "amount": 1})"), items.get());
    if (m->match->GiftOffers(1).size() > 0) {
        bool wantsUnknownGift = false;
        for (const GiftOffer& g : m->match->GiftOffers(1)) wantsUnknownGift = wantsUnknownGift || g.gift == 2 || g.gift == 3;
        if (wantsUnknownGift) CHECK(restore(without.get(), loose) == nullptr && !err.empty());
    }
    // Flipped bytes never restore (the trailer checksum, and beyond that every offer is checked against the data).
    int tested = 0;
    for (std::size_t i = 0; i < bytes.size(); i += 2) {
        auto bad = bytes;
        bad[i] ^= 0x40;
        TestGameConfig cfg;
        cfg.match.playerCount = 2;
        CHECK(MatchManager::Restore(bad, cfg, *prod, nullptr, &err, items.get(), nullptr, m->data.get()) == nullptr);
        ++tested;
    }
    CHECK(tested > 100 && tested == static_cast<int>((bytes.size() + 1) / 2));

    // A bot takes the most useful gift: a unit, then an item, then gold.
    auto bots = MnMatch::Make(*prod, MnDb(MnJson(2, R"({"id": 1, "name": "G", "type": "Gold", "amount": 5}, {"id": 2, "name": "U", "type": "Unit", "costs": [2, 3]})"), items.get()), items.get(), 4);
    CHECK(bots && bots->match->GiftOffers(0).size() == 2);
    if (bots) {
        AIBotController bot(0, 4);
        bot.Tick(*bots->match);
        CHECK(bots->match->GiftSettled(0) && bots->match->Players().Get(0)->Roster().Count() == 1 && bots->log.picked.size() == 1 && bots->log.picked[0].gift.type == GiftType::Unit);
        bot.Tick(*bots->match);   // nothing more to do
        CHECK(bots->log.picked.size() == 1);
    }
}

// ==== Trait system v2 (September 2026): classes, Helios Rally, Phaisa mutations, Selini paths, Hexagon's Invention, Hexa's pilot, Nature's plants,
// Cyla's Fishbones, and the match-level half (plants on the board, modules, star dust, the Rift Herald, snapshots) =============================

namespace {

// A stand-in for the combat simulator: every fight is won by the away side (the home player loses), and the home side's first unit scored
// `takedowns` takedowns. Lets the match-level trait rewards be tested without depending on who would really win.
class AwayWinsSimulator : public ICombatSimulator {
public:
    explicit AwayWinsSimulator(int takedowns) : takedowns_(takedowns) {}
    std::vector<CombatOutcome> Simulate(const CombatContext& context) override {
        std::vector<CombatOutcome> out;
        for (const Matchup& m : context.matchups) {
            CombatOutcome o;
            o.matchup = m;
            o.winner = CombatWinner::Away;
            o.winnerSurvivors = 1;
            const PlayerState* home = context.players.Get(m.home);
            if (home != nullptr && takedowns_ > 0) {
                for (const UnitInstance& u : home->Roster().Units()) {
                    if (u.location == LocationType::Board && !u.champion->plant) { o.log.takedowns.emplace_back(u.id, takedowns_); break; }
                }
            }
            o.log.checksum = o.log.ComputeChecksum();
            out.push_back(std::move(o));
        }
        return out;
    }
private:
    int takedowns_;
};

}  

// Najmi's win/lose loop (2026-12): the side pays, 2 results in a row on the side open the cash-out, switching starts the count over.
static void TestNajmiWinLoseLoop() {
    auto traits = w2f::LoadTraitDatabaseFromJson(R"({"version": 1, "traits": [ {"id": 7, "name": "Najmi", "breakpoints": [
        {"count": 1, "starDust": {"onLoss": 20, "perLossStreak": 5, "onWin": 30, "perWinStreak": 10, "bonusPercent": 50, "cashOutAfter": 2}} ]} ]})");
    CHECK(traits != nullptr);
    if (!traits) return;
    const StarDustRule& rule = traits->All()[0].breakpoints[0].starDust;
    CHECK(rule.onWin == 30 && rule.perWinStreak == 10 && rule.bonusPercent == 50 && rule.cashOutAfter == 2 && rule.Any());
    // Loader errors name the field.
    std::string err;
    CHECK(!w2f::LoadTraitDatabaseFromJson(R"({"version": 1, "traits": [ {"id": 7, "name": "N", "breakpoints": [ {"count": 1, "starDust": {"cashOutAfter": 11}} ]} ]})", &err) &&
          err.find("cashOutAfter") != std::string::npos);
    CHECK(!w2f::LoadTraitDatabaseFromJson(R"({"version": 1, "traits": [ {"id": 7, "name": "N", "breakpoints": [ {"count": 1, "starDust": {"onWinn": 1}} ]} ]})", &err));

    // The side: Planning only, switching resets the streak (not the dust), the same side again changes nothing.
    auto db = sample::MakeCombatDatabase();
    CHECK(db != nullptr);
    if (!db) return;
    auto match = PlanningMatch(*db, nullptr);
    PlayerState* p = match->PlayersMutable().Get(0);
    CHECK(p->Traits().najmiSide == NajmiSide::Lose);   // the default: the loop before 2026-12
    p->TraitsMutable().sideStreak = 1;
    p->TraitsMutable().starDust = 40;
    const std::uint64_t h0 = match->StateHash();
    CHECK(match->TrySetNajmiSide(0, NajmiSide::Lose) == ActionResult::Ok && match->StateHash() == h0);
    CHECK(match->TrySetNajmiSide(0, NajmiSide::Win) == ActionResult::Ok);
    CHECK(p->Traits().najmiSide == NajmiSide::Win && p->Traits().sideStreak == 0 && p->Traits().starDust == 40 && match->StateHash() != h0);
    CHECK(match->TrySetNajmiSide(99, NajmiSide::Win) != ActionResult::Ok);
    while (match->Phase() == MatchPhase::Planning) match->Tick();
    const std::uint64_t h1 = match->StateHash();
    CHECK(match->TrySetNajmiSide(0, NajmiSide::Lose) != ActionResult::Ok && match->StateHash() == h1 && p->Traits().najmiSide == NajmiSide::Win);
    // TraitProgress equality (snapshot round trips compare with it) sees the new fields.
    p->TraitsMutable().sideStreak = 3;
    p->TraitsMutable().prototypes = {102};
    TraitProgress copy = p->Traits();
    CHECK(copy == p->Traits());
    copy.prototypes.clear();
    CHECK(!(copy == p->Traits()));
}

// The origins' match rules (MatchTraits.cpp, a port of Origins.luau + the 2026-12-18 Najmi): two players, every round a player combat;
// seat 0 fields the origin, seat 1 an empty board (so seat 0 wins every fight), or the other way round.
static void TestV2Origins() {
    std::string error;
    auto data = v2::LoadData(std::string(W2F_DATA_DIR) + "/v2", &error);
    CHECK(data != nullptr);
    if (!data) return;
    V2Catalog catalog;
    CHECK(BuildV2Catalog(*data, catalog, &error));
    if (!catalog.champions) return;
    const ChampionDatabase& db = *catalog.champions;
    const auto makeMatch = [&](std::uint64_t seed) {
        GameConfig cfg;
        cfg.match.playerCount = 2;
        cfg.match.planningTicks = 30;
        cfg.match.resolutionTicks = 3;
        cfg.match.firstStagePveRounds = 0;
        cfg.match.pveRoundInLaterStages = 0;
        cfg.match.motherNatureEveryRounds = 0;
        cfg.match.openingUnitCosts.clear();
        auto match = MatchManager::Create(cfg, db, seed, std::make_unique<V2CombatSimulator>(*data), &error, catalog.items.get(),
                                          catalog.encounters.get(), nullptr, catalog.traits.get(), data.get());
        CHECK(match != nullptr);
        if (match) match->Start();
        return match;
    };
    // A unit onto the board at (x, y) through the match (so the upkeep runs). Returns its id.
    const auto field = [&](MatchManager& m, PlayerId seat, ChampionId champion, int x, int y, int star = 1) {
        PlayerState* p = m.PlayersMutable().Get(seat);
        while (p->Level() < 9) p->AddXp(2);
        CHECK(m.PoolMutable().Take(db.Find(champion), SharedChampionPool::CopiesForStarLevel(star)));
        CHECK(p->AcquireUnit(db.Find(champion), 0, star) == ActionResult::Ok);
        UnitId id = 0;
        for (const UnitInstance& u : p->Roster().Units()) id = u.champion->id == champion ? u.id : id;
        CHECK(m.TryMoveUnit(seat, id, LocationType::Board, x, y) == ActionResult::Ok);
        return id;
    };
    const auto owns = [](const PlayerState& p, ChampionId champion) {
        for (const UnitInstance& u : p.Roster().Units()) {
            if (u.champion->id == champion) return &u;
        }
        return static_cast<const UnitInstance*>(nullptr);
    };
    const auto nextPlanning = [](MatchManager& m) {   // play one round to the next Planning
        const int round = m.Round();
        for (int guard = 0; guard < 100000 && !(m.Round() > round && m.Phase() == MatchPhase::Planning); ++guard) m.Tick();
    };

    // Selini: a path for every player from the seed (the same twice; both paths occur).
    {
        bool seen[2] = {false, false};
        for (std::uint64_t seed = 1; seed <= 12; ++seed) {
            auto a = makeMatch(seed), b = makeMatch(seed);
            if (!a || !b) return;
            for (PlayerId seat : {PlayerId{0}, PlayerId{1}}) {
                const SeliniPath path = a->Players().Get(seat)->Traits().seliniPath;
                CHECK(path == b->Players().Get(seat)->Traits().seliniPath);
                seen[static_cast<int>(path)] = true;
            }
        }
        CHECK(seen[0] && seen[1]);
        // Enlightenment: +1 XP after a player combat with Selini (2).
        auto m = makeMatch(5);
        if (!m) return;
        PlayerState* p = m->PlayersMutable().Get(0);
        p->TraitsMutable().seliniPath = SeliniPath::Enlightenment;
        field(*m, 0, 9025, 2, 0);   // Nyx
        field(*m, 0, 9009, 3, 0);   // Lunis
        const int xp = p->Xp(), level = p->Level();
        nextPlanning(*m);
        CHECK(p->Level() > level || p->Xp() == xp + 1 + m->Config().player.passiveXpPerRound);
    }
    // Nature: (2) grows Stonebark (a Tank: front row, centre first); it goes when (2) is gone. It takes no board slot.
    {
        auto m = makeMatch(3);
        if (!m) return;
        PlayerState* p = m->PlayersMutable().Get(0);
        field(*m, 0, 9046, 0, 0);   // Moss
        CHECK(owns(*p, 9110) == nullptr);
        const UnitId thorn = field(*m, 0, 9047, 1, 0);
        const UnitInstance* stump = owns(*p, 9110);
        CHECK(stump != nullptr && stump->location == LocationType::Board && stump->x == 3 && stump->y == kBoardRows - 1);
        CHECK(p->Roster().BoardCount() == 2);
        CHECK(m->TryMoveUnit(0, thorn, LocationType::Bench, 0, 0) == ActionResult::Ok);
        CHECK(owns(*p, 9110) == nullptr);
    }
    // Hexagon: (2) offers 3 of the 6 modules (catalog ids 1..6); the pick is installed and rides into the fight; one slot = no new offer.
    {
        auto m = makeMatch(4);
        if (!m) return;
        CHECK(catalog.traits->FindByName("Hexagon")->modules.size() == 6);
        field(*m, 0, 9019, 0, 0);   // Bit
        CHECK(!m->PendingTraitChoice(0).Pending());
        field(*m, 0, 9003, 1, 0);   // Cyla
        const TraitChoice offer = m->PendingTraitChoice(0);
        CHECK(offer.kind == TraitChoiceKind::Module && offer.trait == 3 && offer.options.size() == 3);
        CHECK(m->TryPickTraitChoice(0, 7) == ActionResult::InvalidSlot && m->TryPickTraitChoice(0, -1) == ActionResult::InvalidSlot);
        CHECK(m->TryPickTraitChoice(0, 1) == ActionResult::Ok);
        CHECK(m->Players().Get(0)->Traits().modules == std::vector<std::uint32_t>{offer.options[1]});
        CHECK(!m->PendingTraitChoice(0).Pending());
        nextPlanning(*m);   // the offer does not come back: one slot at (2)
        CHECK(!m->PendingTraitChoice(0).Pending());
    }
    // Phaisa: (4) Vyolith joins after 2 player combats and leaves without (4); (5) at level 9+: the Queen in shop slot 0 for 7 gold.
    {
        auto m = makeMatch(6);
        if (!m) return;
        PlayerState* p = m->PlayersMutable().Get(0);
        field(*m, 0, 9016, 0, 0);
        field(*m, 0, 9021, 1, 0);
        field(*m, 0, 9015, 2, 0);
        const UnitId kryx = field(*m, 0, 9029, 3, 0);
        nextPlanning(*m);
        CHECK(p->Traits().phaisaCombats == 1 && owns(*p, 9041) == nullptr);
        nextPlanning(*m);
        CHECK(p->Traits().phaisaCombats == 2 && owns(*p, 9041) != nullptr && owns(*p, 9041)->location == LocationType::Bench);
        CHECK(p->Shop().Slots()[0] == nullptr || p->Shop().Slots()[0]->id != 9043);   // (4) only: no Queen
        field(*m, 0, 9039, 4, 0);   // Nihila: Phaisa (5)
        CHECK(p->Shop().Slots()[0] != nullptr && p->Shop().Slots()[0]->id == 9043 && p->Shop().Slots()[0]->Price() == kSpecialPrice);
        CHECK(m->TryMoveUnit(0, kryx, LocationType::Bench, 8, 0) == ActionResult::Ok);   // Phaisa (4) on the board: Vyolith stays, no Queen
        CHECK(owns(*p, 9041) != nullptr && (p->Shop().Slots()[0] == nullptr || p->Shop().Slots()[0]->id != 9043));
        CHECK(m->TryMoveUnit(0, owns(*p, 9039)->id, LocationType::Bench, 7, 0) == ActionResult::Ok);   // (3): Vyolith goes
        CHECK(owns(*p, 9041) == nullptr);
    }
    // Najmi (2), Win side: 4 / 5 / 6 ... dust per win in a row; the window opens at 2 in a row; a cash-out spends it all.
    {
        auto m = makeMatch(8);
        if (!m) return;
        PlayerState* p = m->PlayersMutable().Get(0);
        field(*m, 0, 9008, 0, 0);   // Mira
        field(*m, 0, 9024, 1, 0);   // Orion
        CHECK(m->TrySetNajmiSide(0, NajmiSide::Win) == ActionResult::Ok);
        nextPlanning(*m);
        CHECK(p->Traits().starDust == 4 && p->Traits().sideStreak == 1 && !m->PendingTraitChoice(0).Pending());
        nextPlanning(*m);
        CHECK(p->Traits().starDust == 9 && p->Traits().sideStreak == 2);
        TraitChoice cash = m->PendingTraitChoice(0);
        CHECK(cash.kind == TraitChoiceKind::Prototype && cash.trait == 7 && cash.tier == 1 && cash.options == std::vector<std::uint32_t>{0} &&
              cash.bonusGold == 3);
        CHECK(m->TryPickTraitChoice(0, -1) == ActionResult::Ok && !m->PendingTraitChoice(0).Pending());   // not now
        nextPlanning(*m);
        nextPlanning(*m);
        nextPlanning(*m);   // 9 + 6 + 7 + 8 = 30: a Prototype of the Win side
        CHECK(p->Traits().starDust == 30 && p->Traits().sideStreak == 5);
        cash = m->PendingTraitChoice(0);
        CHECK(cash.tier == 3 && cash.options == (std::vector<std::uint32_t>{102, 106, 114}) && cash.bonusGold == 2);
        const int gold = p->Gold();
        CHECK(m->TryPickTraitChoice(0, 1) == ActionResult::Ok);
        CHECK(p->Gold() == gold + 2 && p->Traits().starDust == 0 && p->Traits().sideStreak == 0 && p->Traits().prototypes == std::vector<ItemId>{106});
        CHECK(std::find(p->ItemBag().begin(), p->ItemBag().end(), 106) != p->ItemBag().end() && !m->PendingTraitChoice(0).Pending());
        // A result against the side ends the streak (the dust stays); a switch resets the streak too.
        p->TraitsMutable().starDust = 20;
        p->TraitsMutable().sideStreak = 3;
        CHECK(m->TrySetNajmiSide(0, NajmiSide::Lose) == ActionResult::Ok);
        CHECK(p->Traits().sideStreak == 0 && p->Traits().starDust == 20 && !m->PendingTraitChoice(0).Pending());
        nextPlanning(*m);   // a win on the Lose side
        CHECK(p->Traits().starDust == 20 && p->Traits().sideStreak == 0);
        // The cash-out is a Planning thing: taken in Combat it is refused.
        p->TraitsMutable().sideStreak = 2;
        CHECK(m->TrySetNajmiSide(0, NajmiSide::Win) == ActionResult::Ok);   // (a switch resets: back to 0)
        CHECK(!m->PendingTraitChoice(0).Pending());
    }
    // Lose side: a loss pays 4 + 2 (+1 per earlier loss of the streak); Najmi (4) multiplies by 1.5 (rounded down).
    {
        auto m = makeMatch(9);
        if (!m) return;
        PlayerState* p = m->PlayersMutable().Get(0);
        field(*m, 0, 9008, 0, 0);   // Mira, Orion, Myna, Vega: Najmi (4)
        field(*m, 0, 9024, 1, 0);
        field(*m, 0, 9011, 2, 0);
        field(*m, 0, 9012, 3, 0);
        field(*m, 1, 9039, 2, 3, 3);   // seat 1: three 3-star 5-costs
        field(*m, 1, 9045, 3, 3, 3);
        field(*m, 1, 9036, 4, 3, 3);
        const int health = p->Health();
        nextPlanning(*m);
        CHECK(p->Health() < health);
        CHECK(p->Traits().sideStreak == 1 && p->Traits().starDust >= 9 && (p->Traits().starDust - 9) % 3 == 0);
    }
    // Specials sell for 0; a cash-out snapshot round-trips.
    {
        auto m = makeMatch(10);
        if (!m) return;
        PlayerState* p = m->PlayersMutable().Get(0);
        p->TraitsMutable().sideStreak = 2;
        p->TraitsMutable().starDust = 55;
        p->TraitsMutable().najmiSide = NajmiSide::Lose;
        field(*m, 0, 9008, 0, 0);
        const TraitChoice cash = m->PendingTraitChoice(0);
        CHECK(cash.tier == 4 && cash.options == (std::vector<std::uint32_t>{110, 118, 122}) && cash.bonusGold == 5);
        auto again = MatchManager::Restore(m->Snapshot(), m->Config(), db, std::make_unique<V2CombatSimulator>(*data), &error, catalog.items.get(),
                                           catalog.encounters.get(), nullptr, RestoreOptions{}, catalog.traits.get(), data.get());
        CHECK(again != nullptr && again->StateHash() == m->StateHash() && again->PendingTraitChoice(0) == cash);
        const std::size_t bag = p->ItemBag().size();
        CHECK(m->TryPickTraitChoice(0, 0) == ActionResult::Ok);
        CHECK(p->ItemBag().size() == bag + 2);   // the prototype + a random component
        CHECK(p->AcquireUnit(db.Find(9041)) == ActionResult::Ok);   // (specials never come from the pool)
        const int gold = p->Gold();
        CHECK(m->TrySellUnit(0, owns(*p, 9041)->id) == ActionResult::Ok && p->Gold() == gold);
    }
}

// The v2 engine behind the match (V2Combat.h): the catalog built from data/v2 is the 36 + 5 roster with v2 trait ids, and
// whole bot matches run on the v2 simulator to the end, with valid logs, the same way twice.
void TestV2Match() {
    std::string error;
    auto data = v2::LoadData(std::string(W2F_DATA_DIR) + "/v2", &error);
    CHECK(data != nullptr);
    if (!data) return;
    V2Catalog catalog;
    CHECK(BuildV2Catalog(*data, catalog, &error));
    if (!catalog.champions || !catalog.items) return;
    const ItemDatabase* items = catalog.items.get();
    int pooled = 0, special = 0;
    for (const ChampionDefinition& c : catalog.champions->All()) (c.IsPooled() ? pooled : special) += 1;
    CHECK(pooled == 36 && special == 5);
    CHECK(catalog.traits->All().size() == 17);
    CHECK(catalog.encounters->All().size() == 3);
    const auto play = [&](std::uint64_t seed, std::uint64_t& hash, int& fights) {
        GameConfig cfg;
        cfg.match.planningTicks = 60;
        cfg.match.resolutionTicks = 30;
        auto match = MatchManager::Create(cfg, *catalog.champions, seed, std::make_unique<V2CombatSimulator>(*data), &error, items,
                                          catalog.encounters.get(), nullptr, catalog.traits.get());
        CHECK(match != nullptr);
        if (!match) return;
        struct Logs : IMatchListener {
            std::uint64_t* hash;
            int* fights;
            bool bad = false;
            void OnCombatSimulated(int /*round*/, const CombatOutcome& o) override {
                if (o.log.events.empty()) return;
                *fights += 1;
                *hash = *hash * 1099511628211ull ^ o.log.checksum;
                if (o.log.checksum != o.log.ComputeChecksum()) bad = true;
                for (std::size_t i = 1; i < o.log.events.size(); ++i) bad = bad || o.log.events[i].tick < o.log.events[i - 1].tick;
            }
        } logs;
        logs.hash = &hash;
        logs.fights = &fights;
        match->AddListener(&logs);
        std::vector<AIBotController> bots;
        for (int seat = 0; seat < kMaxPlayers; ++seat) bots.emplace_back(static_cast<PlayerId>(seat), seed, BotProfile{}, catalog.traits.get());
        match->Start();
        for (long tick = 0; !match->IsFinished() && tick < 2'000'000; ++tick) {
            for (AIBotController& bot : bots) bot.Tick(*match);
            match->Tick();
        }
        CHECK(match->IsFinished());
        CHECK(!logs.bad);
        CHECK(match->VerifyPoolIntegrity());
    };
    // The v2 items: the catalog's item database is data/v2/items.json (Roblox ids), and a unit's items reach the fight.
    CHECK(items->Find(25) != nullptr && items->FindCombination(3, 3) == items->Find(25));            // Coregons Sword x2 = Soul's Sword
    CHECK(items->FindCombination(46, 1) != nullptr && items->FindCombination(46, 1)->grantsTraits == std::vector<std::string>{"Helios"});
    CHECK(items->Find(70) != nullptr && items->Find(70)->use == ItemUse::RemoveAllItems);
    CHECK(items->Find(102) != nullptr && items->Find(102)->prototype && items->Find(57)->emblem && items->Find(57)->grantsTraits.empty());
    {
        const auto fight = [&](ItemId item) {
            SharedChampionPool pool(*catalog.champions, PoolConfig{});
            PlayerManager players(2, PlayerConfig{}, ShopConfig{}, pool, 1, nullptr, items);
            for (PlayerId seat : {PlayerId{0}, PlayerId{1}}) {
                PlayerState* p = players.Get(seat);
                CHECK(p->AcquireUnit(catalog.champions->Find(9017), 0, 2) == ActionResult::Ok);   // Bone, 2 stars, on the bench
                const UnitId unit = p->Roster().Units()[0].id;
                CHECK(p->TryMoveUnit(unit, LocationType::Board, 3, 3) == ActionResult::Ok);
                if (seat == 0 && item != 0) CHECK(p->AddItemToBag(item) && p->TryEquipItem(unit, item) == ActionResult::Ok);
            }
            std::vector<Matchup> matchups(1);
            matchups[0].home = 0;
            matchups[0].away = 1;
            CombatContext ctx{1, 99, players, matchups, 30 * 125, catalog.encounters.get(), catalog.champions.get()};
            V2CombatSimulator sim(*data);
            const std::vector<CombatOutcome> out = sim.Simulate(ctx);
            CHECK(out.size() == 1 && !out[0].log.events.empty());
            if (!out.empty() && out[0].winner != CombatWinner::Draw) {   // one Bone killed the other: the winner's roster unit has the kill
                const PlayerState* winner = players.Get(out[0].winner == CombatWinner::Home ? 0 : 1);
                CHECK(out[0].kills.size() == 1 && out[0].kills[0].second == 1 && winner->Roster().Find(out[0].kills[0].first) != nullptr);
            }
            return out.empty() ? 0ull : out[0].log.checksum;
        };
        const std::uint64_t bare = fight(0), armed = fight(25);
        CHECK(bare != 0 && armed != 0 && bare != armed);   // the Soul's Sword changes the fight
        CHECK(armed == fight(25));                         // deterministically
    }

    std::uint64_t a = 14695981039346656037ull, b = a;
    int fightsA = 0, fightsB = 0;
    play(7, a, fightsA);
    play(7, b, fightsB);
    CHECK(fightsA > 50);
    CHECK(a == b && fightsA == fightsB);
}

int main() {
    const std::vector<std::pair<const char*, std::function<void()>>> tests = {
        {"Rng", TestRng},
        {"v2 engine: catalog + whole bot matches", TestV2Match},
        {"v2 origins: Selini, Nature, Hexagon, Phaisa, Najmi", TestV2Origins},
        {"ChampionDatabase", TestDatabase},
        {"Config validation", TestConfigValidation},
        {"SharedChampionPool", TestPool},
        {"PlayerState basics / leveling", TestPlayerBasics},
        {"Income (base/interest/streak)", TestIncome},
        {"Shop reroll / buy / sell", TestShopReroll},
        {"Shop odds by level", TestShopOddsByLevel},
        {"Shop with sold-out tier", TestShopSoldOutTier},
        {"Sell value + elimination", TestSellValueAndElimination},
        {"Roster placement + full roster", TestRosterPlacementAndFullRoster},
        {"Moves and swaps", TestMoves},
        {"Board capacity", TestBoardCapacity},
        {"Merge rules + cascade", TestMergeRules},
        {"Merge through shop (gold + pool + events)", TestMergeThroughShop},
        {"Sell value of merged units", TestSellMergedValue},
        {"Bench full -> board, level cap via shop", TestBenchFullAndBoardCapThroughShop},
        {"Full roster still allows merge purchase", TestRosterFullStillAllowsMergePurchase},
        {"Elimination with merged units", TestEliminationWithMergedUnits},
        {"Unit events + gating through MatchManager", TestUnitEventsThroughMatch},
        {"Match phase flow + gating", TestMatchFlowPhases},
        {"Matchmaking (odd => ghost)", TestMatchups},
        {"Elimination placements", TestEliminationPlacements},
        {"Full match (scripted unit ops): determinism + pool integrity", TestFullMatchDeterminismAndIntegrity},
        {"Hex distance + neighbours", TestHexDistanceAndNeighbors},
        {"Board -> arena mapping", TestBoardToArenaMapping},
        {"Pathfinding", TestPathfinding},
        {"Shop + bench during Combat, board locked", TestShopAndBenchDuringCombat},
        {"Shop lock: a locked shop keeps its offer", TestShopLock},
        {"Bag: combine two components into a finished item", TestCombineBagItems},
        {"Abilities are pure data (+ validation)", TestAbilityDataIsPureData},
        {"JSON parser", TestJsonParser},
        {"Loader: designer-friendly values", TestLoaderReadsDesignerFriendlyValues},
        {"Loader: every mistake names its path", TestLoaderErrors},
        {"Production data matches the designer spec", TestProductionDataMatchesDesignerSpec},
        {"Production data keeps the designer's structure (balance moves numbers only)", TestProductionDataKeepsTheDesignerStructure},
        {"Display text: strict loader, full coverage of the data, no orphans", TestDisplayText},
        {"Hex: straight lines behind a target", TestHexLineDirection},
        {"Trait / new-primitive data + loader errors", TestTraitDataAndLoader},
        {"Cone geometry", TestConeGeometry},
        {"Najmi: win/lose loop (side, streak, cash-out window)", TestNajmiWinLoseLoop},
        {"Items: data + loader errors", TestItemData},
        {"Items: bag / equip / merge / sell", TestItemInventory},
        {"Snapshot: chained restores under random actions", TestSnapshotChainedActionFuzz},
        {"Stages + PvE round designation + config validation", TestStageStructureAndPveRounds},
        {"Player damage formula", TestPlayerDamageFormula},
        {"PvP damage, elimination, pool return", TestPvpDamageAndElimination},
        {"Draws and ghost fights deal no damage", TestDrawsGhostsAndDamageAccounting},
        {"Win / loss streak income", TestStreakIncome},
        {"PvE data: encounters, selection, loader errors", TestEncounterDataAndSelection},
        {"Items: recipes + database rules", TestItemRecipeData},
        {"Items: combining on units, bags, merges", TestItemCombinationOnUnits},
        {"Summons are never sold or owned", TestSummonsAreNotSoldOrOwned},
        {"Loader: triggers, effects, auras, recipes, synergies", TestPhase10Loader},
        {"Opening round (free unit, no shop) + board = level", TestOpeningRoundAndBoardLimit},
        {"AI bot: economy + placement", TestBotEconomyAndPlacement},
        {"AI bot: fields the best units, counts synergies", TestBotFieldsTheBestUnits},
        {"AI bot: interest savings, rerolls, level targets", TestBotEconomyRerollsAndLevels},
        {"AI bot: equips items", TestBotEquipsItems},
        {"AI bot: sells units to make room", TestBotSellsUnits},
        {"Full bench still buys a merge (match API)", TestFullBenchMergeViaMatchApi},
        {"Phase 11 primitives: loader errors + data hash", TestPhase11PrimitiveLoaderErrors},
        {"Items: production data is the whole design doc", TestProductionItemsAreTheWholeDesignDoc},
        {"Mother Nature: data file + loader errors", TestMotherNatureDataFile},
        {"Mother Nature: every kind of gift", TestMotherNatureRewards},
        {"Mother Nature: the phase, the closed shop, timeouts", TestMotherNaturePhaseFlow},
        {"Mother Nature: early end, determinism, pool, tiers", TestMotherNatureEarlyEndAndDeterminism},
        {"Mother Nature: snapshots + bots", TestMotherNatureSnapshotAndBots},
    };
    for (const auto& [name, fn] : tests) {
        std::printf("[ RUN  ] %s\n", name);
        const int before = g_failures;
        fn();
        std::printf("[ %s ] %s\n", g_failures == before ? " OK " : "FAIL", name);
    }
    std::printf("\n%d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
