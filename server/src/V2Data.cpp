#include "w2f/V2Data.h"

#include <algorithm>
#include <fstream>
#include <sstream>

#include "w2f/Json.h"

namespace w2f::v2 {

namespace {

const char* const kModNames[] = {
#define W2F_X(name, rule) #name,
    W2F_V2_MODS(W2F_X)
#undef W2F_X
};
const ModRule kModRules[] = {
#define W2F_X(name, rule) ModRule::rule,
    W2F_V2_MODS(W2F_X)
#undef W2F_X
};
const char* const kStatusNames[] = {
#define W2F_X(n) #n,
    W2F_V2_STATUSES(W2F_X)
#undef W2F_X
};
const char* const kTargetNames[] = {
#define W2F_X(n) #n,
    W2F_V2_TARGETS(W2F_X)
#undef W2F_X
};
const char* const kEffectNames[] = {
#define W2F_X(n) #n,
    W2F_V2_EFFECTS(W2F_X)
#undef W2F_X
};

template <std::size_t N, typename E>
bool EnumFromName(const char* const (&names)[N], const std::string& s, E& out) {
    for (std::size_t i = 0; i < N; ++i) {
        if (s == names[i]) {
            out = static_cast<E>(i);
            return true;
        }
    }
    return false;
}

// A tiny error-collecting reader over json::Value. The first error wins; later reads become no-ops.
class Reader {
public:
    explicit Reader(std::string file) : file_(std::move(file)) {}
    bool ok() const { return error_.empty(); }
    const std::string& error() const { return error_; }

    void Fail(const std::string& path, const std::string& message) {
        if (error_.empty()) error_ = file_ + ": " + path + ": " + message;
    }

    Num Int(const json::Value& v, const std::string& path) {
        long long out = 0;
        if (!v.IsNumber() || !v.ToInt(out)) Fail(path, "must be an integer");
        return out;
    }
    // Optional integer member: absent leaves `out` alone and returns false.
    bool OptInt(const json::Value& obj, const char* key, Num& out, const std::string& path) {
        const json::Value* v = obj.Find(key);
        if (v == nullptr || v->IsNull()) return false;
        out = Int(*v, path + "." + key);
        return true;
    }
    Num ReqInt(const json::Value& obj, const char* key, const std::string& path) {
        const json::Value* v = obj.Find(key);
        if (v == nullptr) {
            Fail(path + "." + key, "missing");
            return 0;
        }
        return Int(*v, path + "." + key);
    }
    Value Star(const json::Value& v, const std::string& path) {
        Value out{};
        if (v.IsNumber()) {
            const Num n = Int(v, path);
            out = {{n, n, n}};
        } else if (v.IsArray() && v.Items().size() == 3) {
            for (std::size_t i = 0; i < 3; ++i) out[i] = Int(v.Items()[i], path + "[" + std::to_string(i + 1) + "]");
        } else {
            Fail(path, "must be a number or [1-star, 2-star, 3-star]");
        }
        return out;
    }
    bool OptStar(const json::Value& obj, const char* key, Value& out, const std::string& path) {
        const json::Value* v = obj.Find(key);
        if (v == nullptr || v->IsNull()) return false;
        out = Star(*v, path + "." + key);
        return true;
    }
    std::string Str(const json::Value& v, const std::string& path) {
        if (!v.IsString()) Fail(path, "must be a string");
        return v.AsString();
    }
    bool OptStr(const json::Value& obj, const char* key, std::string& out, const std::string& path) {
        const json::Value* v = obj.Find(key);
        if (v == nullptr || v->IsNull()) return false;
        out = Str(*v, path + "." + key);
        return true;
    }
    bool Bool(const json::Value& obj, const char* key, const std::string& path) {
        const json::Value* v = obj.Find(key);
        if (v == nullptr || v->IsNull()) return false;
        if (!v->IsBool()) Fail(path + "." + key, "must be true or false");
        return v->AsBool();
    }
    std::vector<std::string> Strings(const json::Value* v, const std::string& path) {
        std::vector<std::string> out;
        if (v == nullptr || v->IsNull()) return out;
        if (!v->IsArray()) {
            Fail(path, "must be a list");
            return out;
        }
        for (std::size_t i = 0; i < v->Items().size(); ++i) out.push_back(Str(v->Items()[i], path + "[" + std::to_string(i + 1) + "]"));
        return out;
    }
    std::vector<Num> Ints(const json::Value* v, const std::string& path) {
        std::vector<Num> out;
        if (v == nullptr || v->IsNull()) return out;
        if (!v->IsArray()) {
            Fail(path, "must be a list");
            return out;
        }
        for (std::size_t i = 0; i < v->Items().size(); ++i) out.push_back(Int(v->Items()[i], path + "[" + std::to_string(i + 1) + "]"));
        return out;
    }

    DamageType Dmg(const json::Value& v, const std::string& path) {
        const std::string s = Str(v, path);
        if (s == "Physical") return DamageType::Physical;
        if (s == "Magic") return DamageType::Magic;
        if (s == "True") return DamageType::True;
        Fail(path, "unknown damage type '" + s + "'");
        return DamageType::Physical;
    }

    ModList Mods(const json::Value* v, const std::string& path) {
        ModList out;
        if (v == nullptr || v->IsNull()) return out;
        if (!v->IsObject()) {
            Fail(path, "must be an object");
            return out;
        }
        for (std::size_t i = 0; i < v->MemberCount(); ++i) {
            const std::string& key = v->MemberKey(i);
            const json::Value& value = v->MemberValue(i);
            Mod m{};
            if (!ModFromName(key, m)) {
                Fail(path + "." + key, "unknown modifier");
                continue;
            }
            if (value.IsBool()) {
                if (!value.AsBool() || ModRuleOf(m) != ModRule::Any) Fail(path + "." + key, "only 'any' modifiers may be true");
                out.entries.push_back({m, Value{{1, 1, 1}}});
            } else {
                out.entries.push_back({m, Star(value, path + "." + key)});
            }
        }
        return out;
    }

    TargetSpec Target(const json::Value* v, const std::string& path) {
        TargetSpec t;
        if (v == nullptr || !v->IsObject()) {
            Fail(path, "missing target");
            return t;
        }
        std::string kind;
        OptStr(*v, "kind", kind, path);
        if (!EnumFromName(kTargetNames, kind, t.kind)) Fail(path + ".kind", "unknown target kind '" + kind + "'");
        Num n = 0;
        if (OptInt(*v, "count", n, path)) {
            t.hasCount = true;
            t.count = static_cast<int>(n);
        }
        if (OptInt(*v, "radius", n, path)) {
            t.hasRadius = true;
            t.radius = static_cast<int>(n);
        }
        return t;
    }

    std::vector<Effect> Effects(const json::Value* v, const std::string& path) {
        std::vector<Effect> out;
        if (v == nullptr || v->IsNull()) return out;
        if (!v->IsArray()) {
            Fail(path, "must be a list");
            return out;
        }
        for (std::size_t i = 0; i < v->Items().size(); ++i) out.push_back(ReadEffect(v->Items()[i], path + "[" + std::to_string(i + 1) + "]"));
        return out;
    }

    Effect ReadEffect(const json::Value& e, const std::string& path) {
        Effect f;
        std::string type;
        OptStr(e, "type", type, path);
        if (!EnumFromName(kEffectNames, type, f.type)) Fail(path + ".type", "unknown effect type '" + type + "'");
        f.target = Target(e.Find("target"), path + ".target");
        if (const json::Value* d = e.Find("damageType")) {
            f.hasDamageType = true;
            f.damageType = Dmg(*d, path + ".damageType");
        }
        f.hasAmount = OptStar(e, "amount", f.amount, path);
        OptStar(e, "duration", f.duration, path);
        std::string status;
        if (OptStr(e, "status", status, path)) {
            f.hasStatus = true;
            if (!EnumFromName(kStatusNames, status, f.status)) Fail(path + ".status", "unknown status '" + status + "'");
        }
        f.hasVisual = OptStr(e, "visual", f.visual, path);
        f.onKill = Bool(e, "onKill", path);
        f.hasGrowth = OptInt(e, "growth", f.growth, path);
        OptInt(e, "waves", f.waves, path);
        f.hasWaveInterval = OptInt(e, "waveInterval", f.waveInterval, path);
        OptInt(e, "waveBonus", f.waveBonus, path);
        f.hasHealthPercent = OptStar(e, "healthPercent", f.healthPercent, path);
        f.hasBurst = OptStar(e, "burstDamage", f.burstDamage, path);
        OptInt(e, "burstRadius", f.burstRadius, path);
        if (const json::Value* d = e.Find("burstType")) f.burstType = Dmg(*d, path + ".burstType");
        f.hasOverheal = OptInt(e, "overhealShield", f.overhealShield, path);
        f.hasAttacks = OptInt(e, "attacks", f.attacks, path);
        f.hasStepDamage = OptInt(e, "stepDamage", f.stepDamage, path);
        OptInt(e, "stepDuration", f.stepDuration, path);
        f.hasMaxDuration = OptInt(e, "maxDuration", f.maxDuration, path);
        f.hasDurationPercent = OptInt(e, "durationPercent", f.durationPercent, path);
        f.jumps = Bool(e, "jumps", path);
        f.stats = Strings(e.Find("stats"), path + ".stats");
        OptInt(e, "armorPen", f.armorPen, path);
        f.hasPenalty = OptInt(e, "penalty", f.penalty, path);
        OptInt(e, "winHealPercent", f.winHealPercent, path);
        OptStar(e, "winAttackDamage", f.winAttackDamage, path);
        OptInt(e, "delay", f.delay, path);
        OptInt(e, "linger", f.linger, path);
        f.hasGrowHealth = OptInt(e, "growHealth", f.growHealth, path);
        f.hasFalloff = OptInt(e, "falloff", f.falloff, path);
        OptInt(e, "healPercent", f.healPercent, path);
        f.hasConvert = OptStar(e, "convertPercent", f.convertPercent, path);
        f.counts = Ints(e.Find("counts"), path + ".counts");
        if (const json::Value* s = e.Find("summon")) {
            f.hasSummon = true;
            const std::string p = path + ".summon";
            OptStr(*s, "name", f.summon.name, p);
            OptStar(*s, "hp", f.summon.hp, p);
            OptStar(*s, "ad", f.summon.ad, p);
            OptInt(*s, "armor", f.summon.armor, p);
            OptInt(*s, "mr", f.summon.mr, p);
            OptInt(*s, "attackSpeed", f.summon.attackSpeed, p);
            OptInt(*s, "range", f.summon.range, p);
        }
        f.hasExecuteBelow = OptStar(e, "executeBelow", f.executeBelow, path);
        f.traits = Strings(e.Find("traits"), path + ".traits");
        f.canCrit = Bool(e, "canCrit", path);
        OptInt(e, "allyStrike", f.allyStrike, path);
        f.hasAllyStrikePercent = OptInt(e, "allyStrikePercent", f.allyStrikePercent, path);
        f.effects = Effects(e.Find("effects"), path + ".effects");
        f.fallback = Effects(e.Find("fallback"), path + ".fallback");
        OptInt(e, "strength", f.strength, path);
        f.hasRange = OptInt(e, "range", f.range, path);
        f.knockUp = Bool(e, "knockUp", path);
        if (f.type == EffectType::Status && !f.hasStatus) Fail(path, "a Status effect needs a status");
        return f;
    }

    std::shared_ptr<const Ability> ReadAbility(const json::Value* v, const std::string& path) {
        if (v == nullptr || v->IsNull()) return nullptr;
        auto a = std::make_shared<Ability>();
        OptStr(*v, "name", a->name, path);
        OptInt(*v, "castTicks", a->castTicks, path);
        a->effects = Effects(v->Find("effects"), path + ".effects");
        OptInt(*v, "recastOnKill", a->recastOnKill, path);
        a->channel = Bool(*v, "channel", path);
        a->interruptible = Bool(*v, "interruptible", path);
        if (const json::Value* c = v->Find("cycle")) {
            for (std::size_t i = 0; i < c->Items().size(); ++i) {
                const std::string p = path + ".cycle[" + std::to_string(i + 1) + "]";
                Phase phase;
                OptStr(c->Items()[i], "name", phase.name, p);
                phase.effects = Effects(c->Items()[i].Find("effects"), p + ".effects");
                a->cycle.push_back(std::move(phase));
            }
        }
        const std::vector<Effect>& first = a->cycle.empty() ? a->effects : a->cycle[0].effects;
        if (first.empty()) Fail(path, "an ability needs at least one effect");
        for (const Phase& p : a->cycle) {
            if (p.effects.empty()) Fail(path, "every phase needs at least one effect");
        }
        return a;
    }

    Role ReadRole(const json::Value& c, const std::string& path) {
        std::string s;
        if (!OptStr(c, "role", s, path)) return Role::None;
        static const char* const names[] = {"", "Tank", "Fighter", "Assassin", "Marksman", "Caster", "Support"};
        Role r = Role::None;
        if (!EnumFromName(names, s, r) || r == Role::None) Fail(path + ".role", "unknown role '" + s + "'");
        return r;
    }

    ChampionDef ReadChampion(const json::Value& c, const std::string& path) {
        ChampionDef d;
        d.id = ReqInt(c, "id", path);
        OptStr(c, "name", d.name, path);
        OptInt(c, "cost", d.cost, path);
        d.role = ReadRole(c, path);
        d.traits = Strings(c.Find("traits"), path + ".traits");
        OptStar(c, "hp", d.hp, path);
        OptStar(c, "ad", d.ad, path);
        d.armor = ReqInt(c, "armor", path);
        d.mr = ReqInt(c, "mr", path);
        d.attackSpeed = ReqInt(c, "attackSpeed", path);
        d.range = ReqInt(c, "range", path);
        if (const json::Value* m = c.Find("mana")) {
            d.manaStart = ReqInt(*m, "start", path + ".mana");
            d.manaMax = ReqInt(*m, "max", path + ".mana");
        }
        d.ability = ReadAbility(c.Find("ability"), path + ".ability");
        d.passive = Mods(c.Find("passive"), path + ".passive");
        if (const json::Value* p = c.Find("pilot")) {
            d.hasPilot = true;
            d.pilot.healthPercent = ReqInt(*p, "healthPercent", path + ".pilot");
            d.pilot.wreckStun = ReqInt(*p, "wreckStun", path + ".pilot");
            if (const json::Value* cl = p->Find("classes")) {
                for (std::size_t i = 0; i < cl->MemberCount(); ++i) {
                    auto& bonuses = d.pilot.classes[cl->MemberKey(i)];
                    const json::Value& b = cl->MemberValue(i);
                    for (std::size_t j = 0; j < b.MemberCount(); ++j) {
                        bonuses[b.MemberKey(j)] = Star(b.MemberValue(j), path + ".pilot.classes." + cl->MemberKey(i) + "." + b.MemberKey(j));
                    }
                }
            }
        }
        std::string special;
        if (OptStr(c, "special", special, path)) {
            if (special == "Plant") d.special = Special::Plant;
            else if (special == "Reward") d.special = Special::Reward;
            else Fail(path + ".special", "unknown special kind '" + special + "'");
        }
        Num slots = 1;
        OptInt(c, "slots", slots, path);
        d.slots = static_cast<int>(slots);
        if (d.hp[0] <= 0) Fail(path + ".hp", "must be above 0");
        if (d.attackSpeed <= 0) Fail(path + ".attackSpeed", "must be above 0");
        return d;
    }

    std::vector<DropLine> Drops(const json::Value* v, const std::string& path) {
        std::vector<DropLine> out;
        if (v == nullptr || v->IsNull()) return out;
        for (std::size_t i = 0; i < v->Items().size(); ++i) {
            const json::Value& d = v->Items()[i];
            const std::string p = path + "[" + std::to_string(i + 1) + "]";
            DropLine line;
            std::string type;
            OptStr(d, "type", type, p);
            if (type == "Gold") line.type = DropLine::Type::Gold;
            else if (type == "Champion") line.type = DropLine::Type::Champion;
            else if (type == "Item") line.type = DropLine::Type::Item;
            else Fail(p + ".type", "unknown drop type '" + type + "'");
            Num n = 0;
            if (OptInt(d, "weight", n, p)) line.weight = static_cast<int>(n);
            if (OptInt(d, "count", n, p)) line.count = static_cast<int>(n);
            if (OptInt(d, "minGold", n, p)) line.minGold = static_cast<int>(n);
            if (OptInt(d, "maxGold", n, p)) line.maxGold = static_cast<int>(n);
            for (Num c : Ints(d.Find("costs"), p + ".costs")) line.costs.push_back(static_cast<int>(c));
            for (Num c : Ints(d.Find("items"), p + ".items")) line.items.push_back(static_cast<int>(c));
            out.push_back(std::move(line));
        }
        return out;
    }

private:
    std::string file_;
    std::string error_;
};

bool ReadJson(const std::string& path, json::Value& out, std::string* error) {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        if (error) *error = path + ": cannot open";
        return false;
    }
    std::stringstream ss;
    ss << in.rdbuf();
    std::string parseError;
    if (!json::Parse(ss.str(), out, &parseError)) {
        if (error) *error = path + ": " + parseError;
        return false;
    }
    return true;
}

}  // namespace

const char* DamageTypeName(DamageType t) {
    switch (t) {
        case DamageType::Physical: return "Physical";
        case DamageType::Magic: return "Magic";
        case DamageType::True: return "True";
    }
    return "?";
}
const char* RoleName(Role r) {
    static const char* const names[] = {"", "Tank", "Fighter", "Assassin", "Marksman", "Caster", "Support"};
    return names[static_cast<std::size_t>(r)];
}
const char* StatusName(StatusKind s) { return kStatusNames[static_cast<std::size_t>(s)]; }
const char* ModName(Mod m) { return kModNames[static_cast<std::size_t>(m)]; }
ModRule ModRuleOf(Mod m) { return kModRules[static_cast<std::size_t>(m)]; }
bool ModFromName(const std::string& name, Mod& out) { return EnumFromName(kModNames, name, out); }

void Mods::Put(Mod m, Num value) {
    const std::size_t i = static_cast<std::size_t>(m);
    switch (kModRules[i]) {
        case ModRule::Any: v[i] = (v[i] != 0 || value != 0) ? 1 : 0; break;
        case ModRule::Sum: v[i] = set[i] ? v[i] + value : value; break;
        case ModRule::Max: v[i] = set[i] ? std::max(v[i], value) : value; break;
    }
    set[i] = true;
}
void Mods::Add(const Mods& from) {
    for (std::size_t i = 0; i < kModCount; ++i) {
        if (from.set[i]) Put(static_cast<Mod>(i), from.v[i]);
    }
}
bool Mods::Empty() const {
    for (bool b : set) {
        if (b) return false;
    }
    return true;
}
Mods ModList::AtStar(int star) const {
    Mods out;
    for (const auto& [m, value] : entries) out.Put(m, w2f::v2::AtStar(value, star));
    return out;
}
Mods ItemDef::AsMods() const {
    Mods out = stats;
    out.Add(effects.Flat());
    return out;
}

const ChampionDef* Data::Champion(std::int64_t id) const {
    auto it = champions.find(id);
    return it == champions.end() ? nullptr : &it->second;
}
const ItemDef* Data::Item(int id) const {
    auto it = items.find(id);
    return it == items.end() ? nullptr : &it->second;
}
const TraitDef* Data::Trait(const std::string& name) const {
    auto it = traits.find(name);
    return it == traits.end() ? nullptr : &it->second;
}

std::unique_ptr<Data> LoadData(const std::string& dir, std::string* error) {
    auto data = std::make_unique<Data>();

    // ---- ids
    {
        json::Value doc;
        if (!ReadJson(dir + "/ids.json", doc, error)) return nullptr;
        Reader r("ids.json");
        if (const json::Value* m = doc.Find("championIds")) {
            for (std::size_t i = 0; i < m->MemberCount(); ++i) {
                data->robloxIds[std::stoi(m->MemberKey(i))] = r.Int(m->MemberValue(i), "championIds." + m->MemberKey(i));
            }
        }
        if (!r.ok()) {
            if (error) *error = r.error();
            return nullptr;
        }
    }

    // ---- champions
    {
        json::Value doc;
        if (!ReadJson(dir + "/champions.json", doc, error)) return nullptr;
        Reader r("champions.json");
        auto add = [&](const json::Value* list, const char* name, std::vector<std::int64_t>& ids) {
            if (list == nullptr) return;
            for (std::size_t i = 0; i < list->Items().size(); ++i) {
                ChampionDef d = r.ReadChampion(list->Items()[i], std::string(name) + "[" + std::to_string(i + 1) + "]");
                if (data->champions.count(d.id) != 0) r.Fail(name, "champion id " + std::to_string(d.id) + " used twice");
                ids.push_back(d.id);
                data->champions[d.id] = std::move(d);
            }
        };
        add(doc.Find("champions"), "champions", data->championIds);
        add(doc.Find("specials"), "specials", data->specialIds);
        if (!r.ok()) {
            if (error) *error = r.error();
            return nullptr;
        }
    }

    // ---- traits
    {
        json::Value doc;
        if (!ReadJson(dir + "/traits.json", doc, error)) return nullptr;
        Reader r("traits.json");
        const json::Value* list = doc.Find("traits");
        for (std::size_t i = 0; list && i < list->Items().size(); ++i) {
            const json::Value& t = list->Items()[i];
            const std::string path = "traits[" + std::to_string(i + 1) + "]";
            TraitDef d;
            Num id = 0;
            if (r.OptInt(t, "id", id, path)) d.id = static_cast<std::uint32_t>(id);
            r.OptStr(t, "name", d.name, path);
            std::string kind;
            r.OptStr(t, "kind", kind, path);
            if (kind == "Origin") d.kind = TraitKind::Origin;
            else if (kind == "Class") d.kind = TraitKind::Class;
            else r.Fail(path + ".kind", "must be Origin or Class");
            for (Num b : r.Ints(t.Find("breakpoints"), path + ".breakpoints")) d.breakpoints.push_back(static_cast<int>(b));
            d.members = r.Strings(t.Find("members"), path + ".members");
            d.unique = r.Bool(t, "unique", path);
            if (const json::Value* tiers = t.Find("tiers")) {
                for (std::size_t j = 0; j < tiers->Items().size(); ++j) {
                    const json::Value& tier = tiers->Items()[j];
                    const std::string p = path + ".tiers[" + std::to_string(j + 1) + "]";
                    TraitTier out;
                    out.members = r.Mods(tier.Find("members"), p + ".members");
                    out.team = r.Mods(tier.Find("team"), p + ".team");
                    out.others = r.Mods(tier.Find("others"), p + ".others");
                    if (const json::Value* roles = tier.Find("roles")) {
                        for (std::size_t k = 0; k < roles->MemberCount(); ++k) {
                            static const char* const names[] = {"", "Tank", "Fighter", "Assassin", "Marksman", "Caster", "Support"};
                            Role role = Role::None;
                            if (!EnumFromName(names, roles->MemberKey(k), role) || role == Role::None) {
                                r.Fail(p + ".roles", "unknown role '" + roles->MemberKey(k) + "'");
                            }
                            out.roles[role] = r.Mods(&roles->MemberValue(k), p + ".roles." + roles->MemberKey(k));
                        }
                    }
                    d.tiers.push_back(std::move(out));
                }
            }
            if (d.tiers.size() != d.breakpoints.size()) r.Fail(path, "needs one tier per breakpoint");
            if (const json::Value* mods = t.Find("modules")) {
                for (std::size_t j = 0; j < mods->Items().size(); ++j) {
                    const json::Value& m = mods->Items()[j];
                    const std::string p = path + ".modules[" + std::to_string(j + 1) + "]";
                    ModuleDef md;
                    r.OptStr(m, "id", md.id, p);
                    r.OptStr(m, "name", md.name, p);
                    r.OptInt(m, "amount", md.amount, p);
                    md.hasCount = r.OptInt(m, "count", md.count, p);
                    md.hasDuration = r.OptInt(m, "duration", md.duration, p);
                    d.modules.push_back(std::move(md));
                }
            }
            data->traitNames.push_back(d.name);
            data->traits[d.name] = std::move(d);
        }
        if (!r.ok()) {
            if (error) *error = r.error();
            return nullptr;
        }
    }

    // ---- items
    {
        json::Value doc;
        if (!ReadJson(dir + "/items.json", doc, error)) return nullptr;
        Reader r("items.json");
        data->itemStatNames = r.Strings(doc.Find("stats"), "stats");
        const json::Value* list = doc.Find("items");
        for (std::size_t i = 0; list && i < list->Items().size(); ++i) {
            const json::Value& it = list->Items()[i];
            const std::string path = "items[" + std::to_string(i + 1) + "]";
            ItemDef d;
            d.id = static_cast<int>(r.ReqInt(it, "id", path));
            r.OptStr(it, "name", d.name, path);
            d.component = r.Bool(it, "component", path);
            for (Num c : r.Ints(it.Find("components"), path + ".components")) d.components.push_back(static_cast<int>(c));
            if (const json::Value* s = it.Find("stats")) {
                for (std::size_t k = 0; k < s->MemberCount(); ++k) {
                    Mod m{};
                    const Num value = r.Int(s->MemberValue(k), path + ".stats." + s->MemberKey(k));
                    if (!ModFromName(s->MemberKey(k), m)) r.Fail(path + ".stats." + s->MemberKey(k), "unknown stat");
                    else if (value > 0) d.stats.Put(m, value);
                }
            }
            d.effects = r.Mods(it.Find("effects"), path + ".effects");
            std::string kind;
            r.OptStr(it, "kind", kind, path);
            static const char* const kinds[] = {"Component", "Catalyst", "Item", "Emblem", "Prototype", "Consumable"};
            if (!EnumFromName(kinds, kind, d.kind)) r.Fail(path + ".kind", "unknown item kind '" + kind + "'");
            r.OptStr(it, "trait", d.trait, path);
            Num tier = 0;
            if (r.OptInt(it, "tier", tier, path)) d.tier = static_cast<int>(tier);
            r.OptStr(it, "side", d.side, path);
            if (!d.side.empty() && d.side != "Win" && d.side != "Lose") r.Fail(path + ".side", "a Najmi side is \"Win\" or \"Lose\"");
            if (data->items.count(d.id) != 0) r.Fail(path, "item id used twice");
            data->items[d.id] = std::move(d);
        }
        if (!r.ok()) {
            if (error) *error = r.error();
            return nullptr;
        }
    }

    // ---- pve
    {
        json::Value doc;
        if (!ReadJson(dir + "/pve.json", doc, error)) return nullptr;
        Reader r("pve.json");
        if (const json::Value* list = doc.Find("monsters")) {
            for (std::size_t i = 0; i < list->Items().size(); ++i) {
                ChampionDef d = r.ReadChampion(list->Items()[i], "monsters[" + std::to_string(i + 1) + "]");
                d.monster = true;
                if (data->champions.count(d.id) != 0) r.Fail("monsters", "id " + std::to_string(d.id) + " used twice");
                data->monsterIds.push_back(d.id);
                data->champions[d.id] = std::move(d);
            }
        }
        data->defaultDrops = r.Drops(doc.Find("defaultDrops"), "defaultDrops");
        if (const json::Value* list = doc.Find("encounters")) {
            for (std::size_t i = 0; i < list->Items().size(); ++i) {
                const json::Value& e = list->Items()[i];
                const std::string path = "encounters[" + std::to_string(i + 1) + "]";
                Encounter enc;
                enc.id = static_cast<int>(r.ReqInt(e, "id", path));
                r.OptStr(e, "name", enc.name, path);
                Num n = 0;
                if (r.OptInt(e, "stage", n, path)) enc.stage = static_cast<int>(n);
                if (r.OptInt(e, "round", n, path)) enc.round = static_cast<int>(n);
                if (const json::Value* units = e.Find("units")) {
                    for (std::size_t j = 0; j < units->Items().size(); ++j) {
                        const json::Value& u = units->Items()[j];
                        const std::string p = path + ".units[" + std::to_string(j + 1) + "]";
                        MonsterPlacement mp;
                        mp.monster = r.ReqInt(u, "monster", p);
                        if (r.OptInt(u, "star", n, p)) mp.star = static_cast<int>(n);
                        mp.x = static_cast<int>(r.ReqInt(u, "x", p));
                        mp.y = static_cast<int>(r.ReqInt(u, "y", p));
                        enc.units.push_back(mp);
                    }
                }
                if (const json::Value* d = e.Find("drops")) {
                    enc.hasDrops = true;
                    enc.drops = r.Drops(d, path + ".drops");
                }
                enc.guaranteedDrops = r.Drops(e.Find("guaranteedDrops"), path + ".guaranteedDrops");
                data->encounters.push_back(std::move(enc));
            }
        }
        if (!r.ok()) {
            if (error) *error = r.error();
            return nullptr;
        }
    }

    // ---- cross-checks
    std::string problem;
    for (const auto& [id, c] : data->champions) {
        for (const std::string& t : c.traits) {
            if (data->traits.count(t) == 0) problem = "champion " + c.name + ": unknown trait '" + t + "'";
        }
    }
    for (const auto& [id, it] : data->items) {
        if (!it.trait.empty() && data->traits.count(it.trait) == 0) problem = "item " + it.name + ": unknown trait '" + it.trait + "'";
        for (int c : it.components) {
            if (data->items.count(c) == 0) problem = "item " + it.name + ": unknown component " + std::to_string(c);
        }
    }
    if (!problem.empty()) {
        if (error) *error = problem;
        return nullptr;
    }
    return data;
}

}  // namespace w2f::v2
