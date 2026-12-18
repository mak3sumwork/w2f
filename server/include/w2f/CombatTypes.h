#pragma once

// The small vocabulary the combat event stream (Combat.h) and the catalog share: ids, per-star values, damage and status types, area
// shapes. The numbers appear in the event stream: values are only ever appended. (What was left of the old ability data model,
// Ability.h, deleted 2026-12-18: the v2 engine, V2Sim.h, has its own.)

#include <array>
#include <cstdint>

#include "w2f/Types.h"

namespace w2f {

using AbilityId = std::uint32_t;
constexpr AbilityId kNoAbility = 0;

using StarValue = std::array<int, kMaxStarLevel>;
constexpr StarValue Same(int value) { return {{value, value, value}}; }

enum class DamageType : std::uint8_t { Physical, Magic, True };

// What a status does to its holder. Also identifies the status in the event stream so the
// client can pick the right particle effect / icon.
enum class StatusType : std::uint8_t {
    Stun,          // cannot move, attack or cast
    Burn,          // produced by DotEffect only (damage over time)
    AttackDamage,  // +/- percent of base attack damage
    AttackSpeed,   // +/- percent attack speed
    Armor,         // +/- percent armor
    MagicResist,   // +/- percent magic resist
    MaxHp,         // +/- percent of base max HP (current HP moves by the same amount, like a level-up of health)
    Wound,         // healing received is reduced by this percent (the strongest Wound on a unit applies).
    InflictsWound, // attacker-side marker: damage-over-time effects THIS unit applies also inflict Wound of this %
                   // on their victims for as long as the DoT runs. (How Baira's passive works.)
    DamageAmp,     // +/- percent damage DEALT: every hit this unit deals is multiplied before armor / resist
    Root,          // cannot move (it can still attack and cast)
    Knockup,       // airborne: like Stun, cannot move / attack / cast. (Only the disable is simulated, not the displacement.)
    CcImmunity,    // ignores Stun / Root / Knockup that OTHER units apply while it lasts (its own effects on itself still work)
    DamageTakenRegen,   // heals this % of every hit's damage taken (after armor / reduction, before shields absorb it)
    BonusAttackDamage,  // + FLAT attack damage. Its size is a formula (StatusEffect::value), evaluated when it is applied.
    Tether,        // holder-side: `percent` of every hit the holder takes (after armor / resist) is redirected to the status's
                   // SOURCE unit instead, as true damage. Nothing is redirected once the source is dead.
    Untargetable,  // enemies cannot target this unit at all: no attacks, no spells, no area effects
    AggroDrop,     // enemies' AUTOMATIC targeting skips this unit (they retarget); area effects can still hit it
    BonusArmor,          // the flat family: + / - points, from a `value` formula (or an item)
    BonusMagicResist,
    BonusMaxHp,          // like MaxHp, current HP moves with it
    BonusAbilityDamage,  // adds to the champion's per-star abilityDamage (its "AP") before the ability-power multiplier
    BonusCritChance,     // + percentage points of crit chance
    AbilityCrit,         // the holder's DAMAGE ABILITIES can critically strike (they roll its crit chance, like a basic attack does)
    CritDamage,          // + percentage points added to the holder's crit bonus (a crit deals base + critBonusPercent + this)
    CritDamageTakenReduction,  // % of the crit BONUS the holder does not take (50: a 21% crit bonus becomes 10.5%)
    BonusManaRegen,      // flat family: + thousandths of a mana per second (1000 = +1 mana/s)
    AbilityPower,        // +/- percent of the holder's ability power (multiplies its ability damage stat, like a +30% AP item)
    SpellShield,         // the next enemy ABILITY hit on the holder is blocked completely; the status is used up
    Blind,               // the holder cannot BASIC ATTACK (it can still walk and cast)
    DamageTaken,         // +/- percent damage TAKEN: every hit the holder suffers is multiplied after armor / resist (frenzy: +10)
    BonusMaxMana,        // flat family: + whole mana on the holder's mana bar (a cast needs that much more). Permanent only; no mana bar = no effect
    ExecuteBelow,        // holder-side: the holder dies when its HP is below `percent` of its max HP (checked every tick, shields do not help)
    HpPerSecond,         // every second the holder heals `percent`% of its max HP (negative: takes that much TRUE damage, credited to the
                         // status's source without counting as damage dealt for formulas)
    EmpoweredAttack,     // charges (`percent` = how many) that riders marked `requiresCharge` spend, one per basic attack
    // Typed damage over time: only ever the `visual` of a DoT effect (a viewer picks the VFX / icon from it). They behave exactly like Burn.
    Poison,              // a toxin: green cloud / drip
    Bleed,               // a wound: red drip
    Drain,               // life drain: the source heals from each tick
    // ---- Trait system v2 (September 2026) ----
    ManaCost,            // +/- percent of the holder's ORIGINAL max mana (-10 = the bar is 10% shorter: Helios's Rally). Permanent only; never below 30%
    HealingAmp,          // +/- percent to every heal and shield the holder RECEIVES (Tuned Oscillator)
    Omnivamp,            // the holder heals this % of all damage it deals (after mitigation)
    Awakened,            // a stationary unit (a plant) may walk and attack while it has this ("the forest comes to life")
    Piloting,            // inside Hexa: cannot act and cannot be affected by anything; ends when Hexa dies (the pilot ejects)
    // ---- v2 engine (December 2026): shown by the viewer only, the v2 simulator has its own statuses ----
    Taunt, Reflect, Link, DeathWard, Duel, Marked, Undying,
};
// New values are only ever appended: the numbers appear in the event stream.

// The area a spell covers, for the viewer's VFX (CombatEvent::shape; presentation only).
enum class AreaShape : std::uint8_t {
    None,        // only the caster (a buff, a shield on self)
    Single,      // one unit: the cast target (or the unit a targeting rule picks)
    Circle,      // `size` hexes around the cast target's hex (the event's `to`)
    CircleSelf,  // `size` hexes around the caster
    Line,        // a straight line of `size` hexes behind the cast target, seen from the caster
    Cone,        // a 120-degree cone `size` hexes long from the caster toward the cast target
    Row,         // the caster's team's busiest row (allies)
    All,         // every enemy / every ally on the field
};

}  // namespace w2f
