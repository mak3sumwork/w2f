#pragma once

// Loads Mother Nature's gifts (data/mother_nature.json). Strict: an unknown key is an error, every error names the JSON path and the
// line / column, and nothing is partially loaded. (Everything else the match reads comes from data/v2: V2Data.h, BuildV2Catalog.)

#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "w2f/MotherNature.h"

namespace w2f {

class ItemDatabase;

// { "version": 1, "options": 2, "tiers": [ { "id", "name", "fromStage", "gifts": [ { "id", "name", "type", "weight", ... } ] } ] }
struct MotherNatureFile {
    int options = 2;
    std::vector<MotherNatureTier> tiers;
};
bool ParseMotherNatureJson(std::string_view text, MotherNatureFile& out, std::string* error = nullptr);
// Parse + validate against the item data (`items` may be null: item lists and classes are then not checked).
std::unique_ptr<MotherNatureDatabase> LoadMotherNatureDatabaseFromJson(std::string_view text, const ItemDatabase* items, std::string* error = nullptr);
std::unique_ptr<MotherNatureDatabase> LoadMotherNatureDatabaseFromFile(const std::string& path, const ItemDatabase* items, std::string* error = nullptr);

}  // namespace w2f
