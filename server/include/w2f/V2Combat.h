#pragma once

// The v2 engine behind the match's combat seam: builds each matchup's v2 fight from the players' boards and turns the v2 log
// (V2Sim.h) into the CombatEvent stream the UE client replays (Combat.h).
//
// Event mapping (v2 -> CombatEvent; the v2 log is the truth, this is presentation):
//   Spawn (tick 0 for every starting unit, mid-fight for summons / Thralls with kFlagSummon) · Move · Attack (subtype 1 = a miss,
//   kFlagCrit) · Damage (amount = lost + absorbed, flags: kFlagBasic attacks / twin shots, kFlagAbility spells, kFlagDot + kind
//   = the DoT's StatusType, kFlagRedirected tether shares, kFlagTriggered everything else) · Heal · ShieldApplied · Status ->
//   StatusApplied · Dot -> StatusApplied(Burn / Poison / Bleed / Drain, amount = total) · Mana -> ManaChanged · SpellCast (ability
//   = the caster's champion id) · Death · Dash -> Teleport · Swap -> two Teleports · Passive "Interrupted" -> SpellInterrupted ·
//   Overtime. The trait counts -> TraitActivated on tick 0 (trait id from data/v2/traits.json).
//   ShieldEnded and StatusEnded are DERIVED (the v2 log has none): a shield ends when damage used it up or at its expiry tick, a
//   status at its last refresh's end; a death clears everything without events.
//   New types (appended to CombatEventType): UnitOut (subtype V2OutReason), UnitReturn (to), Revive (hpAfter), MaxHpChanged
//   (amount = max HP, hpAfter), AreaEffect (to = centre, size = radius, subtype V2Area), ZoneMarked (to, size, duration = ticks
//   until it lands), TrapPlaced (to, amount = ticks until armed, duration = ticks until it expires), PassiveTriggered (subtype
//   V2Passive, amount = Fickle's roll 0..5), Rally (team, amount = the side's rally count), StatSteal (unit = victim, other =
//   thief, subtype V2Stat, amount), Grow (unit, amount = permanent max Health it earned).
// Unit ids: the roster unit ids (monsters kMonsterUnitBase + n), summons kSummonUnitBase + n in spawn order.
// Items: a unit's v2 item ids ride into the fight. Each side's SideContext (level, Selini path + gold, Hexagon modules) comes from
// the player's TraitProgress (MatchTraits.cpp). CombatOutcome::kills = Death events by killer (roster unit ids), for the origins.

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "w2f/Combat.h"
#include "w2f/Pve.h"
#include "w2f/Trait.h"
#include "w2f/V2Sim.h"

namespace w2f {

constexpr int kSpecialPrice = 7;   // Origins.SPECIAL_COST: what a special unit (the Phaisa Queen) costs in the special shop slot

enum class V2OutReason : std::uint8_t { Banish, Pilot };
enum class V2Area : std::uint8_t { Spell, Burst, Trap, Jet, Pulse, Detonate, Supernova, Invention };
enum class V2Stat : std::uint8_t { AttackDamage, Armor, MagicResist, Mana };
enum class V2Passive : std::uint8_t {
    Other, Bloom, Book, Dive, DuelWon, EchoCast, EchoFaded, Echo, Heartbreak, LastBeat, Leap, Listening, Parry, Pilot, Rescue,
    Revive, Rockets, Saved, Surface, Thrall, Thrown, Unmovable, Unstoppable, Vengeance, Wreck, Fickle
};

// One v2 fight, already set up, converted. `ids[i]` = the UnitId of the fight's unit i + 1 (every starting unit).
struct V2Fight {
    v2::Log log;
    CombatLog combat;
    CombatWinner winner = CombatWinner::Draw;
};
bool RunV2Fight(const v2::Setup& setup, const std::vector<UnitId>& ids, V2Fight& out, std::string* error = nullptr);

// The match layer's view of the v2 data: the shop roster (36 champions + the 5 specials), the traits (ids + breakpoint counts
// only: the match-side origin rules come with A2) and the creep rounds. Champion definitions carry name, cost, traits, role
// (Tank for v2 Tank / Fighter, else Damage) and the plain stats (bots and tooltips read them); no ability data (the v2 engine
// fights). Encounter item drops keep only ids `items` knows (the components 1..8 are the same in both).
struct V2Catalog {
    std::unique_ptr<ItemDatabase> items;   // data/v2/items.json (Roblox ids): recipes, emblem traits, consumable, kinds; effects stay in v2::Data
    std::unique_ptr<ChampionDatabase> champions;
    std::unique_ptr<TraitDatabase> traits;
    std::unique_ptr<EncounterDatabase> encounters;
};
bool BuildV2Catalog(const v2::Data& data, V2Catalog& out, std::string* error = nullptr);

class V2CombatSimulator : public ICombatSimulator {
public:
    explicit V2CombatSimulator(const v2::Data& data) : data_(data) {}
    std::vector<CombatOutcome> Simulate(const CombatContext& context) override;

private:
    const v2::Data& data_;
};

}  // namespace w2f
