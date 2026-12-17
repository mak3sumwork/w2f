// Parity check of the v2 simulator against the Luau engine: runs every setup of <dir>/setups.json (written by
// w2f-roblox/tools/parity_dump.luau) and compares the canonical text with <dir>/expected.txt, line for line.
// Usage: v2_parity <data/v2 dir> <parity dir> [--write actual.txt]
//   <parity dir>/expected.txt (the full Lune dump) is compared line by line; without it, <parity dir>/expected.fnv (one FNV-1a 64
//   hash per fight, the committed fixture in tests/data/v2_parity) is compared fight by fight.
//   v2_parity --hash expected.txt expected.fnv   writes the hash file of a full dump.
// Exit 0 = every fight identical.

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <vector>

#include "w2f/Json.h"
#include "w2f/V2Combat.h"
#include "w2f/V2Sim.h"

using namespace w2f;

namespace {

bool ReadFile(const std::string& path, std::string& out) {
    std::ifstream in(path, std::ios::binary);
    if (!in) return false;
    std::stringstream ss;
    ss << in.rdbuf();
    out = ss.str();
    return true;
}

long long Int(const json::Value* v, long long fallback = 0) {
    long long out = fallback;
    if (v != nullptr && v->IsNumber() && v->ToInt(out)) return out;
    return fallback;
}

std::vector<v2::Placement> Board(const json::Value* list, const v2::Data& data) {
    std::vector<v2::Placement> out;
    if (list == nullptr || !list->IsArray()) return out;
    for (const json::Value& p : list->Items()) {
        v2::Placement pl;
        const long long roblox = Int(p.Find("champion"));
        auto it = data.robloxIds.find(static_cast<int>(roblox));
        pl.champion = it == data.robloxIds.end() ? roblox : it->second;
        pl.star = static_cast<int>(Int(p.Find("star"), 1));
        pl.x = static_cast<int>(Int(p.Find("x")));
        pl.y = static_cast<int>(Int(p.Find("y")));
        pl.bonusHealth = Int(p.Find("bonusHealth"));
        const json::Value* items = p.Find("items");
        if (items != nullptr && items->IsArray()) {
            for (const json::Value& i : items->Items()) {
                long long id = 0;
                if (i.ToInt(id)) pl.items.push_back(static_cast<int>(id));
            }
        }
        out.push_back(std::move(pl));
    }
    return out;
}

bool Side(const json::Value* s, v2::SideContext& out) {
    if (s == nullptr || !s->IsObject()) return false;
    out.level = static_cast<int>(Int(s->Find("level"), 1));
    if (const json::Value* path = s->Find("seliniPath"); path != nullptr && path->IsString()) out.seliniPath = path->AsString();
    out.seliniGold = Int(s->Find("seliniGold"));
    if (const json::Value* m = s->Find("modules"); m != nullptr && m->IsArray()) {
        for (const json::Value& id : m->Items()) out.modules.push_back(id.AsString());
    }
    if (const json::Value* t = s->Find("teamMods"); t != nullptr && t->IsObject()) {
        out.hasTeamMods = true;
        for (std::size_t i = 0; i < t->MemberCount(); ++i) {
            v2::Mod mod;
            long long value = 0;
            if (v2::ModFromName(t->MemberKey(i), mod) && t->MemberValue(i).ToInt(value)) out.teamMods.Put(mod, value);
        }
    }
    return true;
}

std::uint64_t Fnv(const std::vector<std::string>& lines) {
    std::uint64_t h = 1469598103934665603ull;
    for (const std::string& line : lines) {
        for (char c : line) h = (h ^ static_cast<unsigned char>(c)) * 1099511628211ull;
        h = (h ^ static_cast<unsigned char>('\n')) * 1099511628211ull;
    }
    return h;
}

// Splits a dump into fights (each block starts with its "FIGHT n" line).
std::vector<std::vector<std::string>> Fights(const std::vector<std::string>& lines) {
    std::vector<std::vector<std::string>> out;
    for (const std::string& line : lines) {
        if (line.rfind("FIGHT ", 0) == 0 || out.empty()) out.emplace_back();
        out.back().push_back(line);
    }
    return out;
}

void SplitLines(const std::string& text, std::vector<std::string>& out) {
    std::size_t start = 0;
    while (start < text.size()) {
        std::size_t end = text.find('\n', start);
        if (end == std::string::npos) end = text.size();
        out.push_back(text.substr(start, end - start));
        start = end + 1;
    }
}

// The CombatEvent stream the UE client replays (V2Combat.h), checked against the v2 log it came from. "" = fine.
std::string CheckEvents(const v2::Setup& setup) {
    std::vector<UnitId> ids;
    for (std::size_t i = 0; i < setup.boardA.size() + setup.boardB.size(); ++i) ids.push_back(static_cast<UnitId>(100001 + i));
    V2Fight a, b;
    if (!RunV2Fight(setup, ids, a) || !RunV2Fight(setup, ids, b)) return "simulate failed";
    if (a.combat.checksum != b.combat.checksum) return "checksum not deterministic";
    const CombatLog& c = a.combat;
    if (c.endTick != a.log.endTick || c.survivors[0] != a.log.survivors[0] || c.survivors[1] != a.log.survivors[1]) return "end / survivors differ";
    std::map<UnitId, int> hp;
    std::map<UnitId, int> shields;
    std::set<UnitId> dead;
    int last = 0, deaths = 0, logDeaths = 0;
    for (const v2::Event& e : a.log.events) logDeaths += e.t == v2::EventType::Death ? 1 : 0;
    for (const CombatEvent& e : c.events) {
        const std::string at = " (tick " + std::to_string(e.tick) + ", unit " + std::to_string(e.unit) + ")";
        if (e.tick < last) return "ticks go backwards" + at;
        last = e.tick;
        if (e.type == CombatEventType::Spawn) {
            if (hp.count(e.unit) != 0) return "spawned twice" + at;
            hp[e.unit] = e.hpAfter;
            continue;
        }
        if (e.unit != kInvalidUnitId && hp.count(e.unit) == 0) return "event for a unit never spawned" + at;
        if (e.other != kInvalidUnitId && e.type != CombatEventType::Spawn && hp.count(e.other) == 0) return "other never spawned" + at;
        switch (e.type) {
            case CombatEventType::Damage:
                if (e.absorbed < 0 || e.amount < e.absorbed) return "damage: absorbed > amount" + at;
                if (hp[e.unit] - (e.amount - e.absorbed) != e.hpAfter && e.hpAfter != 0) return "damage: hp arithmetic" + at;
                hp[e.unit] = e.hpAfter;
                break;
            case CombatEventType::Heal:
            case CombatEventType::Revive:
            case CombatEventType::MaxHpChanged: hp[e.unit] = e.hpAfter; break;
            case CombatEventType::ShieldApplied: ++shields[e.unit]; break;
            case CombatEventType::ShieldEnded:
                if (--shields[e.unit] < 0) return "shield ended twice" + at;
                break;
            case CombatEventType::Death:
                if (!dead.insert(e.unit).second && (e.flags & kFlagSummon) != 0) return "summon died twice" + at;
                ++deaths;
                shields[e.unit] = 0;
                break;
            case CombatEventType::TraitActivated:
                if (e.tick != 0 || e.traitId == 0 || e.amount < 1 || e.subtype < 1) return "bad trait activation" + at;
                break;
            default: break;
        }
    }
    if (deaths < logDeaths) return "missing deaths";
    return "";
}

}  // namespace

int main(int argc, char** argv) {
    if (argc == 4 && std::string(argv[1]) == "--hash") {
        std::string text;
        if (!ReadFile(argv[2], text)) return 2;
        std::vector<std::string> lines;
        SplitLines(text, lines);
        std::ofstream out(argv[3], std::ios::binary);
        for (const auto& fight : Fights(lines)) out << std::hex << Fnv(fight) << '\n';
        return 0;
    }
    if (argc < 3) {
        std::fprintf(stderr, "usage: v2_parity <data/v2 dir> <parity dir> [--write actual.txt]\n");
        return 2;
    }
    std::string error;
    std::unique_ptr<v2::Data> data = v2::LoadData(argv[1], &error);
    if (!data) {
        std::fprintf(stderr, "data: %s\n", error.c_str());
        return 2;
    }
    std::map<long long, long long> toRoblox;
    for (const auto& [roblox, cpp] : data->robloxIds) toRoblox[cpp] = roblox;
    auto back = [&](v2::UnitInfo u) {
        auto it = toRoblox.find(u.champion);
        if (it != toRoblox.end()) u.champion = it->second;
        return u;
    };

    const std::string dir = argv[2];
    std::string setupsText, expectedText, hashText;
    const bool full = ReadFile(dir + "/expected.txt", expectedText);
    if (!ReadFile(dir + "/setups.json", setupsText) || (!full && !ReadFile(dir + "/expected.fnv", hashText))) {
        std::fprintf(stderr, "cannot read %s/setups.json or expected.txt / expected.fnv\n", dir.c_str());
        return 2;
    }
    json::Value setups;
    if (!json::Parse(setupsText, setups, &error) || !setups.IsArray()) {
        std::fprintf(stderr, "setups.json: %s\n", error.c_str());
        return 2;
    }

    std::vector<std::string> actual;
    int fight = 0;
    int badEvents = 0;
    for (const json::Value& s : setups.Items()) {
        ++fight;
        v2::Setup setup;
        setup.data = data.get();
        setup.seed = static_cast<std::uint64_t>(Int(s.Find("seed")));
        setup.boardA = Board(s.Find("boardA"), *data);
        setup.boardB = Board(s.Find("boardB"), *data);
        const json::Value* traits = s.Find("traits");
        setup.traits = traits != nullptr && traits->IsBool() && traits->AsBool();
        if (const json::Value* sides = s.Find("sides"); sides != nullptr) {
            setup.hasSide[0] = Side(sides->Find("A"), setup.sides[0]);
            setup.hasSide[1] = Side(sides->Find("B"), setup.sides[1]);
        }
        v2::Log log;
        actual.push_back("FIGHT " + std::to_string(fight));
        if (!v2::Simulate(setup, log, &error)) {
            actual.push_back("ERROR " + error);
            continue;
        }
        for (const v2::UnitInfo& u : log.units) actual.push_back("U " + v2::DumpUnitInfo(back(u)));
        for (v2::Event e : log.events) {
            if (e.t == v2::EventType::Spawn) e.info = back(e.info);
            actual.push_back("E " + e.Dump());
        }
        actual.push_back(std::string("R winner=") + (log.winner == 'D' ? std::string("Draw") : std::string(1, log.winner)) +
                         " reason=" + (log.limit ? "Limit" : "Wipe") + " end=" + std::to_string(log.endTick) +
                         " survivors=" + std::to_string(log.survivors[0]) + "," + std::to_string(log.survivors[1]));
        actual.push_back("T " + v2::DumpTraits(log));
        const std::string problem = CheckEvents(setup);
        if (!problem.empty() && ++badEvents <= 5) std::printf("FIGHT %d events: %s\n", fight, problem.c_str());
    }

    if (argc >= 5 && std::string(argv[3]) == "--write") {
        std::ofstream out(argv[4], std::ios::binary);
        for (const std::string& line : actual) out << line << '\n';
    }

    const std::vector<std::vector<std::string>> got = Fights(actual);
    int bad = 0;
    const int total = static_cast<int>(got.size());
    if (!full) {
        std::vector<std::string> hashes;
        SplitLines(hashText, hashes);
        for (std::size_t i = 0; i < std::max(got.size(), hashes.size()); ++i) {
            std::ostringstream h;
            if (i < got.size()) h << std::hex << Fnv(got[i]);
            if (i >= got.size() || i >= hashes.size() || h.str() != hashes[i]) {
                if (++bad <= 5) std::printf("FIGHT %zu differs from the Luau engine (run the full Lune dump to see where)\n", i + 1);
            }
        }
    } else {
        std::vector<std::string> lines;
        SplitLines(expectedText, lines);
        const std::vector<std::vector<std::string>> want = Fights(lines);
        for (std::size_t f = 0; f < std::max(got.size(), want.size()); ++f) {
            static const std::vector<std::string> none;
            const auto& eb = f < want.size() ? want[f] : none;
            const auto& ab = f < got.size() ? got[f] : none;
            for (std::size_t i = 0; i < std::max(eb.size(), ab.size()); ++i) {
                const std::string el = i < eb.size() ? eb[i] : "<end>";
                const std::string al = i < ab.size() ? ab[i] : "<end>";
                if (el != al) {
                    if (++bad <= 5) {
                        std::printf("FIGHT %zu line %zu\n  expected %s\n  actual   %s\n", f + 1, i, el.substr(0, 400).c_str(),
                                    al.substr(0, 400).c_str());
                    }
                    break;
                }
            }
        }
    }
    std::printf("v2 parity: %d / %d fights identical, %d event streams bad\n", total - bad, total, badEvents);
    return bad == 0 && badEvents == 0 ? 0 : 1;
}
