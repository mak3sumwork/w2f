#pragma once

// Rules data of the v2 combat engine: a 1:1 port of the Roblox build's engine (w2f-roblox/src/Shared/Engine, the CURRENT game
// design, decided by the user 2026-12-17). Data comes from server/data/v2/*.json, written by tools/port_v2.py from the Roblox
// data_src (seconds already converted to ticks). Everything a trait, item or passive does is a Mods key (V2ModKeys.h) that
// the simulator implements once; every ability is a list of generic effect primitives.
//
// Numbers: `Num` (64-bit) everywhere, because the Luau engine computed in doubles (exact integers up to 2^53) and its `//`
// floors; FloorDiv / PercentOf / MulDiv below reproduce that exactly, negative values included.

#include <array>
#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "w2f/V2ModKeys.h"

namespace w2f::v2 {

using Num = long long;

constexpr int kTicksPerSecond = 30;

// Luau `a // b` (floor division) and `a % b` (floor modulo).
constexpr Num FloorDiv(Num a, Num b) {
    const Num q = a / b;
    return (a % b != 0 && ((a < 0) != (b < 0))) ? q - 1 : q;
}
constexpr Num FloorMod(Num a, Num b) { return a - FloorDiv(a, b) * b; }
constexpr Num PercentOf(Num x, Num p) { return FloorDiv(x * p, 100); }
constexpr Num MulDiv(Num a, Num b, Num c) { return FloorDiv(a * b, c); }

// A value that may differ per star: [1-star, 2-star, 3-star] (a plain number is the same three times).
using Value = std::array<Num, 3>;
inline Num AtStar(const Value& v, int star) { return v[static_cast<std::size_t>(star - 1)]; }

enum class DamageType : std::uint8_t { Physical, Magic, True };
const char* DamageTypeName(DamageType t);

enum class Role : std::uint8_t { None, Tank, Fighter, Assassin, Marksman, Caster, Support };
const char* RoleName(Role r);

#define W2F_V2_TARGETS(X)                                                                                                  \
    X(Self) X(CurrentTarget) X(LowestHpEnemy) X(HighestHpEnemy) X(AllEnemies) X(AllAllies) X(LowestHpAllies)                 \
    X(AdjacentEnemies) X(NearestEnemies) X(EnemiesWithin) X(AroundTarget) X(DensestEnemyArea) X(PierceLine) X(Cone)          \
    X(TopDamageAlly) X(TopDamageEnemy) X(FarthestEnemy) X(TargetAndNearest) X(RandomEnemy) X(StrongestEnemies) X(Previous)    \
    X(RowAllies) X(ZoneEnemies) X(ZoneAllies) X(BestLine) X(DensestEnemyAreas)
enum class TargetKind : std::uint8_t {
#define W2F_X(n) n,
    W2F_V2_TARGETS(W2F_X)
#undef W2F_X
};

#define W2F_V2_EFFECTS(X)                                                                                                  \
    X(Damage) X(Shield) X(Heal) X(Status) X(DoT) X(Dash) X(Blink) X(Steal) X(Swap) X(ManaSteal) X(Duel) X(Trap) X(Execute)     \
    X(Summon) X(Banish) X(Throw) X(Echo) X(Delayed) X(Knockback)
enum class EffectType : std::uint8_t {
#define W2F_X(n) n,
    W2F_V2_EFFECTS(W2F_X)
#undef W2F_X
};

#define W2F_V2_STATUSES(X)                                                                                                 \
    X(Stun) X(Root) X(Blind) X(Wound) X(AttackSpeed) X(AttackDamage) X(Armor) X(MagicResist) X(ArmorPercent)                   \
    X(MagicResistPercent) X(Tether) X(Untargetable) X(Taunt) X(Reflect) X(Link) X(DeathWard) X(Duel) X(HealthPercent)          \
    X(DamageHeal) X(CcImmune) X(Marked) X(Undying) X(AbilityPower)
enum class StatusKind : std::uint8_t {
#define W2F_X(n) n,
    W2F_V2_STATUSES(W2F_X)
#undef W2F_X
};
const char* StatusName(StatusKind s);

// ---- Mods -------------------------------------------------------------------------------------------------------------

enum class ModRule : std::uint8_t { Sum, Max, Any };
enum class Mod : std::uint16_t {
#define W2F_X(name, rule) name,
    W2F_V2_MODS(W2F_X)
#undef W2F_X
    Count
};
constexpr std::size_t kModCount = static_cast<std::size_t>(Mod::Count);
const char* ModName(Mod m);
ModRule ModRuleOf(Mod m);
bool ModFromName(const std::string& name, Mod& out);

// A unit's modifiers. A key that was never set reads 0 ("any" keys: 1 = true). Merge rules as in Mods.luau.
struct Mods {
    std::array<Num, kModCount> v{};
    std::array<bool, kModCount> set{};

    Num Get(Mod m) const { return v[static_cast<std::size_t>(m)]; }
    bool Has(Mod m) const { return v[static_cast<std::size_t>(m)] != 0; }
    void Put(Mod m, Num value);       // one key, merged by its rule
    void Add(const Mods& from);       // Mods.Add
    bool Empty() const;
};

// A passive or tier table as written: each key with a per-star value (Mods.AtStar picks the star).
struct ModList {
    std::vector<std::pair<Mod, Value>> entries;
    Mods AtStar(int star) const;
    Mods Flat() const { return AtStar(1); }
    bool Empty() const { return entries.empty(); }
};

// ---- Abilities --------------------------------------------------------------------------------------------------------

struct TargetSpec {
    TargetKind kind = TargetKind::Self;
    bool hasCount = false;
    int count = 0;
    bool hasRadius = false;
    int radius = 0;
    int RadiusOr(int fallback) const { return hasRadius ? radius : fallback; }
};

struct SummonDef {
    std::string name;
    Value hp{};
    Value ad{};
    Num armor = 0, mr = 0, attackSpeed = 0, range = 1;
};

// Every field of every effect type (Types.luau `Effect`); `has*` = the field was written (where absence means something).
struct Effect {
    EffectType type = EffectType::Damage;
    TargetSpec target;
    bool hasDamageType = false;
    DamageType damageType = DamageType::Physical;
    bool hasAmount = false;
    Value amount{};
    Value duration{};
    bool hasStatus = false;
    StatusKind status = StatusKind::Stun;
    bool hasVisual = false;
    std::string visual;
    bool onKill = false;
    bool hasGrowth = false;
    Num growth = 0;
    Num waves = 1;
    bool hasWaveInterval = false;
    Num waveInterval = 1;
    Num waveBonus = 0;
    bool hasHealthPercent = false;
    Value healthPercent{};
    bool hasBurst = false;
    Value burstDamage{};
    Num burstRadius = 1;
    DamageType burstType = DamageType::Magic;
    bool hasOverheal = false;
    Num overhealShield = 0;
    bool hasAttacks = false;
    Num attacks = 0;
    bool hasStepDamage = false;
    Num stepDamage = 0;
    Num stepDuration = 0;
    bool hasMaxDuration = false;
    Num maxDuration = 0;
    bool hasDurationPercent = false;
    Num durationPercent = 0;
    bool jumps = false;
    std::vector<std::string> stats;
    Num armorPen = 0;
    bool hasPenalty = false;
    Num penalty = 0;
    Num winHealPercent = 0;
    Value winAttackDamage{};
    Num delay = 0;
    Num linger = 0;
    bool hasGrowHealth = false;
    Num growHealth = 0;
    bool hasFalloff = false;
    Num falloff = 0;
    Num healPercent = 0;
    bool hasConvert = false;
    Value convertPercent{};
    std::vector<Num> counts;
    bool hasSummon = false;
    SummonDef summon;
    bool hasExecuteBelow = false;
    Value executeBelow{};
    std::vector<std::string> traits;
    bool canCrit = false;
    Num allyStrike = 0;
    bool hasAllyStrikePercent = false;
    Num allyStrikePercent = 100;
    std::vector<Effect> effects;
    std::vector<Effect> fallback;
    Num strength = 100;
    bool hasRange = false;
    Num range = 1;
    bool knockUp = false;
};

struct Phase {
    std::string name;
    std::vector<Effect> effects;
};

struct Ability {
    std::string name;
    Num castTicks = 15;
    std::vector<Effect> effects;
    Num recastOnKill = 0;
    bool channel = false;
    bool interruptible = false;
    std::vector<Phase> cycle;
};

// Hexa's pilot seat: classes[trait][bonus name] = per pilot star.
struct PilotDef {
    Num healthPercent = 0;
    std::map<std::string, std::map<std::string, Value>> classes;
    Num wreckStun = 0;
};

enum class Special : std::uint8_t { None, Plant, Reward };

struct ChampionDef {
    std::int64_t id = 0;
    std::string name;
    Num cost = 0;
    Role role = Role::None;
    std::vector<std::string> traits;
    Value hp{};
    Value ad{};
    Num armor = 0, mr = 0;
    Num attackSpeed = 0;   // hundredths of an attack per second
    Num range = 1;
    Num manaStart = 0, manaMax = 0;
    std::shared_ptr<const Ability> ability;   // null = never casts
    ModList passive;
    bool hasPilot = false;
    PilotDef pilot;
    Special special = Special::None;
    int slots = 1;
    bool monster = false;
};

// ---- Traits and items -------------------------------------------------------------------------------------------------

struct TraitTier {
    ModList members, team, others;
    std::map<Role, ModList> roles;
};

struct ModuleDef {
    std::string id;
    std::string name;
    Num amount = 0;
    bool hasCount = false;
    Num count = 0;
    bool hasDuration = false;
    Num duration = 0;
};

enum class TraitKind : std::uint8_t { Origin, Class };

struct TraitDef {
    std::uint32_t id = 0;   // the CombatEvent / UE trait id (0 = none given)
    std::string name;
    TraitKind kind = TraitKind::Origin;
    std::vector<int> breakpoints;
    std::vector<std::string> members;
    std::vector<TraitTier> tiers;
    bool unique = false;
    std::vector<ModuleDef> modules;
};

enum class ItemKind : std::uint8_t { Component, Catalyst, Item, Emblem, Prototype, Consumable };

struct ItemDef {
    int id = 0;
    std::string name;
    bool component = false;
    std::vector<int> components;
    Mods stats;          // the eight stats, only the ones above 0
    ModList effects;
    ItemKind kind = ItemKind::Item;
    std::string trait;   // emblems
    int tier = 0;        // prototypes
    std::string side;    // Najmi prototypes: "Win" or "Lose", the side whose cash-out gives it
    Mods AsMods() const; // Items.Mods: stats, then effects
};

// ---- PvE ---------------------------------------------------------------------------------------------------------------

struct DropLine {
    enum class Type : std::uint8_t { Gold, Champion, Item } type = Type::Gold;
    int weight = 0, count = 1, minGold = 0, maxGold = 0;
    std::vector<int> costs;
    std::vector<int> items;
};
struct MonsterPlacement {
    std::int64_t monster = 0;
    int star = 1, x = 0, y = 0;
};
struct Encounter {
    int id = 0;
    std::string name;
    int stage = 0, round = 0;
    std::vector<MonsterPlacement> units;
    bool hasDrops = false;
    std::vector<DropLine> drops;
    std::vector<DropLine> guaranteedDrops;
};

// Everything the v2 engine and match read. Champions are keyed by their C++ id (data/v2/ids.json maps the Roblox ids).
struct Data {
    std::map<std::int64_t, ChampionDef> champions;   // shop champions, specials and monsters: whatever a fight may meet
    std::vector<std::int64_t> championIds;           // shop champions only, ascending
    std::vector<std::int64_t> specialIds;
    std::vector<std::int64_t> monsterIds;
    std::map<std::string, TraitDef> traits;
    std::vector<std::string> traitNames;             // file order
    std::map<int, ItemDef> items;
    std::vector<std::string> itemStatNames;
    std::vector<Encounter> encounters;
    std::vector<DropLine> defaultDrops;
    std::map<int, std::int64_t> robloxIds;           // Roblox champion id -> C++ id

    const ChampionDef* Champion(std::int64_t id) const;
    const ItemDef* Item(int id) const;
    const TraitDef* Trait(const std::string& name) const;
};

// Loads data/v2/{champions,traits,items,pve,ids}.json from `dir`. Returns null and sets *error (file + path) on bad data.
std::unique_ptr<Data> LoadData(const std::string& dir, std::string* error);

}  // namespace w2f::v2
