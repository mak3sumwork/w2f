#pragma once

// Items: data-driven equipment. An item grants FLAT stats (+15 attack damage, +200 HP, ...) and/or trait tags
// ("Coregons Emblem" makes its holder count as a Coregons for synergies). At the start of a fight each unit's items are
// applied as permanent statuses, so they show up in the event stream exactly like passives do.

#include <array>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "w2f/Ability.h"
#include "w2f/Types.h"

namespace w2f {

// All flat, integer, and applied as-is regardless of star level.
struct ItemStats {
    int maxHp = 0;
    int armor = 0;
    int magicResist = 0;
    int attackDamage = 0;
    int abilityDamage = 0;       // adds to the champion's per-star abilityDamage (its "AP") before the ability-power multiplier
    int attackSpeedPercent = 0;  // +% attack speed (adds up with other attack-speed bonuses)
    int critChance = 0;          // + percentage points
    int startMana = 0;           // + mana at the start of the fight (whole mana, same scale as maxMana)
    int manaRegenMilli = 0;      // + mana per second, in thousandths (1000 = "+1 Mana Regen")

    bool IsEmpty() const {
        return maxHp == 0 && armor == 0 && magicResist == 0 && attackDamage == 0 && abilityDamage == 0 &&
               attackSpeedPercent == 0 && critChance == 0 && startMana == 0 && manaRegenMilli == 0;
    }
};

// What a CONSUMABLE item does when it is "equipped" onto a unit. It never takes an item slot and it is used up.
// One status bonus: "status" + "value" (a flat Bonus* status or a percent status, the same scale as in abilities).
struct ItemGrant {
    StatusType status = StatusType::Stun;
    int value = 0;
};

// Item rules that are not stats, abilities or auras ("mods" in items.json). Every key is implemented once in the
// combat engine and read from here: the engine never checks an item's id. Several items on one unit add up (flags: any).
struct ItemMods {
    bool critImmune = false;              // the holder can't be critically struck
    int critArmorShred = 0;               // the holder's critical strikes remove this much Armor from the target (rest of the fight)
    bool displaceImmune = false;          // enemy knock-ups / pulls / swaps / knock-backs / throws do nothing to the holder
    int displaceArmor = 0;                // ... and each blocked one gives it this much Armor and Magic Resist (permanent)
    int parryEvery = 0;                   // every Nth basic attack against the holder is parried and struck back (0 = off)
    int markOnCritPercent = 0;            // the holder's crits mark the target: other allies deal this % more to it
    int markSeconds = 0;
    int abilityAmpPercent = 0;            // +% damage of the holder's abilities
    int bonusMaxMana = 0;                 // + whole mana on the holder's bar (casters only)
    int sanctuarySeconds = 0;             // the start hex + neighbours shelter allies for this long (0 = off)
    int sanctuaryReducePercent = 0;       // ... they take this % less damage
    int sanctuaryHealPercent = 0;         // ... and heal this % of their max Health every second
    int guardedReducePercent = 0;         // -% damage taken while another ally lives
    int lastStandHealPercent = 0;         // when the holder is the last one standing: heal % of max Health, once
    int lastStandAttackSpeed = 0;         // ... and + this % attack speed for the rest of the fight
    int pulseSeconds = 0;                 // every N s: heal % of max Health and deal it as magic damage to adjacent enemies
    int pulsePercent = 0;
    std::vector<std::vector<ItemGrant>> randomBonus;  // at fight start ONE of these sets is rolled and granted

    bool IsEmpty() const {
        return !critImmune && critArmorShred == 0 && !displaceImmune && parryEvery == 0 && markOnCritPercent == 0 &&
               abilityAmpPercent == 0 && bonusMaxMana == 0 && sanctuarySeconds == 0 && guardedReducePercent == 0 &&
               lastStandHealPercent == 0 && pulseSeconds == 0 && randomBonus.empty();
    }
};

enum class ItemUse : std::uint8_t {
    None,            // an ordinary item
    RemoveAllItems,  // Item Remover: every item on the unit goes back to the owner's item bag
};

struct ItemDefinition {
    ItemId id = 0;  // non-zero, unique
    std::string name;
    ItemUse use = ItemUse::None;   // != None: a consumable (no stats, traits, abilities, auras or recipe; cannot be crafted)
    ItemStats stats;
    std::vector<std::string> grantsTraits;  // trait tags the holder gains (must exist in the trait data)

    // Combination: both non-zero = this item is what two BASE components turn into. A unit holding one component that is given the
    // other (in either order) consumes both and gets this item instead -- see ItemDatabase::FindCombination.
    std::array<ItemId, 2> components{};
    // Triggered effects while the item is carried: each is a hook (OnTakeBasicAttackDamage, OnDealDamage, EveryNthAttack, OnCast ...)
    // or a StartOfCombat passive; Mana triggers are not allowed (an item has no mana bar of its own).
    std::vector<AbilityDefinition> abilities;
    // Standing effects on the units around the holder ("enemies within 2 hexes: magic resist -30%").
    std::vector<AuraDefinition> auras;
    ItemMods mods;
    // v2 items (data/v2/items.json, built by BuildV2Catalog): the v2 engine applies their effects by id, so the match only needs to know
    // they do something and what kind they are.
    bool engineEffects = false;   // has v2 effects (the stats above are copied for the bots and tooltips)
    bool emblem = false;          // a v2 Emblem: a trait emblem, or one with a rule instead (Crown of the Seed, Orb of Echoes)
    bool prototype = false;       // a Najmi prototype: only from the Najmi cash-out, never a random drop
    int extraBoardSlots = 0;      // v2 extraBoardSlot (Crown of the Seed): board slots while it rides on a fielded unit
    bool classCountsTwice = false;   // v2 classCountsTwice (Orb of Echoes): the holder counts twice for its class traits

    bool IsCombined() const { return components[0] != 0 && components[1] != 0; }
    bool IsConsumable() const { return use != ItemUse::None; }
    bool HasEffect() const { return engineEffects || !stats.IsEmpty() || !grantsTraits.empty() || !abilities.empty() || !auras.empty() || !mods.IsEmpty(); }
};

class ItemDatabase {
public:
    // Validates ids / names / stat ranges / trait lists. nullptr and *error on failure.
    static std::unique_ptr<ItemDatabase> Create(std::vector<ItemDefinition> definitions, std::string* error = nullptr);

    ItemDatabase(const ItemDatabase&) = delete;
    ItemDatabase& operator=(const ItemDatabase&) = delete;

    const ItemDefinition* Find(ItemId id) const;
    // What `a` and `b` combine into (either order), or nullptr. Only base components combine; a finished item never does.
    const ItemDefinition* FindCombination(ItemId a, ItemId b) const;
    // Is this item one of the two ingredients of some recipe?
    bool IsComponent(ItemId id) const;
    const std::vector<ItemDefinition>& All() const { return definitions_; }  // sorted by id
    // Hash of everything in the database. A snapshot records it to refuse restoring against different data.
    std::uint64_t ContentHash() const;

private:
    explicit ItemDatabase(std::vector<ItemDefinition> definitions) : definitions_(std::move(definitions)) {}
    std::vector<ItemDefinition> definitions_;
};

}  // namespace w2f
