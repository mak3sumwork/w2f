#include "w2f/MotherNatureLoader.h"

#include <fstream>
#include <sstream>

#include "w2f/Item.h"
#include "w2f/Json.h"

namespace w2f {

namespace {

using json::Value;

template <typename E>
struct EnumName {
    const char* name;
    E value;
};

constexpr EnumName<GiftType> kGiftTypes[] = {{"Gold", GiftType::Gold}, {"Xp", GiftType::Xp}, {"Heal", GiftType::Heal}, {"Item", GiftType::Item}, {"Unit", GiftType::Unit}};
constexpr EnumName<ItemClass> kItemClasses[] = {{"Any", ItemClass::Any}, {"Component", ItemClass::Component}, {"Legendary", ItemClass::Legendary}, {"Emblem", ItemClass::Emblem}};

// A strict reader: an unknown key is an error, and every error names the JSON path and the line / column.
class Loader {
public:
    bool ReadGift(const Value& v, const std::string& path, GiftDefinition& out) {
        Obj o;
        if (!Open(v, path, o)) return false;
        const Value* id = nullptr;
        const Value* name = nullptr;
        const Value* type = nullptr;
        if (!Require(o, "id", id) || !Require(o, "name", name) || !Require(o, "type", type)) return false;
        const Value* weight = Take(o, "weight");
        const Value* amount = Take(o, "amount");
        const Value* itemClass = Take(o, "itemClass");
        const Value* items = Take(o, "items");
        const Value* costs = Take(o, "costs");
        const Value* costsByStage = Take(o, "costsByStage");
        if (!RejectUnknown(o)) return false;
        int idValue = 0;
        if (!ReadInt(*id, path + ".id", 1, 2'000'000'000, idValue)) return false;
        out.id = static_cast<std::uint32_t>(idValue);
        if (!ReadString(*name, path + ".name", out.name) || !ReadEnum(*type, path + ".type", kGiftTypes, out.type)) return false;
        if (weight && !ReadInt(*weight, path + ".weight", 1, 1'000'000, out.weight)) return false;
        if (amount && !ReadInt(*amount, path + ".amount", 1, 1'000'000, out.amount)) return false;
        if (out.type == GiftType::Gold || out.type == GiftType::Xp || out.type == GiftType::Heal) {
            if (!amount) return Missing(o, "amount");
        } else if (amount) {
            return Fail(path + ".amount", *amount, "\"amount\" only applies to Gold, Xp and Heal gifts");
        }
        if (itemClass) {
            if (out.type != GiftType::Item) return Fail(path + ".itemClass", *itemClass, "\"itemClass\" only applies to Item gifts");
            if (!ReadEnum(*itemClass, path + ".itemClass", kItemClasses, out.itemClass)) return false;
        }
        if (items) {
            if (out.type != GiftType::Item) return Fail(path + ".items", *items, "\"items\" only applies to Item gifts");
            if (itemClass) return Fail(path + ".items", *items, "give either \"items\" (an explicit list) or \"itemClass\", not both");
            if (!items->IsArray()) return Fail(path + ".items", *items, std::string("expected an array of item ids, found ") + Value::TypeName(items->type()));
            for (std::size_t i = 0; i < items->Items().size(); ++i) {
                int item = 0;
                if (!ReadInt(items->Items()[i], path + ".items[" + std::to_string(i) + "]", 1, 2'000'000'000, item)) return false;
                out.items.push_back(static_cast<ItemId>(item));
            }
        }
        if (out.type == GiftType::Item && !itemClass && !items) return Fail(path, v, "an Item gift needs \"itemClass\" (Any, Component, Legendary, Emblem) or an explicit \"items\" list");
        if (costs) {
            if (out.type != GiftType::Unit) return Fail(path + ".costs", *costs, "\"costs\" only applies to Unit gifts");
            if (!costs->IsArray()) return Fail(path + ".costs", *costs, std::string("expected an array of cost tiers, found ") + Value::TypeName(costs->type()));
            for (std::size_t i = 0; i < costs->Items().size(); ++i) {
                int cost = 0;
                if (!ReadInt(costs->Items()[i], path + ".costs[" + std::to_string(i) + "]", 1, kMaxCostTier, cost)) return false;
                out.costs.push_back(cost);
            }
        }
        if (costsByStage) {   // "costsByStage": [ { "fromStage": 1, "costs": [1, 2] }, { "fromStage": 3, "costs": [3, 4] } ]
            if (out.type != GiftType::Unit) return Fail(path + ".costsByStage", *costsByStage, "\"costsByStage\" only applies to Unit gifts");
            if (costs) return Fail(path + ".costsByStage", *costsByStage, "give either \"costs\" or \"costsByStage\", not both");
            if (!costsByStage->IsArray()) return Fail(path + ".costsByStage", *costsByStage, std::string("expected an array, found ") + Value::TypeName(costsByStage->type()));
            for (std::size_t i = 0; i < costsByStage->Items().size(); ++i) {
                const std::string entryPath = path + ".costsByStage[" + std::to_string(i) + "]";
                Obj e;
                if (!Open(costsByStage->Items()[i], entryPath, e)) return false;
                const Value* from = nullptr;
                const Value* list = nullptr;
                if (!Require(e, "fromStage", from) || !Require(e, "costs", list) || !RejectUnknown(e)) return false;
                StageCosts entry;
                if (!ReadInt(*from, entryPath + ".fromStage", 1, 1000, entry.fromStage)) return false;
                if (!list->IsArray()) return Fail(entryPath + ".costs", *list, std::string("expected an array of cost tiers, found ") + Value::TypeName(list->type()));
                for (std::size_t k = 0; k < list->Items().size(); ++k) {
                    int cost = 0;
                    if (!ReadInt(list->Items()[k], entryPath + ".costs[" + std::to_string(k) + "]", 1, kMaxCostTier, cost)) return false;
                    entry.costs.push_back(cost);
                }
                out.costsByStage.push_back(std::move(entry));
            }
        } else if (out.type == GiftType::Unit && !costs) {
            return Missing(o, "costs");
        }
        return true;
    }

    bool RunMotherNature(std::string_view text, MotherNatureFile& out, std::string* error) {
        Value root;
        std::string parseError;
        if (!json::Parse(text, root, &parseError)) return Finish(false, parseError, error);
        Obj top;
        if (!Open(root, "$", top)) return Finish(false, "", error);
        const Value* version = Take(top, "version");
        const Value* options = Take(top, "options");
        const Value* tiers = Take(top, "tiers");
        if (version == nullptr) { Missing(top, "version"); return Finish(false, "", error); }
        long long v = 0;
        if (!version->ToInt(v) || v != 1) { Fail("$.version", *version, "unsupported format version (this loader reads version 1)"); return Finish(false, "", error); }
        if (tiers == nullptr) { Missing(top, "tiers"); return Finish(false, "", error); }
        if (!RejectUnknown(top)) return Finish(false, "", error);
        if (!tiers->IsArray()) { Fail("$.tiers", *tiers, std::string("expected an array, found ") + Value::TypeName(tiers->type())); return Finish(false, "", error); }
        MotherNatureFile parsed;
        if (options && !ReadInt(*options, "$.options", 1, 4, parsed.options)) return Finish(false, "", error);
        for (std::size_t i = 0; i < tiers->Items().size(); ++i) {
            const std::string path = "tiers[" + std::to_string(i) + "]";
            Obj t;
            if (!Open(tiers->Items()[i], path, t)) return Finish(false, "", error);
            const Value* id = nullptr;
            const Value* name = nullptr;
            const Value* gifts = nullptr;
            if (!Require(t, "id", id) || !Require(t, "name", name) || !Require(t, "gifts", gifts)) return Finish(false, "", error);
            const Value* fromStage = Take(t, "fromStage");
            if (!RejectUnknown(t)) return Finish(false, "", error);
            MotherNatureTier tier;
            if (!ReadInt(*id, path + ".id", 1, 1'000'000, tier.id) || !ReadString(*name, path + ".name", tier.name)) return Finish(false, "", error);
            if (fromStage && !ReadInt(*fromStage, path + ".fromStage", 1, 1000, tier.fromStage)) return Finish(false, "", error);
            if (!gifts->IsArray()) { Fail(path + ".gifts", *gifts, std::string("expected an array, found ") + Value::TypeName(gifts->type())); return Finish(false, "", error); }
            for (std::size_t g = 0; g < gifts->Items().size(); ++g) {
                GiftDefinition gift;
                if (!ReadGift(gifts->Items()[g], path + ".gifts[" + std::to_string(g) + "]", gift)) return Finish(false, "", error);
                tier.gifts.push_back(std::move(gift));
            }
            parsed.tiers.push_back(std::move(tier));
        }
        out = std::move(parsed);
        return Finish(true, "", error);
    }

    struct Obj {
        const Value* value = nullptr;
        std::string path;
        std::vector<std::string> known;
    };

    bool Finish(bool ok, const std::string& message, std::string* error) {
        if (!ok && error) *error = message.empty() ? error_ : message;
        return ok;
    }

    // ---- errors ----
    bool Fail(const std::string& path, const Value& at, const std::string& message) {
        if (error_.empty()) {
            error_ = path + " (line " + std::to_string(at.line()) + ", column " + std::to_string(at.column()) + "): " + message;
        }
        return false;
    }
    bool Missing(const Obj& o, const std::string& key) {
        return Fail(o.path, *o.value, "missing required key \"" + key + "\"");
    }

    // ---- objects ----
    bool Open(const Value& v, const std::string& path, Obj& out) {
        if (!v.IsObject()) return Fail(path, v, std::string("expected an object, found ") + Value::TypeName(v.type()));
        out.value = &v;
        out.path = path;
        out.known.clear();
        return true;
    }
    const Value* Take(Obj& o, const std::string& key) {
        o.known.push_back(key);
        return o.value->Find(key);
    }
    bool RejectUnknown(const Obj& o) {
        for (std::size_t i = 0; i < o.value->MemberCount(); ++i) {
            const std::string& key = o.value->MemberKey(i);
            bool known = false;
            for (const std::string& k : o.known) known = known || k == key;
            if (!known) {
                std::string allowed;
                for (const std::string& k : o.known) allowed += (allowed.empty() ? "" : ", ") + k;
                return Fail(o.path + "." + key, o.value->MemberValue(i), "unknown key \"" + key + "\" (allowed here: " + allowed + ")");
            }
        }
        return true;
    }
    bool Require(Obj& o, const std::string& key, const Value*& out) {
        out = Take(o, key);
        return out != nullptr || Missing(o, key);
    }

    // ---- scalars ----
    bool ReadInt(const Value& v, const std::string& path, long long lo, long long hi, int& out) {
        long long n = 0;
        if (!v.IsNumber()) return Fail(path, v, std::string("expected a number, found ") + Value::TypeName(v.type()));
        if (!v.ToInt(n)) return Fail(path, v, "expected a whole number");
        if (n < lo || n > hi) return Fail(path, v, "value " + std::to_string(n) + " is out of range [" + std::to_string(lo) + ", " + std::to_string(hi) + "]");
        out = static_cast<int>(n);
        return true;
    }
    bool ReadString(const Value& v, const std::string& path, std::string& out) {
        if (!v.IsString()) return Fail(path, v, std::string("expected a string, found ") + Value::TypeName(v.type()));
        out = v.AsString();
        return true;
    }
    template <typename E, std::size_t N>
    bool ReadEnum(const Value& v, const std::string& path, const EnumName<E> (&table)[N], E& out) {
        if (!v.IsString()) return Fail(path, v, std::string("expected a string, found ") + Value::TypeName(v.type()));
        for (const auto& entry : table) {
            if (v.AsString() == entry.name) { out = entry.value; return true; }
        }
        std::string expected;
        for (const auto& entry : table) expected += (expected.empty() ? "" : ", ") + std::string(entry.name);
        return Fail(path, v, "unknown value \"" + v.AsString() + "\"; expected one of: " + expected);
    }

    std::string error_;
};

}  // namespace

bool ParseMotherNatureJson(std::string_view text, MotherNatureFile& out, std::string* error) {
    return Loader().RunMotherNature(text, out, error);
}

std::unique_ptr<MotherNatureDatabase> LoadMotherNatureDatabaseFromJson(std::string_view text, const ItemDatabase* items, std::string* error) {
    MotherNatureFile file;
    if (!ParseMotherNatureJson(text, file, error)) return nullptr;
    std::string validationError;
    auto database = MotherNatureDatabase::Create(file.options, std::move(file.tiers), items, &validationError);
    if (!database && error) *error = "Mother Nature data is invalid: " + validationError;
    return database;
}

std::unique_ptr<MotherNatureDatabase> LoadMotherNatureDatabaseFromFile(const std::string& path, const ItemDatabase* items, std::string* error) {
    std::ifstream file(path, std::ios::binary);
    if (!file) {
        if (error) *error = "cannot open Mother Nature data file '" + path + "'";
        return nullptr;
    }
    std::ostringstream contents;
    contents << file.rdbuf();
    std::string inner;
    auto database = LoadMotherNatureDatabaseFromJson(contents.str(), items, &inner);
    if (!database && error) *error = path + ": " + inner;
    return database;
}

}  // namespace w2f
