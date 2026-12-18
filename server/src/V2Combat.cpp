#include "w2f/V2Combat.h"

#include <algorithm>
#include <map>
#include <set>
#include <string>

#include "w2f/ChampionLoader.h"
#include "w2f/PlayerManager.h"
#include "w2f/Pve.h"

namespace w2f {

namespace {

constexpr int kTakedownTicks = 90;   // v2 TAKEDOWN_TICKS: damage in the last 3 s counts

std::uint8_t U8(int v) { return static_cast<std::uint8_t>(v); }
int I(v2::Num v) { return static_cast<int>(v); }

StatusType StatusOf(const std::string& name) {
    static const std::map<std::string, StatusType> kMap = {
        {"Stun", StatusType::Stun},
        {"Root", StatusType::Root},
        {"Blind", StatusType::Blind},
        {"Wound", StatusType::Wound},
        {"AttackSpeed", StatusType::AttackSpeed},
        {"AttackDamage", StatusType::AttackDamage},
        {"Armor", StatusType::BonusArmor},
        {"MagicResist", StatusType::BonusMagicResist},
        {"ArmorPercent", StatusType::Armor},
        {"MagicResistPercent", StatusType::MagicResist},
        {"Tether", StatusType::Tether},
        {"Untargetable", StatusType::Untargetable},
        {"Taunt", StatusType::Taunt},
        {"Reflect", StatusType::Reflect},
        {"Link", StatusType::Link},
        {"DeathWard", StatusType::DeathWard},
        {"Duel", StatusType::Duel},
        {"HealthPercent", StatusType::MaxHp},
        {"DamageHeal", StatusType::DamageTakenRegen},
        {"CcImmune", StatusType::CcImmunity},
        {"Marked", StatusType::Marked},
        {"Undying", StatusType::Undying},
        {"AbilityPower", StatusType::BonusAbilityDamage},
    };
    auto it = kMap.find(name);
    return it == kMap.end() ? StatusType::Stun : it->second;
}

StatusType DotStatus(const std::string& visual) {
    if (visual == "Poison") return StatusType::Poison;
    if (visual == "Bleed") return StatusType::Bleed;
    if (visual == "Drain") return StatusType::Drain;
    return StatusType::Burn;
}

V2Passive PassiveOf(const std::string& name, int& roll) {
    static const char* const kFickle[] = {"Fickle: +30% AD", "Fickle: +30 AP", "Fickle: +30% Attack Speed", "Fickle: +25% max Health",
                                          "Fickle: 20% Omnivamp", "Fickle: +40 Armor and MR"};
    for (int i = 0; i < 6; ++i) {
        if (name == kFickle[i]) {
            roll = i;
            return V2Passive::Fickle;
        }
    }
    static const std::map<std::string, V2Passive> kMap = {
        {"Bloom", V2Passive::Bloom},         {"Book", V2Passive::Book},           {"Dive", V2Passive::Dive},
        {"Duel won", V2Passive::DuelWon},    {"Echo cast", V2Passive::EchoCast},  {"Echo faded", V2Passive::EchoFaded},
        {"Echo", V2Passive::Echo},           {"Heartbreak", V2Passive::Heartbreak}, {"Last beat", V2Passive::LastBeat},
        {"Leap", V2Passive::Leap},           {"Listening", V2Passive::Listening}, {"Parry", V2Passive::Parry},
        {"Pilot", V2Passive::Pilot},         {"Rescue", V2Passive::Rescue},       {"Revive", V2Passive::Revive},
        {"Rockets", V2Passive::Rockets},     {"Saved", V2Passive::Saved},         {"Surface", V2Passive::Surface},
        {"Thrall", V2Passive::Thrall},       {"Thrown", V2Passive::Thrown},       {"Unmovable", V2Passive::Unmovable},
        {"Unstoppable", V2Passive::Unstoppable}, {"Vengeance", V2Passive::Vengeance}, {"Wreck", V2Passive::Wreck},
    };
    auto it = kMap.find(name);
    return it == kMap.end() ? V2Passive::Other : it->second;
}

V2Area AreaOf(const std::string& name) {
    if (name == "Burst") return V2Area::Burst;
    if (name == "Trap") return V2Area::Trap;
    if (name == "Jet") return V2Area::Jet;
    if (name == "Pulse") return V2Area::Pulse;
    if (name == "Detonate") return V2Area::Detonate;
    if (name == "Supernova") return V2Area::Supernova;
    if (name.rfind("Invention: ", 0) == 0) return V2Area::Invention;
    return V2Area::Spell;
}

V2Stat StatOf(const std::string& name) {
    if (name == "Armor") return V2Stat::Armor;
    if (name == "MagicResist") return V2Stat::MagicResist;
    if (name == "Mana") return V2Stat::Mana;
    return V2Stat::AttackDamage;
}

std::uint8_t DamageFlags(const std::string& cause, bool crit) {
    std::uint8_t f = crit ? kFlagCrit : 0;
    if (cause == "Attack" || cause == "TwinShot") return static_cast<std::uint8_t>(f | kFlagBasic);
    if (cause == "Spell" || cause == "Execute") return static_cast<std::uint8_t>(f | kFlagAbility);
    if (cause == "DoT") return static_cast<std::uint8_t>(f | kFlagDot);
    if (cause == "Tether") return static_cast<std::uint8_t>(f | kFlagRedirected);
    return static_cast<std::uint8_t>(f | kFlagTriggered);
}

// Walks the v2 log once and writes the CombatEvent stream.
class Converter {
public:
    Converter(const v2::Data& data, const v2::Log& log, const std::vector<UnitId>& ids) : data_(data), log_(log) {
        for (std::size_t i = 0; i < log.units.size(); ++i) Register(log.units[i], i < ids.size() ? ids[i] : kInvalidUnitId, false);
    }

    CombatLog Run() {
        for (const v2::UnitInfo& u : log_.units) Spawn(u, 0, false, 0);
        for (int side = 0; side < 2; ++side) {
            for (const v2::TraitCount& t : log_.traits[side]) {
                const v2::TraitDef* def = data_.Trait(t.name);
                if (t.tier <= 0 || def == nullptr || def->id == 0) continue;
                CombatEvent e = Make(0, CombatEventType::TraitActivated, kInvalidUnitId);
                e.team = U8(side);
                e.traitId = def->id;
                e.amount = t.count;
                e.subtype = U8(t.tier);
                out_.events.push_back(e);
            }
        }
        for (const v2::Event& e : log_.events) {
            EndExpired(e.tick);
            Convert(e);
        }
        EndExpired(log_.endTick);   // what is still running at the end just stops with the fight
        for (const auto& [v2id, u] : units_) {
            if (u.summon && !u.dead) {
                CombatEvent d = Make(log_.endTick, CombatEventType::Death, u.id);
                d.flags = kFlagSummon;
                out_.events.push_back(d);
            }
        }
        out_.endTick = log_.endTick;
        out_.survivors[0] = log_.survivors[0];
        out_.survivors[1] = log_.survivors[1];
        for (const auto& [id, n] : takedowns_) out_.takedowns.push_back({id, n});
        out_.checksum = out_.ComputeChecksum();
        return std::move(out_);
    }

private:
    struct Shield {
        int amount = 0;
        int expires = 0;
    };
    struct Tracked {
        UnitId id = kInvalidUnitId;
        int team = 0;
        std::int64_t champion = 0;
        HexCoord at;
        bool summon = false;
        bool dead = false;
        std::vector<Shield> shields;
        std::map<std::uint8_t, int> statusEnds;   // StatusType -> tick it ends
        std::map<int, int> lastHitBy;             // v2 unit -> tick of its last damage
        std::map<int, StatusType> dotFrom;        // v2 source -> its DoT's StatusType
    };

    const v2::Data& data_;
    const v2::Log& log_;
    CombatLog out_;
    std::map<int, Tracked> units_;
    std::map<UnitId, int> takedowns_;
    UnitId nextSummon_ = kSummonUnitBase;

    static CombatEvent Make(int tick, CombatEventType type, UnitId unit) {
        CombatEvent e;
        e.tick = tick;
        e.type = type;
        e.unit = unit;
        return e;
    }
    Tracked* Find(int v2id) {
        auto it = units_.find(v2id);
        return it == units_.end() ? nullptr : &it->second;
    }
    UnitId Id(int v2id) {
        const Tracked* t = Find(v2id);
        return t != nullptr ? t->id : kInvalidUnitId;
    }
    HexCoord At(int v2id) {
        const Tracked* t = Find(v2id);
        return t != nullptr ? t->at : HexCoord{};
    }
    Tracked& Register(const v2::UnitInfo& u, UnitId id, bool summon) {
        Tracked& t = units_[u.id];
        t.id = id;
        t.team = u.side == 'A' ? 0 : 1;
        t.champion = u.champion;
        t.at = HexCoord{u.x, u.y};
        t.summon = summon;
        return t;
    }
    void Spawn(const v2::UnitInfo& u, int tick, bool summon, int source) {
        const Tracked& t = *Find(u.id);
        CombatEvent e = Make(tick, CombatEventType::Spawn, t.id);
        e.team = U8(t.team);
        e.champion = static_cast<ChampionId>(u.champion);
        e.star = U8(u.star);
        e.to = t.at;
        e.amount = I(u.maxHp);
        e.hpAfter = I(u.hp);
        e.manaMax = I(u.manaMax) * 1000;
        e.manaRegen = I(u.manaRegen) * 1000;
        if (summon) {
            e.flags = kFlagSummon;
            e.other = Id(source);
        }
        out_.events.push_back(e);
        if (u.mana > 0) {
            CombatEvent m = Make(tick, CombatEventType::ManaChanged, t.id);
            m.amount = I(u.mana) * 1000;
            out_.events.push_back(m);
        }
    }
    // Shields and statuses that ran out before `tick`'s events, in tick order (then unit order).
    void EndExpired(int tick) {
        std::vector<CombatEvent> ended;
        for (auto& [v2id, t] : units_) {
            if (t.dead) continue;
            for (std::size_t i = 0; i < t.shields.size();) {
                if (t.shields[i].expires <= tick) {
                    CombatEvent e = Make(t.shields[i].expires, CombatEventType::ShieldEnded, t.id);
                    e.amount = t.shields[i].amount;
                    ended.push_back(e);
                    t.shields.erase(t.shields.begin() + static_cast<std::ptrdiff_t>(i));
                } else {
                    ++i;
                }
            }
            for (auto it = t.statusEnds.begin(); it != t.statusEnds.end();) {
                if (it->second <= tick) {
                    CombatEvent e = Make(it->second, CombatEventType::StatusEnded, t.id);
                    e.subtype = it->first;
                    ended.push_back(e);
                    it = t.statusEnds.erase(it);
                } else {
                    ++it;
                }
            }
        }
        std::stable_sort(ended.begin(), ended.end(), [](const CombatEvent& a, const CombatEvent& b) { return a.tick < b.tick; });
        out_.events.insert(out_.events.end(), ended.begin(), ended.end());
    }
    void StatusApplied(int tick, int target, int source, StatusType type, int duration, int amount) {
        Tracked* t = Find(target);
        if (t == nullptr) return;
        CombatEvent e = Make(tick, CombatEventType::StatusApplied, t->id);
        e.other = Id(source);
        e.subtype = U8(static_cast<int>(type));
        e.duration = duration >= v2::kHardLimitTick ? 0 : duration;   // 0 = for the rest of the fight
        e.amount = amount;
        out_.events.push_back(e);
        if (e.duration > 0) {
            int& end = t->statusEnds[e.subtype];
            end = std::max(end, tick + duration);
        }
    }
    void Teleport(int tick, int v2id, int toX, int toY) {
        Tracked* t = Find(v2id);
        if (t == nullptr) return;
        CombatEvent e = Make(tick, CombatEventType::Teleport, t->id);
        e.from = t->at;
        e.to = HexCoord{toX, toY};
        t->at = e.to;
        out_.events.push_back(e);
    }

    void Convert(const v2::Event& v) {
        using T = v2::EventType;
        const int tick = v.tick;
        switch (v.t) {
            case T::Move: {
                Tracked* t = Find(v.unit);
                if (t == nullptr) return;
                CombatEvent e = Make(tick, CombatEventType::Move, t->id);
                e.from = HexCoord{v.fromX, v.fromY};
                e.to = HexCoord{v.toX, v.toY};
                e.amount = I(v.duration);
                t->at = e.to;
                out_.events.push_back(e);
                return;
            }
            case T::Dash: Teleport(tick, v.unit, v.toX, v.toY); return;
            case T::Swap:
                Teleport(tick, v.unit, v.otherX, v.otherY);
                Teleport(tick, v.other, v.x, v.y);
                return;
            case T::Attack: {
                CombatEvent e = Make(tick, CombatEventType::Attack, Id(v.unit));
                e.other = Id(v.target);
                e.from = At(v.unit);
                e.to = At(v.target);
                e.kind = U8(v.flight > 0 ? 1 : 0);
                e.windup = v.windup;
                e.flight = v.flight;
                e.subtype = U8(v.miss ? 1 : 0);
                e.flags = v.crit ? kFlagCrit : 0;
                out_.events.push_back(e);
                return;
            }
            case T::Damage: {
                Tracked* t = Find(v.target);
                if (t == nullptr) return;
                CombatEvent e = Make(tick, CombatEventType::Damage, t->id);
                e.other = Id(v.source);
                e.amount = I(v.amount + v.absorbed);
                e.absorbed = I(v.absorbed);
                e.hpAfter = I(v.hp);
                e.subtype = U8(static_cast<int>(v.damageType));
                e.flags = DamageFlags(v.name, v.crit);
                if (v.name == "DoT") {
                    auto d = t->dotFrom.find(v.source);
                    e.kind = U8(static_cast<int>(d != t->dotFrom.end() ? d->second : StatusType::Burn));
                }
                out_.events.push_back(e);
                int absorbed = I(v.absorbed);
                for (std::size_t i = 0; i < t->shields.size() && absorbed > 0;) {
                    const int take = std::min(absorbed, t->shields[i].amount);
                    t->shields[i].amount -= take;
                    absorbed -= take;
                    if (t->shields[i].amount <= 0) {
                        CombatEvent end = Make(tick, CombatEventType::ShieldEnded, t->id);
                        out_.events.push_back(end);
                        t->shields.erase(t->shields.begin() + static_cast<std::ptrdiff_t>(i));
                    } else {
                        ++i;
                    }
                }
                const Tracked* s = Find(v.source);
                if (s != nullptr && s->team != t->team) t->lastHitBy[v.source] = tick;
                return;
            }
            case T::Heal: {
                CombatEvent e = Make(tick, CombatEventType::Heal, Id(v.target));
                e.other = Id(v.source);
                e.amount = I(v.amount);
                e.hpAfter = I(v.hp);
                out_.events.push_back(e);
                return;
            }
            case T::Shield: {
                Tracked* t = Find(v.target);
                if (t == nullptr) return;
                CombatEvent e = Make(tick, CombatEventType::ShieldApplied, t->id);
                e.other = Id(v.source);
                e.amount = I(v.amount);
                e.duration = v.expires > v2::kHardLimitTick ? 0 : I(v.expires) - tick;
                out_.events.push_back(e);
                t->shields.push_back({I(v.amount), v.expires > v2::kHardLimitTick ? v2::kHardLimitTick + 1 : I(v.expires)});
                return;
            }
            case T::Status: StatusApplied(tick, v.target, v.source, StatusOf(v.name), I(v.duration), I(v.amount)); return;
            case T::Dot: {
                const StatusType type = DotStatus(v.name);
                if (Tracked* t = Find(v.target)) t->dotFrom[v.source] = type;
                StatusApplied(tick, v.target, v.source, type, I(v.duration), I(v.total));
                return;
            }
            case T::Mana: {
                CombatEvent e = Make(tick, CombatEventType::ManaChanged, Id(v.unit));
                e.amount = I(v.mana) * 1000;
                out_.events.push_back(e);
                return;
            }
            case T::SpellCast: {
                const Tracked* t = Find(v.unit);
                if (t == nullptr) return;
                CombatEvent e = Make(tick, CombatEventType::SpellCast, t->id);
                e.ability = static_cast<AbilityId>(t->champion);
                e.other = v.targets.empty() ? kInvalidUnitId : Id(v.targets[0]);
                e.duration = v.castTicks;
                e.windup = v.windup;
                e.from = t->at;
                e.to = v.targets.empty() ? t->at : At(v.targets[0]);
                out_.events.push_back(e);
                return;
            }
            case T::Death: {
                Tracked* t = Find(v.unit);
                if (t == nullptr) return;
                CombatEvent e = Make(tick, CombatEventType::Death, t->id);
                if (t->summon) e.flags = kFlagSummon;
                out_.events.push_back(e);
                t->dead = true;
                t->shields.clear();
                t->statusEnds.clear();
                if (!t->summon) {
                    for (const auto& [source, at] : t->lastHitBy) {
                        const Tracked* s = Find(source);
                        if (s != nullptr && !s->summon && (tick - at < kTakedownTicks || source == v.killer)) takedowns_[s->id] += 1;
                    }
                }
                return;
            }
            case T::Spawn: {
                Register(v.info, ++nextSummon_, true);
                Spawn(v.info, tick, true, v.source);
                return;
            }
            case T::Out: {
                CombatEvent e = Make(tick, CombatEventType::UnitOut, Id(v.unit));
                e.subtype = U8(static_cast<int>(v.name == "Pilot" ? V2OutReason::Pilot : V2OutReason::Banish));
                out_.events.push_back(e);
                return;
            }
            case T::Return: {
                Tracked* t = Find(v.unit);
                if (t == nullptr) return;
                CombatEvent e = Make(tick, CombatEventType::UnitReturn, t->id);
                e.to = HexCoord{v.x, v.y};
                t->at = e.to;
                out_.events.push_back(e);
                return;
            }
            case T::Revive: {
                CombatEvent e = Make(tick, CombatEventType::Revive, Id(v.unit));
                e.hpAfter = I(v.hp);
                out_.events.push_back(e);
                return;
            }
            case T::MaxHp: {
                CombatEvent e = Make(tick, CombatEventType::MaxHpChanged, Id(v.unit));
                e.amount = I(v.maxHp);
                e.hpAfter = I(v.hp);
                out_.events.push_back(e);
                return;
            }
            case T::Area: {
                CombatEvent e = Make(tick, CombatEventType::AreaEffect, Id(v.unit));
                e.to = HexCoord{v.x, v.y};
                e.size = U8(I(v.radius));
                e.subtype = U8(static_cast<int>(AreaOf(v.name)));
                if (const Tracked* t = Find(v.unit)) e.ability = static_cast<AbilityId>(t->champion);
                out_.events.push_back(e);
                return;
            }
            case T::Zone: {
                CombatEvent e = Make(tick, CombatEventType::ZoneMarked, Id(v.unit));
                e.to = HexCoord{v.x, v.y};
                e.size = U8(I(v.radius));
                e.duration = I(v.lands) - tick;
                out_.events.push_back(e);
                return;
            }
            case T::Trap: {
                CombatEvent e = Make(tick, CombatEventType::TrapPlaced, Id(v.unit));
                e.to = HexCoord{v.x, v.y};
                e.amount = I(v.arm) - tick;
                e.duration = I(v.expires) - tick;
                out_.events.push_back(e);
                return;
            }
            case T::Passive: {
                const Tracked* t = Find(v.unit);
                if (t == nullptr) return;
                if (v.name == "Interrupted") {
                    CombatEvent e = Make(tick, CombatEventType::SpellInterrupted, t->id);
                    e.ability = static_cast<AbilityId>(t->champion);
                    out_.events.push_back(e);
                    return;
                }
                int roll = 0;
                CombatEvent e = Make(tick, CombatEventType::PassiveTriggered, t->id);
                e.subtype = U8(static_cast<int>(PassiveOf(v.name, roll)));
                e.amount = roll;
                out_.events.push_back(e);
                return;
            }
            case T::Rally: {
                CombatEvent e = Make(tick, CombatEventType::Rally, kInvalidUnitId);
                e.team = U8(v.name == "A" ? 0 : 1);
                e.amount = I(v.count);
                out_.events.push_back(e);
                return;
            }
            case T::Steal: {
                CombatEvent e = Make(tick, CombatEventType::StatSteal, Id(v.target));
                e.other = Id(v.source);
                e.subtype = U8(static_cast<int>(StatOf(v.name)));
                e.amount = I(v.amount);
                out_.events.push_back(e);
                return;
            }
            case T::Grow: {
                CombatEvent e = Make(tick, CombatEventType::Grow, Id(v.unit));
                e.amount = I(v.amount);
                out_.events.push_back(e);
                return;
            }
            case T::Overtime: {
                CombatEvent e = Make(tick, CombatEventType::Overtime, kInvalidUnitId);
                e.amount = 4;
                out_.events.push_back(e);
                return;
            }
            case T::End: return;
        }
    }
};

ChampionDefinition Definition(const v2::ChampionDef& c) {
    ChampionDefinition d;
    d.id = static_cast<ChampionId>(c.id);
    d.name = c.name;
    d.cost = c.cost >= 1 && c.cost <= kMaxCostTier ? I(c.cost) : 1;
    d.role = c.role == v2::Role::Tank || c.role == v2::Role::Fighter ? ChampionRole::Tank : ChampionRole::Damage;
    d.traits = c.traits;
    for (std::size_t s = 0; s < 3; ++s) {
        d.stats.maxHp[s] = I(c.hp[s]);
        d.stats.attackDamage[s] = I(c.ad[s]);
        d.stats.armor[s] = I(c.armor);
        d.stats.magicResist[s] = I(c.mr);
    }
    d.stats.attackSpeedMilli = I(c.attackSpeed) * 10;
    d.stats.attackRange = I(c.range);
    d.stats.maxMana = I(c.manaMax);
    d.stats.startMana = I(std::min(c.manaStart, c.manaMax));
    d.plant = c.special == v2::Special::Plant;
    d.special = c.special == v2::Special::Reward;
    d.teamSlots = d.plant ? 0 : c.slots;
    if (d.special) d.price = kSpecialPrice;   // the Phaisa Queen's price in the special shop slot (Origins.SPECIAL_COST)
    return d;
}

std::vector<PveDropEntry> Drops(const std::vector<v2::DropLine>& lines, const ItemDatabase* items) {
    std::vector<PveDropEntry> out;
    for (const v2::DropLine& l : lines) {
        PveDropEntry d;
        d.weight = std::max(1, l.weight);
        d.count = l.count;
        if (l.type == v2::DropLine::Type::Gold) {
            d.type = PveDropType::Gold;
            d.minGold = l.minGold;
            d.maxGold = l.maxGold;
        } else if (l.type == v2::DropLine::Type::Champion) {
            d.type = PveDropType::Champion;
            d.tiers = l.costs;
        } else {
            d.type = PveDropType::Item;
            for (int id : l.items) {
                if (items != nullptr && items->Find(static_cast<ItemId>(id)) != nullptr) d.items.push_back(static_cast<ItemId>(id));
            }
            if (d.items.empty()) continue;
        }
        out.push_back(std::move(d));
    }
    return out;
}

// The match's view of one v2 item. Stats are copied (bots score items on them, tooltips show them); the effects stay in v2::Data.
ItemDefinition ItemFrom(const v2::ItemDef& item) {
    ItemDefinition d;
    d.id = static_cast<ItemId>(item.id);
    d.name = item.name;
    const v2::Mods& s = item.stats;
    d.stats.maxHp = I(s.Get(v2::Mod::health));
    d.stats.armor = I(s.Get(v2::Mod::armor));
    d.stats.magicResist = I(s.Get(v2::Mod::magicResist));
    d.stats.attackDamage = I(s.Get(v2::Mod::attackDamage));
    d.stats.abilityDamage = I(s.Get(v2::Mod::abilityPower));
    d.stats.attackSpeedPercent = I(s.Get(v2::Mod::attackSpeed));
    d.stats.critChance = I(s.Get(v2::Mod::critChance));
    d.stats.manaRegenMilli = I(s.Get(v2::Mod::manaRegen) * 1000);
    if (item.components.size() == 2) d.components = {static_cast<ItemId>(item.components[0]), static_cast<ItemId>(item.components[1])};
    if (!item.trait.empty()) d.grantsTraits.push_back(item.trait);
    if (item.kind == v2::ItemKind::Consumable) d.use = ItemUse::RemoveAllItems;   // the only v2 consumable is the Item Remover
    d.engineEffects = !item.effects.Empty();
    d.emblem = item.kind == v2::ItemKind::Emblem;
    d.prototype = item.kind == v2::ItemKind::Prototype;
    const v2::Mods effects = item.effects.Flat();
    d.extraBoardSlots = I(effects.Get(v2::Mod::extraBoardSlot));
    d.classCountsTwice = effects.Has(v2::Mod::classCountsTwice);
    return d;
}

}  // namespace

bool BuildV2Catalog(const v2::Data& data, V2Catalog& out, std::string* error) {
    std::vector<ItemDefinition> itemDefs;
    for (const auto& [id, item] : data.items) itemDefs.push_back(ItemFrom(item));
    out.items = ItemDatabase::Create(std::move(itemDefs), error);
    if (!out.items) return false;
    const ItemDatabase* items = out.items.get();

    std::vector<ChampionDefinition> champions, monsters;
    for (const auto& [id, c] : data.champions) (c.monster ? monsters : champions).push_back(Definition(c));
    out.champions = ChampionDatabase::Create(std::move(champions), error);
    if (!out.champions) return false;

    std::vector<TraitDefinition> traits;
    for (const auto& [name, t] : data.traits) {
        if (t.id == 0) continue;
        TraitDefinition d;
        d.id = t.id;
        d.name = t.name;
        d.v2 = true;
        for (int count : t.breakpoints) {
            TraitBreakpoint b;
            b.count = count;
            d.breakpoints.push_back(std::move(b));
        }
        for (std::size_t m = 0; m < t.modules.size(); ++m) {   // Hexagon: module id = 1-based index (TraitProgress::modules)
            TraitModule module;
            module.id = static_cast<std::uint32_t>(m + 1);
            module.name = t.modules[m].name;
            d.modules.push_back(std::move(module));
        }
        traits.push_back(std::move(d));
    }
    out.traits = TraitDatabase::Create(std::move(traits), error);
    if (!out.traits || !ValidateChampionTraits(*out.champions, *out.traits, error) || !ValidateItemTraits(*items, *out.traits, error)) return false;

    std::vector<EncounterDefinition> encounters;
    for (const v2::Encounter& e : data.encounters) {
        EncounterDefinition d;
        d.id = static_cast<std::uint32_t>(e.id);
        d.name = e.name;
        d.stage = e.stage;
        d.round = e.round;
        for (const v2::MonsterPlacement& m : e.units) d.units.push_back(MonsterPlacement{static_cast<ChampionId>(m.monster), m.star, m.x, m.y});
        if (e.hasDrops) d.drops = Drops(e.drops, items);
        d.guaranteed = Drops(e.guaranteedDrops, items);
        encounters.push_back(std::move(d));
    }
    out.encounters = EncounterDatabase::Create(std::move(monsters), std::move(encounters), Drops(data.defaultDrops, items), out.champions.get(),
                                               items, error);
    return out.encounters != nullptr;
}

bool RunV2Fight(const v2::Setup& setup, const std::vector<UnitId>& ids, V2Fight& out, std::string* error) {
    if (setup.data == nullptr || !v2::Simulate(setup, out.log, error)) return false;
    out.combat = Converter(*setup.data, out.log, ids).Run();
    out.winner = out.log.winner == 'A' ? CombatWinner::Home : out.log.winner == 'B' ? CombatWinner::Away : CombatWinner::Draw;
    return true;
}

std::vector<CombatOutcome> V2CombatSimulator::Simulate(const CombatContext& context) {
    std::vector<CombatOutcome> outcomes;
    outcomes.reserve(context.matchups.size());
    std::uint64_t matchupIndex = 0;
    for (const Matchup& matchup : context.matchups) {
        ++matchupIndex;
        CombatOutcome outcome;
        outcome.matchup = matchup;
        v2::Setup setup;
        setup.data = &data_;
        std::vector<UnitId> ids;
        const PlayerId owners[2] = {matchup.home, matchup.away};
        for (int team = 0; team < 2; ++team) {
            std::vector<v2::Placement>& board = team == 0 ? setup.boardA : setup.boardB;
            if (team == 1 && matchup.awayIsMonsters) {
                // PvE: the v2 encounter with that id (player-board coordinates, mirrored like an away board).
                const v2::Encounter* encounter = nullptr;
                for (const v2::Encounter& e : data_.encounters) {
                    if (e.id == static_cast<int>(matchup.encounter)) encounter = &e;
                }
                if (encounter == nullptr) continue;
                UnitId next = kMonsterUnitBase;
                for (const v2::MonsterPlacement& m : encounter->units) {
                    const HexCoord at = BoardToArena(m.x, m.y, ArenaSide::Away);
                    board.push_back(v2::Placement{m.monster, m.star, at.x, at.y, 0, {}, 0});
                    ids.push_back(++next);
                }
                continue;
            }
            const PlayerState* player = context.players.Get(owners[team]);
            if (player == nullptr) continue;
            setup.hasSide[team] = true;
            // Origins.Context: what the fight needs to know about this player's side (contracts' teamMods: not ported yet).
            const TraitProgress& tp = player->Traits();
            v2::SideContext& side = setup.sides[team];
            side.level = player->Level();
            side.seliniPath = tp.seliniPath == SeliniPath::Prosperity ? "Prosperity" : "Enlightenment";
            side.seliniGold = tp.traitGold;
            if (const v2::TraitDef* hexagon = data_.Trait("Hexagon")) {
                for (std::uint32_t m : tp.modules) {
                    if (m >= 1 && m <= hexagon->modules.size()) side.modules.push_back(hexagon->modules[m - 1].id);
                }
            }
            for (const UnitInstance& unit : player->Roster().Units()) {
                if (unit.location != LocationType::Board || unit.champion == nullptr) continue;
                if (data_.Champion(unit.champion->id) == nullptr) continue;   // not a v2 champion (old roster data): it sits out
                const HexCoord at = BoardToArena(unit.x, unit.y, team == 0 ? ArenaSide::Home : ArenaSide::Away);
                std::vector<int> carried;
                for (ItemId item : unit.items) {
                    if (item != 0 && data_.Item(static_cast<int>(item)) != nullptr) carried.push_back(static_cast<int>(item));
                }
                board.push_back(v2::Placement{unit.champion->id, unit.starLevel, at.x, at.y, unit.id, std::move(carried), 0});
                ids.push_back(unit.id);
            }
        }
        if (setup.boardA.empty() && setup.boardB.empty()) {
            outcomes.push_back(std::move(outcome));
            continue;
        }
        setup.seed = context.seed + 0x9E3779B97F4A7C15ull * matchupIndex;
        V2Fight fight;
        if (RunV2Fight(setup, ids, fight)) {
            outcome.winner = fight.winner;
            if (fight.winner == CombatWinner::Home) outcome.winnerSurvivors = fight.combat.survivors[0];
            if (fight.winner == CombatWinner::Away) outcome.winnerSurvivors = fight.combat.survivors[1];
            outcome.log = std::move(fight.combat);
            std::map<UnitId, int> kills;   // Death events by killer: the roster units that started the fight
            for (const v2::Event& e : fight.log.events) {
                if (e.t != v2::EventType::Death || e.killer < 1 || static_cast<std::size_t>(e.killer) > ids.size()) continue;
                const UnitId killer = ids[static_cast<std::size_t>(e.killer - 1)];
                if (killer != kInvalidUnitId && killer < kMonsterUnitBase) kills[killer] += 1;
            }
            outcome.kills.assign(kills.begin(), kills.end());
        }
        outcomes.push_back(std::move(outcome));
    }
    return outcomes;
}

}  // namespace w2f
