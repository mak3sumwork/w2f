#pragma once

// Test / demo fixtures. NOT part of the server library. Real data lives in data/v2 (V2Data.h, BuildV2Catalog); this file only
//   * locates the data files and builds the production catalog once,
//   * adds 25 generic filler champions so the shop has something to sell at every cost, and
//   * gives tests stable handles (ids) for the roster champions.

#include <cstdio>
#include <memory>
#include <string>
#include <vector>

#include "w2f/ChampionDatabase.h"
#include "w2f/MotherNatureLoader.h"
#include "LegacyItems.h"
#include "w2f/Trait.h"
#include "w2f/V2Combat.h"
#include "w2f/V2Data.h"

#ifndef W2F_DATA_DIR
#define W2F_DATA_DIR "data"
#endif
#ifndef W2F_TEST_DATA_DIR
#define W2F_TEST_DATA_DIR "tests/data"
#endif

namespace sample {

using w2f::ChampionDefinition;
using w2f::ChampionRole;

// Ids of roster champions (data/v2/ids.json).
constexpr w2f::ChampionId kChampionAlesk = 9001;
constexpr w2f::ChampionId kChampionLunis = 9009;
constexpr w2f::ChampionId kChampionCyla = 9003;

inline std::string ProductionMotherNaturePath() { return std::string(W2F_DATA_DIR) + "/mother_nature.json"; }
inline std::string ProductionTextPath() { return std::string(W2F_DATA_DIR) + "/text_en.json"; }

inline ChampionDefinition Def(w2f::ChampionId id, const char* name, int cost) {
    ChampionDefinition d;
    d.id = id;
    d.name = name;
    d.cost = cost;
    return d;
}

// Star scaling: x1.0 / x1.8 / x3.24 (integer percent).
inline std::array<int, w2f::kMaxStarLevel> ByStar(int base) {
    return {{base, base * 180 / 100, base * 324 / 100}};
}

// The production catalog (data/v2), built once.
inline const w2f::V2Catalog& V2() {
    static const w2f::V2Catalog catalog = [] {
        w2f::V2Catalog c;
        std::string error;
        static std::unique_ptr<w2f::v2::Data> data = w2f::v2::LoadData(std::string(W2F_DATA_DIR) + "/v2", &error);
        if (!data || !w2f::BuildV2Catalog(*data, c, &error)) std::printf("sample::V2 failed: %s\n", error.c_str());
        return c;
    }();
    return catalog;
}

// The production champions (data/v2), as a database the caller owns.
inline std::unique_ptr<w2f::ChampionDatabase> ProductionChampions() {
    if (!V2().champions) return nullptr;
    return w2f::ChampionDatabase::Create(V2().champions->All());
}

// The production traits (data/v2), as a database the caller owns.
inline std::unique_ptr<w2f::TraitDatabase> LoadProductionTraits() {
    if (!V2().traits) return nullptr;
    return w2f::TraitDatabase::Create(V2().traits->All());
}

// 25 generic champions (5 per cost tier, ids cost*100+n) + the production roster (data/v2).
// Per generic tier: two tanks, two melee damage dealers, one ranged.
inline std::unique_ptr<w2f::ChampionDatabase> MakeCombatDatabase() {
    std::vector<ChampionDefinition> defs;
    for (int cost = 1; cost <= w2f::kMaxCostTier; ++cost) {
        for (int n = 0; n < 5; ++n) {
            ChampionDefinition d = Def(static_cast<w2f::ChampionId>(cost * 100 + n),
                                       ("T" + std::to_string(cost) + "_" + std::to_string(n)).c_str(), cost);
            if (n < 2) {  // tank
                d.role = ChampionRole::Tank;
                d.stats.maxHp = ByStar(350 + 120 * cost);
                d.stats.armor = ByStar(30 + 6 * cost);
                d.stats.attackDamage = ByStar(28 + 5 * cost);
                d.stats.attackSpeedMilli = 800;
            } else {
                d.role = ChampionRole::Damage;
                d.stats.maxHp = ByStar(220 + 70 * cost);
                d.stats.armor = ByStar(12 + 3 * cost);
                d.stats.attackDamage = ByStar(40 + 12 * cost);
                d.stats.attackSpeedMilli = 900 + 100 * (n - 2);
                d.stats.attackRange = (n == 4) ? 3 : 1;
            }
            defs.push_back(d);
        }
    }
    if (!V2().champions) return nullptr;
    for (const ChampionDefinition& d : V2().champions->All()) defs.push_back(d);
    std::string error;
    auto db = w2f::ChampionDatabase::Create(std::move(defs), &error);
    if (!db) std::printf("MakeCombatDatabase failed: %s\n", error.c_str());
    return db;
}

}  // namespace sample
