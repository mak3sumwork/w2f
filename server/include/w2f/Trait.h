#pragma once

// Traits as the match sees them (built from data/v2/traits.json by BuildV2Catalog): ids (the event stream and the UE client name traits
// by id), names, breakpoint counts and Hexagon's modules. What a trait does is the v2 engine's (inside fights: V2Sim) and the origins'
// (between fights: MatchTraits.cpp); both read data/v2 directly.

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "w2f/ChampionDatabase.h"

namespace w2f {

using TraitId = std::uint32_t;

struct TraitBreakpoint {
    int count = 0;  // different champions with the trait needed to reach it
};

// Hexagon's modules: the player installs one per offer (TraitProgress::modules); the v2 engine fires them in every fight.
struct TraitModule {
    std::uint32_t id = 0;   // 1-based index into the trait's modules in data/v2/traits.json
    std::string name;
    int tier = 1;
};

struct TraitDefinition {
    TraitId id = 0;  // non-zero, unique; appears in the event stream
    std::string name;
    std::vector<TraitBreakpoint> breakpoints;  // strictly ascending counts
    std::vector<TraitModule> modules;

    const std::vector<TraitBreakpoint>& Breakpoints() const { return breakpoints; }
    const TraitModule* FindModule(std::uint32_t moduleId) const {
        for (const TraitModule& m : modules) {
            if (m.id == moduleId) return &m;
        }
        return nullptr;
    }
};

class TraitDatabase {
public:
    // Validates ids / names / breakpoints / modules. nullptr and *error on failure.
    static std::unique_ptr<TraitDatabase> Create(std::vector<TraitDefinition> definitions, std::string* error = nullptr);

    TraitDatabase(const TraitDatabase&) = delete;
    TraitDatabase& operator=(const TraitDatabase&) = delete;

    const std::vector<TraitDefinition>& All() const { return definitions_; }  // sorted by id
    const TraitDefinition* FindByName(const std::string& name) const;
    const TraitDefinition* FindById(TraitId id) const;

private:
    explicit TraitDatabase(std::vector<TraitDefinition> definitions) : definitions_(std::move(definitions)) {}
    std::vector<TraitDefinition> definitions_;
};

// Every trait tag a champion lists must be declared in the trait data, so a typo in one file is caught at start-up.
bool ValidateChampionTraits(const ChampionDatabase& champions, const TraitDatabase& traits, std::string* error = nullptr);

class ItemDatabase;
// The same for the traits items (emblems) grant.
bool ValidateItemTraits(const ItemDatabase& items, const TraitDatabase& traits, std::string* error = nullptr);

}  // namespace w2f
