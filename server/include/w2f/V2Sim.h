#pragma once

// The v2 combat simulator: a 1:1 port of w2f-roblox/src/Shared/Engine/CombatSimulator.luau and its modules (Unit, Statuses,
// Control, Damage, Targeting, Ability, Traits, Items, CombatLog). Same setup + seed = the same log as the Luau engine, event for
// event (tests/v2_parity checks it against logs the Luau engine wrote).
//
// Coordinates are ARENA hexes, 7 x 8, side A on rows 0..3 (front row 3), side B on rows 4..7, as in Hex.h's BoardToArena.
// Unit ids inside a fight are 1..n (side A first, then B, then summons in spawn order).

#include <cstdint>
#include <string>
#include <utility>
#include <vector>

#include "w2f/V2Data.h"

namespace w2f::v2 {

struct Placement {
    std::int64_t champion = 0;
    int star = 1;
    int x = 0, y = 0;
    std::int64_t unit = 0;        // the owner's roster unit id (0 = none: monsters, tests)
    std::vector<int> items;
    Num bonusHealth = 0;          // permanent max Health the roster unit earned (Kryx's executes)
};

// What the match tells the fight about a side.
struct SideContext {
    int level = 1;
    std::string seliniPath;       // "", "Enlightenment" or "Prosperity"
    Num seliniGold = 0;
    std::vector<std::string> modules;   // Hexagon module ids installed
    bool hasTeamMods = false;
    Mods teamMods;                // signed combat contracts: every unit of the side
};

struct Setup {
    std::vector<Placement> boardA, boardB;
    std::uint64_t seed = 0;
    const Data* data = nullptr;
    bool traits = true;           // false = no synergies
    bool hasSide[2] = {false, false};
    SideContext sides[2];
};

enum class EventType : std::uint8_t {
    Move, Attack, Damage, Heal, Shield, Status, Dot, Mana, SpellCast, Death, Rally, Dash, Revive, Area, Passive, Steal, Swap,
    Trap, Grow, Spawn, Out, Return, MaxHp, Zone, Overtime, End
};

struct UnitInfo {
    int id = 0;
    char side = 'A';
    std::int64_t champion = 0;
    std::string name;
    int star = 1;
    int x = 0, y = 0;
    Num hp = 0, maxHp = 0, mana = 0, manaMax = 0, range = 0;
    Num manaRegen = 0;            // mana per second (not in the canonical dump)
    std::int64_t unit = 0;        // 0 = none
    bool hasItems = false;
    std::vector<int> items;
};

// One log event. Which fields mean something depends on the type (see CombatLog.luau); `Dump()` writes exactly the fields the
// Luau event has, in its canonical sorted-key text.
struct Event {
    EventType t = EventType::Move;
    int tick = 0;
    int unit = 0, target = 0, source = 0, other = 0, killer = 0;
    int fromX = 0, fromY = 0, toX = 0, toY = 0, x = 0, y = 0, otherX = 0, otherY = 0;
    Num amount = 0, absorbed = 0, hp = 0, maxHp = 0, mana = 0, total = 0;
    Num duration = 0, expires = 0, arm = 0, lands = 0, radius = 0, count = 0;
    int windup = 0, flight = 0, castTicks = 0;
    bool miss = false, crit = false;
    DamageType damageType = DamageType::Physical;
    std::string name;             // Damage: cause. Status: status. Dot: visual. SpellCast: ability. Steal / Grow: stat. Out: reason.
                                  // Area / Passive: name. Rally / End: side / winner.
    std::string reason;           // End
    std::vector<int> targets;     // SpellCast
    UnitInfo info;                // Spawn

    std::string Dump() const;
};

struct TraitCount {
    std::string name;
    int count = 0;
    int tier = 0;
};

struct Log {
    std::uint64_t seed = 0;
    std::vector<UnitInfo> units;
    std::vector<Event> events;
    char winner = 'D';            // 'A', 'B' or 'D' (draw)
    bool limit = false;           // decided at the hard limit (else a wipe)
    int endTick = 0;
    int survivors[2] = {0, 0};
    std::vector<TraitCount> traits[2];
    // Roster units that earned a permanent gain (Grow events, by fight unit id -> UnitInfo.unit).
};

// Bad input (unknown champion / item, a star outside 1..3, a hex outside the arena or taken twice) returns false with *error.
bool Simulate(const Setup& setup, Log& out, std::string* error = nullptr);

// Canonical text of a value list as the Luau parity tool writes it ("{a=1,b=2,}").
std::string DumpUnitInfo(const UnitInfo& u);
std::string DumpTraits(const Log& log);

// Hard limit and overtime (CombatConfig.luau).
constexpr int kOvertimeTick = 900;
constexpr int kHardLimitTick = 3600;

}  // namespace w2f::v2
