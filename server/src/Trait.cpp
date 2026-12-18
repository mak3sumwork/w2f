#include "w2f/Trait.h"

#include <algorithm>

#include "w2f/Item.h"

namespace w2f {

std::unique_ptr<TraitDatabase> TraitDatabase::Create(std::vector<TraitDefinition> definitions, std::string* error) {
    const auto fail = [error](const std::string& message) -> std::unique_ptr<TraitDatabase> {
        if (error) *error = message;
        return nullptr;
    };
    std::sort(definitions.begin(), definitions.end(), [](const TraitDefinition& a, const TraitDefinition& b) { return a.id < b.id; });
    for (std::size_t i = 0; i < definitions.size(); ++i) {
        const TraitDefinition& trait = definitions[i];
        if (trait.id == 0) return fail("trait '" + trait.name + "' has reserved id 0");
        if (trait.name.empty()) return fail("a trait has an empty name");
        if (i > 0 && definitions[i - 1].id == trait.id) return fail("duplicate trait id for '" + trait.name + "'");
        for (std::size_t j = 0; j < i; ++j) {
            if (definitions[j].name == trait.name) return fail("duplicate trait name '" + trait.name + "'");
        }
        for (std::size_t b = 0; b < trait.breakpoints.size(); ++b) {
            if (trait.breakpoints[b].count < 1 || (b > 0 && trait.breakpoints[b].count <= trait.breakpoints[b - 1].count)) {
                return fail("trait '" + trait.name + "': breakpoint counts must be positive and strictly ascending");
            }
        }
        for (const TraitModule& m : trait.modules) {
            if (m.id == 0 || m.name.empty() || m.tier < 1 || m.tier > 3) return fail("trait '" + trait.name + "': a module needs an id, a name and a tier 1..3");
            for (const TraitModule& other : trait.modules) {
                if (&other != &m && other.id == m.id) return fail("trait '" + trait.name + "': duplicate module id");
            }
        }
    }
    return std::unique_ptr<TraitDatabase>(new TraitDatabase(std::move(definitions)));
}

const TraitDefinition* TraitDatabase::FindByName(const std::string& name) const {
    for (const TraitDefinition& t : definitions_) {
        if (t.name == name) return &t;
    }
    return nullptr;
}

const TraitDefinition* TraitDatabase::FindById(TraitId id) const {
    for (const TraitDefinition& t : definitions_) {
        if (t.id == id) return &t;
    }
    return nullptr;
}

bool ValidateChampionTraits(const ChampionDatabase& champions, const TraitDatabase& traits, std::string* error) {
    for (const ChampionDefinition& champion : champions.All()) {
        for (const std::string& name : champion.traits) {
            if (traits.FindByName(name) == nullptr) {
                if (error) *error = "champion '" + champion.name + "' has trait '" + name + "', which is not defined in the trait data";
                return false;
            }
        }
    }
    return true;
}

bool ValidateItemTraits(const ItemDatabase& items, const TraitDatabase& traits, std::string* error) {
    for (const ItemDefinition& item : items.All()) {
        for (const std::string& name : item.grantsTraits) {
            if (traits.FindByName(name) == nullptr) {
                if (error) *error = "item '" + item.name + "' grants trait '" + name + "', which is not defined in the trait data";
                return false;
            }
        }
    }
    return true;
}

}  // namespace w2f
