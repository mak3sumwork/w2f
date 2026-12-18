#pragma once

// The item set the rules tests are written against: the pre-v2 data/items.json (ids, names, recipes, stats, emblem traits), frozen in code
// on 2026-12-18 when that file and its loader were deleted. What an item does in a fight is the v2 engine's: these are only for the match
// rules (equip, combine, bag, merges, bots, Mother Nature's item gifts). `effects` marks items that had a special effect.

#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "w2f/Item.h"

namespace sample {

inline std::unique_ptr<w2f::ItemDatabase> LegacyItems() {
    using w2f::ItemUse;
    struct Row {
        w2f::ItemId id;
        const char* name;
        w2f::ItemId a, b;
        ItemUse use;
        bool effects;
        std::vector<std::string> traits;
        std::vector<std::pair<std::string, int>> stats;
    };
    const std::vector<Row> rows = {
        {1, "Omnilium Helmet", 0, 0, ItemUse::None, false, {}, {{"magicResist", 20}}},
        {2, "Selini's Water", 0, 0, ItemUse::None, false, {}, {{"manaRegenMilli", 2000}}},
        {3, "Coregons Sword", 0, 0, ItemUse::None, false, {}, {{"attackDamage", 15}}},
        {4, "Omnilium Vest", 0, 0, ItemUse::None, false, {}, {{"armor", 20}}},
        {5, "Phaisa's Bow", 0, 0, ItemUse::None, false, {}, {{"attackSpeedPercent", 12}}},
        {6, "Phaisa Stick", 0, 0, ItemUse::None, false, {}, {{"abilityDamage", 12}}},
        {7, "Selini's Gloves", 0, 0, ItemUse::None, false, {}, {{"critChance", 15}}},
        {8, "Omnilium Heart", 0, 0, ItemUse::None, false, {}, {{"maxHp", 180}}},
        {9, "Omnilium Seed", 0, 0, ItemUse::None, false, {}, {}},
        {10, "Sayona's Casket", 1, 2, ItemUse::None, true, {}, {{"armor", 13}, {"magicResist", 13}, {"manaRegenMilli", 2000}}},
        {11, "Soldiers' Soul", 1, 3, ItemUse::None, true, {}, {{"attackDamage", 25}}},
        {12, "Guardians Armor", 1, 4, ItemUse::None, true, {}, {{"armor", 40}, {"magicResist", 17}}},
        {13, "Gylachster", 1, 5, ItemUse::None, true, {}, {{"armor", 12}, {"magicResist", 12}}},
        {14, "Mage Shield", 1, 6, ItemUse::None, true, {}, {{"armor", 12}, {"magicResist", 30}, {"abilityDamage", 12}}},
        {15, "Mother's Hands", 1, 8, ItemUse::None, true, {}, {{"maxHp", 250}, {"armor", 12}, {"magicResist", 12}}},
        {16, "Big Helmet", 1, 1, ItemUse::None, true, {}, {{"armor", 30}, {"magicResist", 30}}},
        {17, "Head Shot", 1, 7, ItemUse::None, true, {}, {{"critChance", 25}, {"armor", 12}, {"magicResist", 12}}},
        {18, "Tear Of Mother", 2, 2, ItemUse::None, true, {}, {{"manaRegenMilli", 4000}, {"abilityDamage", 15}, {"attackDamage", 15}}},
        {19, "Unalive Sword", 2, 3, ItemUse::None, true, {}, {{"manaRegenMilli", 1000}, {"attackDamage", 15}, {"abilityDamage", 15}}},
        {20, "Fishtank", 2, 4, ItemUse::None, true, {}, {{"manaRegenMilli", 1000}, {"armor", 35}}},
        {21, "Water Gun", 2, 5, ItemUse::None, true, {}, {{"manaRegenMilli", 2000}, {"attackSpeedPercent", 15}, {"abilityDamage", 30}}},
        {22, "Divine Magic", 2, 6, ItemUse::None, true, {}, {{"manaRegenMilli", 3000}, {"abilityDamage", 30}}},
        {23, "Blue Whale", 2, 8, ItemUse::None, true, {}, {{"maxHp", 250}, {"manaRegenMilli", 2000}}},
        {24, "Soul's Sword", 3, 3, ItemUse::None, true, {}, {{"attackDamage", 45}}},
        {25, "Deadbeat", 3, 4, ItemUse::None, true, {}, {{"armor", 25}, {"attackDamage", 25}}},
        {26, "Gunfire", 3, 5, ItemUse::None, true, {}, {{"attackDamage", 30}, {"attackSpeedPercent", 30}}},
        {27, "Electroblade", 3, 6, ItemUse::None, true, {}, {{"attackDamage", 30}, {"abilityDamage", 30}}},
        {28, "HeartBroke", 3, 8, ItemUse::None, true, {}, {{"attackDamage", 30}, {"maxHp", 250}}},
        {29, "Full Kit", 3, 7, ItemUse::None, true, {}, {{"attackDamage", 35}, {"critChance", 50}}},
        {30, "Twin Snipers", 5, 5, ItemUse::None, true, {}, {{"attackSpeedPercent", 45}}},
        {31, "Phaisa's Magic", 5, 6, ItemUse::None, true, {}, {{"attackSpeedPercent", 30}, {"abilityDamage", 15}}},
        {32, "Betrayed Heart", 5, 8, ItemUse::None, true, {}, {{"attackSpeedPercent", 12}, {"maxHp", 150}, {"abilityDamage", 25}, {"manaRegenMilli", 1000}}},
        {33, "Guardian Destroyer", 5, 7, ItemUse::None, true, {}, {{"critChance", 25}, {"attackDamage", 15}, {"attackSpeedPercent", 20}}},
        {34, "Overcharger", 6, 6, ItemUse::None, true, {}, {{"abilityDamage", 24}}},
        {35, "Omnilium's Book", 6, 8, ItemUse::None, true, {}, {{"maxHp", 150}, {"abilityDamage", 25}}},
        {36, "Resist Puncher", 6, 7, ItemUse::None, true, {}, {{"abilityDamage", 30}, {"critChance", 25}}},
        {37, "Fishscale", 2, 7, ItemUse::None, true, {}, {{"critChance", 25}, {"manaRegenMilli", 3000}}},
        {40, "Coregons Emblem", 9, 3, ItemUse::None, false, {"Coregons"}, {}},
        {41, "Helios Emblem", 9, 1, ItemUse::None, false, {"Helios"}, {}},
        {42, "Najmi Emblem", 9, 2, ItemUse::None, false, {"Najmi"}, {}},
        {43, "Selini Emblem", 9, 4, ItemUse::None, false, {"Selini"}, {}},
        {44, "Phaisa Emblem", 9, 5, ItemUse::None, false, {"Phaisa"}, {}},
        {45, "Hexagon Emblem", 9, 6, ItemUse::None, false, {"Hexagon"}, {}},
        {46, "Assassin Emblem", 9, 7, ItemUse::None, false, {"Assassin"}, {}},
        {47, "Protector Emblem", 9, 8, ItemUse::None, false, {"Protector"}, {}},
        {48, "Nature Emblem", 9, 9, ItemUse::None, false, {"Nature"}, {}},
        {50, "Item Remover", 0, 0, ItemUse::RemoveAllItems, false, {}, {}},
        {51, "Omnilium Orb", 0, 0, ItemUse::None, false, {}, {}},
        {52, "Bastion Emblem", 51, 4, ItemUse::None, false, {"Bastion"}, {}},
        {53, "Bruiser Emblem", 51, 8, ItemUse::None, false, {"Bruiser"}, {}},
        {54, "Sorcerer Emblem", 51, 6, ItemUse::None, false, {"Sorcerer"}, {}},
        {55, "Marksman Emblem", 51, 5, ItemUse::None, false, {"Marksman"}, {}},
        {56, "Mystic Emblem", 51, 2, ItemUse::None, false, {"Mystic"}, {}},
        {57, "Duelist Emblem", 51, 3, ItemUse::None, false, {"Duelist"}, {}},
        {58, "Gunslinger Emblem", 51, 7, ItemUse::None, false, {"Gunslinger"}, {}},
        {60, "Ironroot Plate", 4, 4, ItemUse::None, true, {}, {{"armor", 40}}},
        {61, "Riposte Guard", 4, 5, ItemUse::None, true, {}, {{"armor", 20}, {"attackSpeedPercent", 12}}},
        {62, "Sanctuary Stone", 4, 6, ItemUse::None, true, {}, {{"armor", 20}, {"abilityDamage", 12}}},
        {63, "Shatterguard", 4, 7, ItemUse::None, true, {}, {{"armor", 20}, {"critChance", 15}}},
        {64, "Final Rampart", 4, 8, ItemUse::None, true, {}, {{"armor", 20}, {"maxHp", 180}}},
        {65, "Hunter's Grip", 7, 7, ItemUse::None, true, {}, {{"critChance", 30}}},
        {66, "Fickle Heart", 7, 8, ItemUse::None, true, {}, {{"critChance", 15}, {"maxHp", 180}}},
        {67, "Pulsing Heart", 8, 8, ItemUse::None, true, {}, {{"maxHp", 360}}},
    };
    std::vector<w2f::ItemDefinition> defs;
    for (const Row& r : rows) {
        w2f::ItemDefinition d;
        d.id = r.id;
        d.name = r.name;
        d.components = {r.a, r.b};
        d.use = r.use;
        d.engineEffects = r.effects;
        d.grantsTraits = r.traits;
        for (const auto& [key, value] : r.stats) {
            w2f::ItemStats& s = d.stats;
            int* field = key == "maxHp" ? &s.maxHp : key == "armor" ? &s.armor : key == "magicResist" ? &s.magicResist
                       : key == "attackDamage" ? &s.attackDamage : key == "abilityDamage" ? &s.abilityDamage
                       : key == "attackSpeedPercent" ? &s.attackSpeedPercent : key == "critChance" ? &s.critChance : &s.manaRegenMilli;
            *field = value;
        }
        defs.push_back(std::move(d));
    }
    std::string error;
    auto db = w2f::ItemDatabase::Create(std::move(defs), &error);
    if (!db) std::printf("LegacyItems failed: %s\n", error.c_str());
    return db;
}

}  // namespace sample
