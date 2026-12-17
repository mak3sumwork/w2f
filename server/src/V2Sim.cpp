// The v2 combat simulator: a line-by-line port of the Roblox build's engine (w2f-roblox/src/Shared/Engine). Section headers
// name the Luau module each part comes from; when changing a rule, change both or neither (tests/v2_parity compares logs).

#include "w2f/V2Sim.h"

#include <algorithm>
#include <deque>
#include <map>
#include <memory>
#include <optional>
#include <set>

namespace w2f::v2 {

namespace {

// ---- CombatConfig.luau ------------------------------------------------------------------------------------------------
constexpr Num MOVE_TICKS = 15;
constexpr Num REPATH_BACKOFF_TICKS = 8;
constexpr Num OVERTIME_TICK = kOvertimeTick;
constexpr Num HARD_LIMIT_TICK = kHardLimitTick;
constexpr Num OVERTIME_MULTIPLIER = 4;
constexpr Num OVERTIME_HEALING_CUT = 50;
constexpr Num OVERTIME_DAMAGE_RAMP = 10;
constexpr Num DOT_INTERVAL = 30;
constexpr Num TAKEDOWN_TICKS = 90;
constexpr Num RECENT_TICKS = 150;
constexpr Num DASH_TICKS = 6;
constexpr int PIERCE_STEPS = 14;
constexpr Num ATTACK_MANA = 10;
constexpr Num DAMAGE_PER_MANA = 10;
constexpr Num DAMAGE_MANA_CAP = 20;
constexpr Num BASE_AP = 100;
constexpr Num INVENTION_TICKS = 240;
constexpr Num WARD_UNTARGETABLE_TICKS = 30;
constexpr Num CRIT_CHANCE = 0;
constexpr Num CRIT_DAMAGE = 140;
constexpr Num MIN_ATTACK_SPEED = 10;
constexpr Num ATTACK_WINDUP_TICKS = 6;
constexpr Num CAST_WINDUP_TICKS = 9;
constexpr Num PROJECTILE_SPEED_MILLI = 12000;

constexpr Num FOREVER = HARD_LIMIT_TICK + 1;
constexpr Num kHuge = static_cast<Num>(1) << 60;   // math.huge

constexpr int WIDTH = 7;
constexpr int HEIGHT = 8;

// ---- Rng.luau (xoshiro128**, splitmix32 seeding, named streams) --------------------------------------------------------
class Rng {
public:
    explicit Rng(std::uint64_t seed) {
        std::uint32_t state = static_cast<std::uint32_t>(seed & 0xFFFFFFFFu);
        seed_ = state;
        s0_ = Split(state);
        s1_ = Split(state);
        s2_ = Split(state);
        s3_ = Split(state);
        if (s0_ == 0 && s1_ == 0 && s2_ == 0 && s3_ == 0) s0_ = 1;
    }
    Rng Stream(const std::string& name) const {
        std::uint32_t h = seed_ ^ 0x811C9DC5u;
        for (char ch : name) h = (h ^ static_cast<unsigned char>(ch)) * 0x01000193u;
        return Rng(h);
    }
    std::uint32_t NextU32() {
        const std::uint32_t result = Rotl(s1_ * 5u, 7) * 9u;
        const std::uint32_t t = s1_ << 9;
        s2_ ^= s0_;
        s3_ ^= s1_;
        s1_ ^= s2_;
        s0_ ^= s3_;
        s2_ ^= t;
        s3_ = Rotl(s3_, 11);
        return result;
    }
    Num Below(Num n) {
        const std::uint64_t two32 = 4294967296ull;
        const std::uint64_t un = static_cast<std::uint64_t>(n);
        const std::uint64_t limit = two32 - (two32 % un);
        std::uint64_t v = NextU32();
        while (v >= limit) v = NextU32();
        return static_cast<Num>(v % un);
    }
    bool Chance(Num percent) {
        if (percent <= 0) return false;
        if (percent >= 100) return true;
        return Below(100) < percent;
    }

private:
    static std::uint32_t Rotl(std::uint32_t x, int k) { return (x << k) | (x >> (32 - k)); }
    static std::uint32_t Split(std::uint32_t& state) {
        state += 0x9E3779B9u;
        std::uint32_t z = state;
        z = (z ^ (z >> 16)) * 0x85EBCA6Bu;
        z = (z ^ (z >> 13)) * 0xC2B2AE35u;
        return z ^ (z >> 16);
    }
    std::uint32_t s0_ = 0, s1_ = 0, s2_ = 0, s3_ = 0, seed_ = 0;
};

// ---- Hex.luau ----------------------------------------------------------------------------------------------------------
struct Pos {
    int x = 0, y = 0;
};

bool InBounds(Num x, Num y) { return x >= 0 && x < WIDTH && y >= 0 && y < HEIGHT; }

std::vector<Pos> Neighbors(int x, int y) {
    static const int even[6][2] = {{1, 0}, {0, -1}, {-1, -1}, {-1, 0}, {-1, 1}, {0, 1}};
    static const int odd[6][2] = {{1, 0}, {1, -1}, {0, -1}, {-1, 0}, {0, 1}, {1, 1}};
    const int(*o)[2] = (y % 2 != 0) ? odd : even;
    std::vector<Pos> out;
    out.reserve(6);
    for (int i = 0; i < 6; ++i) {
        const int nx = x + o[i][0], ny = y + o[i][1];
        if (InBounds(nx, ny)) out.push_back({nx, ny});
    }
    return out;
}

void ToCube(Num x, Num y, Num& q, Num& r, Num& s) {
    q = x - FloorDiv(y - FloorMod(y, 2), 2);
    r = y;
    s = -q - r;
}
void FromCube(Num q, Num r, Num& x, Num& y) {
    x = q + FloorDiv(r - FloorMod(r, 2), 2);
    y = r;
}

Num Distance(Num ax, Num ay, Num bx, Num by) {
    Num aq, ar, as, bq, br, bs;
    ToCube(ax, ay, aq, ar, as);
    ToCube(bx, by, bq, br, bs);
    return std::max({std::llabs(aq - bq), std::llabs(ar - br), std::llabs(as - bs)});
}

template <typename Blocked>
std::optional<std::vector<Pos>> Path(int sx, int sy, int gx, int gy, Blocked isBlocked) {
    if (sx == gx && sy == gy) return std::vector<Pos>{};
    auto key = [](int x, int y) { return y * WIDTH + x; };
    std::array<int, WIDTH * HEIGHT> cameFrom;
    cameFrom.fill(-2);
    cameFrom[static_cast<std::size_t>(key(sx, sy))] = -1;
    std::vector<Pos> queue{{sx, sy}};
    std::size_t head = 0;
    while (head < queue.size()) {
        const Pos cur = queue[head++];
        for (const Pos& n : Neighbors(cur.x, cur.y)) {
            const int k = key(n.x, n.y);
            if (cameFrom[static_cast<std::size_t>(k)] == -2 && ((n.x == gx && n.y == gy) || !isBlocked(n.x, n.y))) {
                cameFrom[static_cast<std::size_t>(k)] = key(cur.x, cur.y);
                if (n.x == gx && n.y == gy) {
                    std::vector<Pos> path;
                    int at = k;
                    while (at != key(sx, sy)) {
                        path.insert(path.begin(), Pos{at % WIDTH, at / WIDTH});
                        at = cameFrom[static_cast<std::size_t>(at)];
                    }
                    return path;
                }
                queue.push_back(n);
            }
        }
    }
    return std::nullopt;
}

Num RoundDiv(Num n, Num d) { return FloorDiv(2 * n + d, 2 * d); }

std::vector<Pos> Ray(Num ax, Num ay, Num bx, Num by, int steps) {
    const Num d = Distance(ax, ay, bx, by);
    std::vector<Pos> out;
    if (d == 0) return out;
    Num aq, ar, as, bq, br, bs;
    ToCube(ax, ay, aq, ar, as);
    ToCube(bx, by, bq, br, bs);
    for (Num i = 1; i <= steps; ++i) {
        const Num Q = aq * d + (bq - aq) * i, R = ar * d + (br - ar) * i, S = as * d + (bs - as) * i;
        Num q = RoundDiv(Q, d), r = RoundDiv(R, d), s = RoundDiv(S, d);
        const Num eq = std::llabs(q * d - Q), er = std::llabs(r * d - R), es = std::llabs(s * d - S);
        if (eq >= er && eq >= es) {
            q = -r - s;
        } else if (er >= es) {
            r = -q - s;
        }
        Num x, y;
        FromCube(q, r, x, y);
        out.push_back({static_cast<int>(x), static_cast<int>(y)});
    }
    return out;
}

Pos Behind(Num ax, Num ay, Num bx, Num by) {
    const Num d = Distance(ax, ay, bx, by);
    return Ray(ax, ay, bx, by, static_cast<int>(d + 1))[static_cast<std::size_t>(d)];
}

std::vector<Pos> Cone(int x, int y, int tx, int ty, Num length) {
    std::vector<Pos> out;
    if (x == tx && y == ty) return out;
    const Pos first = Ray(x, y, tx, ty, 1)[0];
    Num oq, orr, os, fq, fr, fs;
    ToCube(x, y, oq, orr, os);
    ToCube(first.x, first.y, fq, fr, fs);
    const Num dq = fq - oq, dr = fr - orr;
    for (int hy = 0; hy < HEIGHT; ++hy) {
        for (int hx = 0; hx < WIDTH; ++hx) {
            const Num k = Distance(x, y, hx, hy);
            if (k >= 1 && k <= length) {
                Num axX, axY;
                FromCube(oq + dq * k, orr + dr * k, axX, axY);
                if (Distance(hx, hy, axX, axY) <= k - 1) out.push_back({hx, hy});
            }
        }
    }
    return out;
}

template <typename Blocked>
std::optional<Pos> NearestFree(int x, int y, Blocked isBlocked) {
    std::optional<Pos> best;
    Num bestDist = kHuge;
    for (int hy = 0; hy < HEIGHT; ++hy) {
        for (int hx = 0; hx < WIDTH; ++hx) {
            if (!isBlocked(hx, hy)) {
                const Num d = Distance(x, y, hx, hy);
                if (d < bestDist) {
                    best = Pos{hx, hy};
                    bestDist = d;
                }
            }
        }
    }
    return best;
}

// ---- Types.luau --------------------------------------------------------------------------------------------------------
struct DuelReward {
    int unit = 0;
    Num healPercent = 0;
    Num attackDamage = 0;
};

struct Status {
    StatusKind kind = StatusKind::Stun;
    Num amount = 0;
    Num expires = 0;
    int source = 0;
    std::string key;
    bool hasAttacks = false;
    Num attacks = 0;
    bool hasPenalty = false;
    Num penalty = 0;
    bool hasReward = false;
    DuelReward reward;
    Num value = 0;
};

struct Burst {
    int source = 0;
    Num amount = 0;
    Num radius = 0;
    DamageType damageType = DamageType::Magic;
};

struct Shield {
    Num amount = 0;
    Num expires = 0;
    bool hasKey = false;
    std::string key;
    bool hasCap = false;
    Num cap = 0;
    Num absorbed = 0;
    bool hasBurst = false;
    Burst burst;
};

struct Dot {
    std::string key;
    int source = 0;
    DamageType damageType = DamageType::Magic;
    Num per = 0, remainder = 0, ticksLeft = 0, nextTick = 0;
    std::string visual;
    Num total = 0, duration = 0;
    bool jumps = false;
    Num healPercent = 0, convertPercent = 0;
};

struct Dealt {
    Num tick = 0;
    int target = 0;
    Num amount = 0;
};

struct Return {
    int source = 0;
    Num damage = 0;
    DamageType damageType = DamageType::Magic;
    Num executeBelow = 0;
};

struct Unit {
    int id = 0;
    int side = 0;   // 0 = A, 1 = B
    std::int64_t champion = 0;
    std::string name;
    int star = 1;
    int x = 0, y = 0;
    Num hp = 0, maxHp = 0, ad = 0, baseAd = 0, armor = 0, mr = 0, ap = 0;
    Num attackSpeed = 0, attackSpeedBonus = 0, range = 1;
    Num mana = 0, manaMax = 0, manaRegen = 0, manaFraction = 0;
    Num critChance = 0, critDamage = 0;
    Mods mods;
    int startRow = 0;
    Num attackCount = 0, attackStacks = 0;
    int streakTarget = 0;
    Num streakCount = 0;
    std::map<int, Num> recentHits;
    bool lastStandingDone = false;
    const Ability* ability = nullptr;
    int target = 0;
    Num attackReady = 0, castUntil = 0, moveUntil = 0, pathRetry = 0;
    Num damageTaken = 0;
    std::vector<Shield> shields;
    std::vector<Status> statuses;
    std::vector<Dot> dots;
    bool dead = false;
    int lastHitBy = 0;
    std::deque<Dealt> dealt;
    bool hasReviveAt = false;
    Num reviveAt = 0;
    bool revived = false;
    std::vector<std::string> traits;
    Num casts = 0;
    Num adjacentBonus = 0;
    const ChampionDef* def = nullptr;
    bool summon = false;
    bool out = false;
    Num outUntil = 0;
    bool hasBack = false;
    Return back;
    int pilot = 0;
    bool flagCcBreak = false, flagDive = false, flagHeartbreak = false, flagLastBeat = false, flagAmbush = false;
    std::map<std::string, Num> stacks;
    Num attacksTaken = 0;
    std::set<int> dodged;
    std::set<int> rescued;
    std::map<int, Num> marks;
    Num charges = 0;
    Num spellBonus = 0;
    bool hasSurfaceAt = false;
    Num surfaceAt = 0;
    bool plant = false;
    Num totalDealt = 0;

    bool HasTrait(const std::string& t) const { return std::find(traits.begin(), traits.end(), t) != traits.end(); }
};

struct Zone {
    int x = 0, y = 0;
    Num radius = 0;
};

struct Pending {
    Num at = 0;
    int caster = 0;
    const Ability* ability = nullptr;
    const Effect* effect = nullptr;
    Num strength = 100;
    Num wave = 1;
    std::map<int, Num> bonus;
    Num cast = 0;
    bool channel = false;
    bool hasZone = false;
    Zone zone;
};

struct Trap {
    int x = 0, y = 0;
    int side = 0;
    int source = 0;
    Num armAt = 0, expires = 0, damage = 0;
    DamageType damageType = DamageType::Physical;
    Num root = 0;
};

struct Sanctuary {
    int x = 0, y = 0;
    int side = 0;
    int source = 0;
    Num expires = 0, reduction = 0, heal = 0;
};

struct Recast {
    Num at = 0;
    int unit = 0;
    const Ability* ability = nullptr;
    Num strength = 100;
    std::string name;
    const std::vector<Effect>* effects = nullptr;
};

struct Echo {
    int unit = 0;
    Num expires = 0;
    Num strength = 100;
    Num range = 1;
    const std::vector<Effect>* fallback = nullptr;
    const Ability* ability = nullptr;
};

struct Invention {
    Num fires = 0;
    std::vector<const ModuleDef*> modules;
};

struct Copy {
    std::string name;
    const std::vector<Effect>* effects = nullptr;
};

struct Cast {
    Num strength = 100;
    bool killed = false;
    std::vector<int> previous;
    bool hasZone = false;
    Zone zone;
    bool copy = false;
};

struct Declaration {
    enum class Kind : std::uint8_t { Attack, Move, Cast } kind = Kind::Attack;
    int unit = 0;
    int target = 0;
    int toX = 0, toY = 0;
    Num windup = 0, flight = 0;
};

const std::vector<Effect> kNoEffects;

char SideChar(int side) { return side == 0 ? 'A' : 'B'; }

bool IsCrowdControl(StatusKind k) { return k == StatusKind::Stun || k == StatusKind::Root || k == StatusKind::Taunt; }

// ---- The simulator ----------------------------------------------------------------------------------------------------
class Sim {
public:
    Sim(const Setup& setup) : setup_(setup), data_(*setup.data), rng_(Rng(setup.seed).Stream("combat")) {}

    bool Run(Log& log, std::string* error);

private:
    const Setup& setup_;
    const Data& data_;
    Num tick_ = 0;
    std::deque<Unit> units_;
    std::array<int, WIDTH * HEIGHT> grid_{};
    Rng rng_;
    std::vector<Event> events_;
    bool overtime_ = false;
    Num deaths_[2] = {0, 0};
    Num teamMaxHp_[2] = {0, 0};
    Num rallies_[2] = {0, 0};
    std::vector<Pending> pending_;
    std::vector<Trap> traps_;
    std::vector<Sanctuary> sanctuaries_;
    std::vector<Recast> recasts_;
    std::vector<Echo> echoes_;
    bool hasInvention_[2] = {false, false};
    Invention inventions_[2];
    std::deque<ChampionDef> ownedDefs_;   // summons' champion definitions
    std::map<int, std::vector<int>> items_;
    std::map<int, std::int64_t> refs_;

    // ---- helpers
    Unit& U(int id) { return units_[static_cast<std::size_t>(id - 1)]; }
    bool Valid(int id) const { return id >= 1 && static_cast<std::size_t>(id) <= units_.size(); }
    static int Key(int x, int y) { return y * WIDTH + x; }
    int& Grid(int x, int y) { return grid_[static_cast<std::size_t>(Key(x, y))]; }
    Num SpeedFactor() const { return overtime_ ? OVERTIME_MULTIPLIER : 1; }
    int T() const { return static_cast<int>(tick_); }

    void Emit(Event e) { events_.push_back(std::move(e)); }
    Event Ev(EventType t) {
        Event e;
        e.t = t;
        e.tick = T();
        return e;
    }
    void EvMana(int unit, Num mana) {
        Event e = Ev(EventType::Mana);
        e.unit = unit;
        e.mana = mana;
        Emit(std::move(e));
    }
    void EvStatus(int source, int target, StatusKind kind, Num duration, Num amount) {
        Event e = Ev(EventType::Status);
        e.source = source;
        e.target = target;
        e.name = StatusName(kind);
        e.duration = duration;
        e.amount = amount;
        Emit(std::move(e));
    }
    void EvPassive(int unit, const std::string& name) {
        Event e = Ev(EventType::Passive);
        e.unit = unit;
        e.name = name;
        Emit(std::move(e));
    }
    void EvArea(int unit, int x, int y, Num radius, const std::string& name) {
        Event e = Ev(EventType::Area);
        e.unit = unit;
        e.x = x;
        e.y = y;
        e.radius = radius;
        e.name = name;
        Emit(std::move(e));
    }
    void EvDash(int unit, int fromX, int fromY, int toX, int toY) {
        Event e = Ev(EventType::Dash);
        e.unit = unit;
        e.fromX = fromX;
        e.fromY = fromY;
        e.toX = toX;
        e.toY = toY;
        e.duration = DASH_TICKS;
        Emit(std::move(e));
    }
    void EvZone(Num tick, int unit, int x, int y, Num radius, Num lands) {
        Event e = Ev(EventType::Zone);
        e.tick = static_cast<int>(tick);
        e.unit = unit;
        e.x = x;
        e.y = y;
        e.radius = radius;
        e.lands = lands;
        Emit(std::move(e));
    }

    // ---- Unit.luau
    static bool IsAlive(const Unit& u) { return u.hp > 0; }
    static bool InFight(const Unit& u) { return u.hp > 0 && !u.out; }

    static Num StatusSum(const Unit& u, StatusKind k) {
        Num total = 0;
        for (const Status& s : u.statuses) {
            if (s.kind == k) total += s.amount;
        }
        return total;
    }
    static Num StatusMax(const Unit& u, StatusKind k) {
        Num best = 0;
        for (const Status& s : u.statuses) {
            if (s.kind == k && s.amount > best) best = s.amount;
        }
        return best;
    }
    static bool HasStatus(const Unit& u, StatusKind k) {
        for (const Status& s : u.statuses) {
            if (s.kind == k) return true;
        }
        return false;
    }
    static const Status* FirstStatus(const Unit& u, StatusKind k) {
        for (const Status& s : u.statuses) {
            if (s.kind == k) return &s;
        }
        return nullptr;
    }
    static Status& ApplyStatus(Unit& u, StatusKind kind, Num amount, Num expires, int source, const std::string& key,
                               bool hasAttacks = false, Num attacks = 0) {
        for (Status& s : u.statuses) {
            if (s.kind == kind && s.key == key) {
                s.amount = amount;
                s.expires = expires;
                s.source = source;
                s.hasAttacks = hasAttacks;
                s.attacks = attacks;
                return s;
            }
        }
        Status s;
        s.kind = kind;
        s.amount = amount;
        s.expires = expires;
        s.source = source;
        s.key = key;
        s.hasAttacks = hasAttacks;
        s.attacks = attacks;
        u.statuses.push_back(std::move(s));
        return u.statuses.back();
    }
    static void RemoveStatus(Unit& u, StatusKind kind) {
        u.statuses.erase(std::remove_if(u.statuses.begin(), u.statuses.end(), [&](const Status& s) { return s.kind == kind; }),
                         u.statuses.end());
    }
    static void CountAttack(Unit& u) {
        for (std::size_t i = u.statuses.size(); i-- > 0;) {
            Status& s = u.statuses[i];
            if (s.hasAttacks) {
                s.attacks -= 1;
                if (s.attacks <= 0) u.statuses.erase(u.statuses.begin() + static_cast<std::ptrdiff_t>(i));
            }
        }
    }
    static void ExpireStatuses(Unit& u, Num tick) {
        for (std::size_t i = u.statuses.size(); i-- > 0;) {
            if (u.statuses[i].expires <= tick) u.statuses.erase(u.statuses.begin() + static_cast<std::ptrdiff_t>(i));
        }
    }

    static Num Armor(const Unit& u) {
        const Num flat = u.armor + StatusSum(u, StatusKind::Armor);
        return std::max<Num>(0, PercentOf(flat, 100 + StatusSum(u, StatusKind::ArmorPercent)));
    }
    static Num MagicResist(const Unit& u) {
        const Num flat = u.mr + StatusSum(u, StatusKind::MagicResist);
        return std::max<Num>(0, PercentOf(flat, 100 + StatusSum(u, StatusKind::MagicResistPercent)));
    }
    static Num AbilityPower(const Unit& u) { return std::max<Num>(0, u.ap + StatusSum(u, StatusKind::AbilityPower)); }
    static Num AttackDamage(const Unit& u) { return std::max<Num>(0, PercentOf(u.ad, 100 + StatusSum(u, StatusKind::AttackDamage))); }

    static void Bake(Unit& u) {
        const Mods& m = u.mods;
        u.maxHp = PercentOf(u.maxHp + m.Get(Mod::health), 100 + m.Get(Mod::healthPercent));
        u.hp = u.maxHp;
        u.ad = PercentOf(u.ad + m.Get(Mod::attackDamage), 100 + m.Get(Mod::attackDamagePercent));
        u.armor = PercentOf(u.armor + m.Get(Mod::armor), 100 + m.Get(Mod::armorPercent));
        u.mr = PercentOf(u.mr + m.Get(Mod::magicResist), 100 + m.Get(Mod::magicResistPercent));
        u.ap += m.Get(Mod::abilityPower);
        u.attackSpeedBonus += m.Get(Mod::attackSpeed);
        u.critChance += m.Get(Mod::critChance);
        u.range += m.Get(Mod::rangeBonus);
        u.critDamage += m.Get(Mod::critDamage);
        if (u.manaMax > 0) {
            u.manaMax += m.Get(Mod::maxMana);
            u.manaRegen += m.Get(Mod::manaRegen);
        }
    }
    static Num StackAttackSpeed(const Unit& u) { return u.attackStacks * u.mods.Get(Mod::attackSpeedPerAttack); }
    static bool StacksFull(const Unit& u) {
        const Num max = u.mods.Get(Mod::attackStacksMax);
        return max > 0 && u.attackStacks >= max;
    }
    static bool Critable(const Unit& u) { return !u.mods.Has(Mod::critImmune); }
    static Num CritAmount(const Unit& u, Num amount) { return PercentOf(amount, u.critDamage); }
    static Num AttackInterval(const Unit& u, bool overtime) {
        const Num bonus = StatusSum(u, StatusKind::AttackSpeed) + u.attackSpeedBonus + StackAttackSpeed(u);
        Num speed = PercentOf(u.attackSpeed, 100 + bonus);
        speed = std::max(MIN_ATTACK_SPEED, speed);
        Num interval = FloorDiv(kTicksPerSecond * 100, speed);
        if (overtime) interval = std::max<Num>(1, FloorDiv(interval, OVERTIME_MULTIPLIER));
        return interval;
    }
    static Num MoveTicks(bool overtime) { return overtime ? std::max<Num>(1, FloorDiv(MOVE_TICKS, OVERTIME_MULTIPLIER)) : MOVE_TICKS; }
    static bool CanAct(const Unit& u) { return !HasStatus(u, StatusKind::Stun); }
    static bool CanMove(const Unit& u) { return !HasStatus(u, StatusKind::Stun) && !HasStatus(u, StatusKind::Root); }

    Unit NewUnit(int id, int side, const ChampionDef* def, int star, int x, int y) {
        Unit u;
        if (!def->passive.Empty()) u.mods.Add(def->passive.AtStar(star));
        u.id = id;
        u.side = side;
        u.champion = def->id;
        u.name = def->name;
        u.star = star;
        u.x = x;
        u.y = y;
        u.hp = AtStar(def->hp, star);
        u.maxHp = u.hp;
        u.ad = AtStar(def->ad, star);
        u.baseAd = u.ad;
        u.armor = def->armor;
        u.mr = def->mr;
        u.ap = BASE_AP;
        u.attackSpeed = def->attackSpeed;
        u.range = def->range;
        u.mana = def->manaStart;
        u.manaMax = def->manaMax;
        u.critChance = CRIT_CHANCE;
        u.critDamage = CRIT_DAMAGE;
        u.startRow = y;
        u.ability = def->ability.get();
        u.traits = def->traits;
        u.def = def;
        u.plant = def->special == Special::Plant;
        return u;
    }

    UnitInfo Info(const Unit& u) const {
        UnitInfo i;
        i.id = u.id;
        i.side = SideChar(u.side);
        i.champion = u.champion;
        i.name = u.name;
        i.star = u.star;
        i.x = u.x;
        i.y = u.y;
        i.hp = u.hp;
        i.maxHp = u.maxHp;
        i.mana = u.mana;
        i.manaMax = u.manaMax;
        i.range = u.range;
        i.manaRegen = u.manaRegen;
        return i;
    }

    // ---- Targeting.luau
    static bool CanBeTargeted(const Unit& u) { return u.hp > 0 && !u.out && !HasStatus(u, StatusKind::Untargetable); }

    std::vector<int> Living(int side, bool wantSame) {
        std::vector<int> out;
        for (const Unit& u : units_) {
            if ((u.side == side) == wantSame) {
                if ((wantSame && u.hp > 0 && !u.out) || (!wantSame && CanBeTargeted(u))) out.push_back(u.id);
            }
        }
        return out;
    }
    std::vector<int> Within(const std::vector<int>& list, Num x, Num y, Num radius) {
        std::vector<int> out;
        for (int id : list) {
            const Unit& u = U(id);
            if (Distance(x, y, u.x, u.y) <= radius) out.push_back(id);
        }
        return out;
    }
    Num RecentDamage(const Unit& source, int target) {
        Num total = 0;
        for (const Dealt& d : source.dealt) {
            if (tick_ - d.tick < RECENT_TICKS && (target == 0 || d.target == target)) total += d.amount;
        }
        return total;
    }
    int DensestCentre(const Unit& caster, Num radius) {
        const std::vector<int> enemies = Living(caster.side, false);
        int best = 0;
        std::size_t bestCount = 0;
        for (int id : enemies) {
            const Unit& e = U(id);
            const std::size_t n = Within(enemies, e.x, e.y, radius).size();
            if (n > bestCount) {
                best = id;
                bestCount = n;
            }
        }
        return best;
    }
    int CurrentTarget(const Unit& caster) {
        if (caster.target != 0 && CanBeTargeted(U(caster.target))) return caster.target;
        return 0;
    }
    static std::vector<int> Take(std::vector<int> list, const TargetSpec& spec) {
        if (!spec.hasCount || static_cast<std::size_t>(std::max(0, spec.count)) >= list.size()) return list;
        list.resize(static_cast<std::size_t>(std::max(0, spec.count)));
        return list;
    }
    int Nearest(const Unit& unit) {
        int best = 0;
        Num bestDist = kHuge;
        for (const Unit& u : units_) {
            if (u.side != unit.side && CanBeTargeted(u)) {
                const Num d = Distance(unit.x, unit.y, u.x, u.y);
                if (d < bestDist) {
                    best = u.id;
                    bestDist = d;
                }
            }
        }
        return best;
    }
    int NearestInRange(const Unit& unit) {
        const int best = Nearest(unit);
        if (best != 0 && Distance(unit.x, unit.y, U(best).x, U(best).y) <= unit.range) return best;
        return 0;
    }

    std::vector<int> Select(int casterId, const TargetSpec& spec) {
        Unit& caster = U(casterId);
        switch (spec.kind) {
            case TargetKind::Self:
                if (caster.hp > 0) return {caster.id};
                return {};
            case TargetKind::CurrentTarget: {
                const int t = CurrentTarget(caster);
                if (t != 0) return {t};
                return {};
            }
            case TargetKind::AllEnemies: return Living(caster.side, false);
            case TargetKind::AllAllies: return Living(caster.side, true);
            case TargetKind::AdjacentEnemies: {
                std::vector<int> out;
                for (int id : Living(caster.side, false)) {
                    if (Distance(caster.x, caster.y, U(id).x, U(id).y) == 1) out.push_back(id);
                }
                return out;
            }
            case TargetKind::LowestHpEnemy:
            case TargetKind::HighestHpEnemy: {
                std::vector<int> list = Living(caster.side, false);
                const bool lowest = spec.kind == TargetKind::LowestHpEnemy;
                std::sort(list.begin(), list.end(), [&](int a, int b) {
                    const Unit& ua = U(a);
                    const Unit& ub = U(b);
                    if (ua.hp != ub.hp) return lowest ? ua.hp < ub.hp : ua.hp > ub.hp;
                    return a < b;
                });
                if (list.size() > 1) list.resize(1);
                return list;
            }
            case TargetKind::LowestHpAllies: {
                std::vector<int> list = Living(caster.side, true);
                std::sort(list.begin(), list.end(), [&](int a, int b) {
                    if (U(a).hp != U(b).hp) return U(a).hp < U(b).hp;
                    return a < b;
                });
                return Take(std::move(list), spec);
            }
            case TargetKind::NearestEnemies: {
                std::vector<int> list = Living(caster.side, false);
                std::sort(list.begin(), list.end(), [&](int a, int b) {
                    const Num da = Distance(caster.x, caster.y, U(a).x, U(a).y);
                    const Num db = Distance(caster.x, caster.y, U(b).x, U(b).y);
                    if (da != db) return da < db;
                    return a < b;
                });
                return Take(std::move(list), spec);
            }
            case TargetKind::EnemiesWithin: return Within(Living(caster.side, false), caster.x, caster.y, spec.RadiusOr(1));
            case TargetKind::AroundTarget: {
                const int t = CurrentTarget(caster);
                if (t == 0) return {};
                std::vector<int> out;
                for (int id : Within(Living(caster.side, false), U(t).x, U(t).y, spec.RadiusOr(1))) {
                    if (id != t) out.push_back(id);
                }
                return out;
            }
            case TargetKind::DensestEnemyArea: {
                const int centre = DensestCentre(caster, spec.RadiusOr(1));
                if (centre == 0) return {};
                return Within(Living(caster.side, false), U(centre).x, U(centre).y, spec.RadiusOr(1));
            }
            case TargetKind::PierceLine: {
                const int t = CurrentTarget(caster);
                if (t == 0) return {};
                std::vector<int> out{t};
                const Num d = Distance(caster.x, caster.y, U(t).x, U(t).y);
                const std::vector<int> enemies = Living(caster.side, false);
                const Num reach = spec.hasRadius ? d + spec.radius : PIERCE_STEPS;
                const std::vector<Pos> ray = Ray(caster.x, caster.y, U(t).x, U(t).y, PIERCE_STEPS);
                for (std::size_t k = 0; k < ray.size(); ++k) {
                    const Num i = static_cast<Num>(k) + 1;
                    const Pos& p = ray[k];
                    if (i > reach) break;
                    if (i > d) {
                        if (!InBounds(p.x, p.y)) break;
                        for (int id : enemies) {
                            if (U(id).x == p.x && U(id).y == p.y) out.push_back(id);
                        }
                    }
                }
                return out;
            }
            case TargetKind::Cone: {
                const int t = CurrentTarget(caster);
                if (t == 0) return {};
                std::set<int> hexes;
                for (const Pos& p : Cone(caster.x, caster.y, U(t).x, U(t).y, spec.RadiusOr(1))) hexes.insert(Key(p.x, p.y));
                std::vector<int> out;
                for (int id : Living(caster.side, false)) {
                    if (hexes.count(Key(U(id).x, U(id).y)) != 0) out.push_back(id);
                }
                return out;
            }
            case TargetKind::TopDamageAlly: {
                int best = 0;
                Num bestDamage = -1;
                for (int id : Living(caster.side, true)) {
                    if (id != caster.id) {
                        const Num dealt = RecentDamage(U(id), 0);
                        if (dealt > bestDamage) {
                            best = id;
                            bestDamage = dealt;
                        }
                    }
                }
                if (best != 0) return {best};
                return {};
            }
            case TargetKind::TopDamageEnemy: {
                int best = 0;
                for (int id : Living(caster.side, false)) {
                    if (best == 0 || U(id).totalDealt > U(best).totalDealt) best = id;
                }
                if (best != 0) return {best};
                return {};
            }
            case TargetKind::FarthestEnemy: {
                int best = 0;
                Num bestDist = -1;
                for (int id : Living(caster.side, false)) {
                    const Num d = Distance(caster.x, caster.y, U(id).x, U(id).y);
                    if (d > bestDist) {
                        best = id;
                        bestDist = d;
                    }
                }
                if (best != 0) return {best};
                return {};
            }
            case TargetKind::TargetAndNearest: {
                const int t = CurrentTarget(caster);
                if (t == 0) return {};
                std::vector<int> others;
                for (int id : Living(caster.side, false)) {
                    if (id != t) others.push_back(id);
                }
                const Unit& tu = U(t);
                std::sort(others.begin(), others.end(), [&](int a, int b) {
                    const Num da = Distance(tu.x, tu.y, U(a).x, U(a).y);
                    const Num db = Distance(tu.x, tu.y, U(b).x, U(b).y);
                    if (da != db) return da < db;
                    return a < b;
                });
                std::vector<int> out{t};
                const Num want = (spec.hasCount ? spec.count : 1) - 1;
                for (Num i = 0; i < std::min<Num>(static_cast<Num>(others.size()), want); ++i) out.push_back(others[static_cast<std::size_t>(i)]);
                return out;
            }
            case TargetKind::RandomEnemy: {
                const std::vector<int> list = Living(caster.side, false);
                if (list.empty()) return {};
                return {list[static_cast<std::size_t>(rng_.Below(static_cast<Num>(list.size())))]};
            }
            case TargetKind::StrongestEnemies: {
                std::vector<int> list = Living(caster.side, false);
                auto power = [&](int id) {
                    const ChampionDef* def = data_.Champion(U(id).champion);
                    return (def ? def->cost : 0) * U(id).star;
                };
                std::sort(list.begin(), list.end(), [&](int a, int b) {
                    const Num pa = power(a), pb = power(b);
                    if (pa != pb) return pa > pb;
                    if (U(a).hp != U(b).hp) return U(a).hp > U(b).hp;
                    return a < b;
                });
                return Take(std::move(list), spec);
            }
            case TargetKind::RowAllies: {
                std::vector<int> out;
                for (int id : Living(caster.side, true)) {
                    if (id != caster.id && U(id).y == caster.y) out.push_back(id);
                }
                return out;
            }
            case TargetKind::BestLine: {
                const std::vector<int> enemies = Living(caster.side, false);
                std::vector<int> best;
                for (int through : enemies) {
                    std::vector<int> line;
                    for (const Pos& p : Ray(caster.x, caster.y, U(through).x, U(through).y, PIERCE_STEPS)) {
                        if (!InBounds(p.x, p.y)) break;
                        for (int id : enemies) {
                            if (U(id).x == p.x && U(id).y == p.y && std::find(line.begin(), line.end(), id) == line.end()) line.push_back(id);
                        }
                    }
                    if (line.size() > best.size()) best = line;
                }
                std::reverse(best.begin(), best.end());
                return best;
            }
            case TargetKind::DensestEnemyAreas: {
                const std::vector<int> enemies = Living(caster.side, false);
                const Num radius = spec.RadiusOr(1);
                std::vector<int> ranked = enemies;
                std::map<int, std::size_t> size;
                for (int id : enemies) size[id] = Within(enemies, U(id).x, U(id).y, radius).size();
                std::sort(ranked.begin(), ranked.end(), [&](int a, int b) {
                    if (size[a] != size[b]) return size[a] > size[b];
                    return a < b;
                });
                std::vector<int> out;
                const std::size_t n = std::min<std::size_t>(static_cast<std::size_t>(spec.hasCount ? spec.count : 1), ranked.size());
                for (std::size_t i = 0; i < n; ++i) {
                    for (int id : Within(enemies, U(ranked[i]).x, U(ranked[i]).y, radius)) {
                        if (std::find(out.begin(), out.end(), id) == out.end()) out.push_back(id);
                    }
                }
                std::sort(out.begin(), out.end());
                return out;
            }
            case TargetKind::Previous:
            case TargetKind::ZoneEnemies:
            case TargetKind::ZoneAllies: return {};   // resolved by the cast (Targets)
        }
        return {};
    }

    static bool Anchored(TargetKind k) {
        return k == TargetKind::CurrentTarget || k == TargetKind::AroundTarget || k == TargetKind::PierceLine || k == TargetKind::Cone ||
               k == TargetKind::TargetAndNearest;
    }
    static bool IsArea(TargetKind k) { return k == TargetKind::EnemiesWithin || k == TargetKind::AroundTarget || k == TargetKind::DensestEnemyArea; }

    // ---- Control.luau
    bool Immune(const Unit& u) {
        for (const Status& st : u.statuses) {
            if (st.kind == StatusKind::CcImmune && Valid(st.source) && U(st.source).hp > 0) return true;
        }
        return false;
    }
    // kind: nullopt = a displacement.
    bool Shrugs(const Unit& source, const Unit& target, std::optional<StatusKind> kind) {
        if (source.side == target.side || (kind.has_value() && !IsCrowdControl(*kind))) return false;
        return Immune(target);
    }
    void Interrupt(Unit& u, bool force) {
        const Ability* ability = u.ability;
        if (ability == nullptr || tick_ > u.castUntil) return;
        if (!force && !(ability->channel && ability->interruptible)) return;
        u.castUntil = tick_ - 1;
        EvPassive(u.id, "Interrupted");
        if (force && u.manaMax > 0) {
            u.mana = std::max(u.mana, FloorDiv(u.manaMax, 2));
            EvMana(u.id, u.mana);
        }
    }
    void CrowdControlled(const Unit& source, Unit& target) {
        if (source.side == target.side) return;
        const Num speed = target.mods.Get(Mod::ccBreakAttackSpeed);
        if (speed > 0 && !target.flagCcBreak) {
            target.flagCcBreak = true;
            ApplyStatus(target, StatusKind::CcImmune, 0, FOREVER, target.id, "ccBreak");
            ApplyStatus(target, StatusKind::AttackSpeed, speed, FOREVER, target.id, "ccBreak");
            EvPassive(target.id, "Unstoppable");
            EvStatus(target.id, target.id, StatusKind::AttackSpeed, FOREVER - tick_, speed);
        }
    }
    bool Movable(const Unit& source, Unit& target) {
        if (source.side == target.side) return true;
        if (Immune(target)) return false;
        const Num stack = target.mods.Get(Mod::unmovable);
        if (stack > 0) {
            const Num total = target.stacks["unmovable"] + stack;
            target.stacks["unmovable"] = total;
            ApplyStatus(target, StatusKind::Armor, total, FOREVER, target.id, "unmovable");
            ApplyStatus(target, StatusKind::MagicResist, total, FOREVER, target.id, "unmovable");
            EvPassive(target.id, "Unmovable");
            return false;
        }
        return true;
    }
    bool Displace(const Unit& source, Unit& target) {
        if (!Movable(source, target)) return false;
        if (source.side != target.side) {
            Interrupt(target, false);
            CrowdControlled(source, target);
        }
        return true;
    }
    bool ControlApply(const Unit& source, Unit& target, StatusKind kind, Num duration, const std::string& statusKey, bool knockUp) {
        if (target.hp <= 0 || Shrugs(source, target, kind)) return false;
        if (knockUp && !Movable(source, target)) return false;
        ApplyStatus(target, kind, 0, tick_ + duration, source.id, statusKey);
        EvStatus(source.id, target.id, kind, duration, 0);
        if (source.side != target.side) {
            if (kind == StatusKind::Stun) Interrupt(target, false);
            CrowdControlled(source, target);
        }
        return true;
    }

    // ---- Damage.luau
    void GainMana(Unit& unit, Num amount) {
        if (unit.manaMax <= 0 || unit.hp <= 0 || amount <= 0) return;
        const Num n = std::min(unit.manaMax, unit.mana + amount);
        if (n != unit.mana) {
            unit.mana = n;
            EvMana(unit.id, n);
        }
    }
    Num SuddenDeathRamp() const {
        if (!overtime_ || tick_ <= OVERTIME_TICK) return 0;
        return FloorDiv(tick_ - OVERTIME_TICK, kTicksPerSecond) * OVERTIME_DAMAGE_RAMP;
    }
    Num SuddenDeathHealing(Num amount) const {
        if (!overtime_) return amount;
        return PercentOf(amount, 100 - OVERTIME_HEALING_CUT);
    }
    void ApplyDamageMana() {
        for (Unit& u : units_) {
            const Num taken = u.damageTaken;
            if (taken > 0) {
                u.damageTaken = 0;
                if (tick_ >= u.castUntil) GainMana(u, std::min(DAMAGE_MANA_CAP, FloorDiv(taken, DAMAGE_PER_MANA)));
            }
        }
    }
    static bool AbilityCause(const std::string& c) { return c == "Spell" || c == "DoT" || c == "Burst" || c == "Trap"; }
    static bool BehindGuard(const Unit& guard, const Unit& u) {
        const int backRow = guard.side == 0 ? guard.y - 1 : guard.y + 1;
        return u.y == backRow && Distance(guard.x, guard.y, u.x, u.y) == 1;
    }
    Num DamageReduction(const Unit& target, const std::string& cause) {
        Num reduction = 0;
        if (AbilityCause(cause)) reduction += target.mods.Get(Mod::spellReduction);
        for (const Unit& u : units_) {
            if (u.id != target.id && u.side == target.side && InFight(u)) {
                const Num guard = u.mods.Get(Mod::guardBehind);
                if (guard > 0 && BehindGuard(u, target)) {
                    reduction += guard;
                    break;
                }
            }
        }
        for (const Sanctuary& place : sanctuaries_) {
            if (place.side == target.side && tick_ < place.expires && Distance(place.x, place.y, target.x, target.y) <= 1) {
                reduction += place.reduction;
                break;
            }
        }
        const Num withAllies = target.mods.Get(Mod::damageReductionWithAllies);
        if (withAllies > 0) {
            for (const Unit& u : units_) {
                if (u.id != target.id && u.side == target.side && u.hp > 0) {
                    reduction += withAllies;
                    break;
                }
            }
        }
        if (StacksFull(target)) reduction += target.mods.Get(Mod::fullStacksDamageReduction);
        return std::min<Num>(100, reduction);
    }
    static bool ExecutingCause(const std::string& c) { return c == "Attack" || c == "Spell" || c == "TwinShot"; }
    static bool ReflectedCause(const std::string& c) { return c == "Attack" || c == "TwinShot"; }

    void RecordDealt(Unit& source, const Unit& target, Num amount) {
        if (amount <= 0) return;
        while (!source.dealt.empty() && tick_ - source.dealt.front().tick >= RECENT_TICKS) source.dealt.pop_front();
        source.dealt.push_back({tick_, target.id, amount});
        source.totalDealt += amount;
    }
    void BurstShield(int holderId, const Shield& shield) {
        Unit& holder = U(holderId);
        if (!shield.hasBurst || holder.hp <= 0) return;
        const Burst& b = shield.burst;
        EvArea(holder.id, holder.x, holder.y, b.radius, "Burst");
        const Num amount = b.amount + shield.absorbed;
        for (std::size_t i = 0; i < units_.size(); ++i) {
            Unit& e = units_[i];
            if (e.side != holder.side && e.hp > 0 && Distance(holder.x, holder.y, e.x, e.y) <= b.radius) {
                Deal(holder.id, e.id, amount, b.damageType, "Burst");
            }
        }
    }
    void Ward(Unit& holder) {
        const Status* wardP = FirstStatus(holder, StatusKind::DeathWard);
        if (wardP == nullptr) return;
        const Status ward = *wardP;
        RemoveStatus(holder, StatusKind::DeathWard);
        EvPassive(holder.id, "Saved");
        const Num untilTick = tick_ + WARD_UNTARGETABLE_TICKS;
        ApplyStatus(holder, StatusKind::Untargetable, 0, untilTick, ward.source, "deathWard");
        EvStatus(ward.source, holder.id, StatusKind::Untargetable, WARD_UNTARGETABLE_TICKS, 0);
        const int healer = Valid(ward.source) ? ward.source : holder.id;
        Heal(healer, holder.id, PercentOf(holder.maxHp, ward.amount));
    }
    bool HoldsOn(Unit& u) {
        if (HasStatus(u, StatusKind::Undying)) return true;
        const Num ticks = u.mods.Get(Mod::lastBeatTicks);
        if (ticks <= 0 || u.flagLastBeat) return false;
        u.flagLastBeat = true;
        const Num speed = u.mods.Get(Mod::lastBeatAttackSpeed);
        ApplyStatus(u, StatusKind::Undying, 0, tick_ + ticks, u.id, "lastBeat");
        ApplyStatus(u, StatusKind::AttackSpeed, speed, tick_ + ticks, u.id, "lastBeat");
        EvPassive(u.id, "Last beat");
        EvStatus(u.id, u.id, StatusKind::Undying, ticks, 0);
        return true;
    }
    bool Execute(int sourceId, int targetId) {
        Unit& target = U(targetId);
        const Unit& source = U(sourceId);
        if (target.hp <= 0) return false;
        const bool saved = HasStatus(target, StatusKind::DeathWard);
        const bool holds = !saved && HoldsOn(target);
        const Num rest = (saved || holds) ? target.hp - 1 : target.hp;
        target.hp -= rest;
        target.lastHitBy = source.id;
        if (source.side != target.side) target.recentHits[source.id] = tick_;
        Event e = Ev(EventType::Damage);
        e.source = source.id;
        e.target = target.id;
        e.amount = rest;
        e.absorbed = 0;
        e.damageType = DamageType::True;
        e.name = "Execute";
        e.hp = target.hp;
        Emit(std::move(e));
        if (saved) Ward(target);
        return target.hp <= 0;
    }
    std::optional<Pos> FreeBeside(const Unit& anchor, const Unit& u) {
        std::optional<Pos> best;
        Num bestDist = kHuge;
        for (const Pos& n : Neighbors(anchor.x, anchor.y)) {
            if (Grid(n.x, n.y) == 0) {
                const Num d = Distance(u.x, u.y, n.x, n.y);
                if (d < bestDist) {
                    best = n;
                    bestDist = d;
                }
            }
        }
        return best;
    }
    static bool Crossed(const Unit& u, Num before, Num percent) {
        return percent > 0 && before * 100 >= percent * u.maxHp && u.hp * 100 < percent * u.maxHp;
    }
    void Thresholds(int targetId, Num before) {
        Unit& target = U(targetId);
        if (target.hp <= 0 || target.hp >= before) return;
        if (!target.flagDive && Crossed(target, before, target.mods.Get(Mod::diveBelow))) {
            target.flagDive = true;
            const Num ticks = target.mods.Get(Mod::diveTicks);
            ApplyStatus(target, StatusKind::Untargetable, 0, tick_ + ticks, target.id, "dive");
            EvPassive(target.id, "Dive");
            EvStatus(target.id, target.id, StatusKind::Untargetable, ticks, 0);
            Heal(target.id, target.id, PercentOf(target.maxHp, target.mods.Get(Mod::diveHeal)));
            target.hasSurfaceAt = true;
            target.surfaceAt = tick_ + ticks;
        }
        if (!target.flagHeartbreak && Crossed(target, before, target.mods.Get(Mod::heartbreakBelow))) {
            target.flagHeartbreak = true;
            const Num speed = target.mods.Get(Mod::heartbreakAttackSpeed);
            ApplyStatus(target, StatusKind::AttackSpeed, speed, FOREVER, target.id, "heartbreak");
            target.mods.Put(Mod::omnivamp, target.mods.Get(Mod::heartbreakOmnivamp));
            EvPassive(target.id, "Heartbreak");
            EvStatus(target.id, target.id, StatusKind::AttackSpeed, FOREVER - tick_, speed);
        }
        for (std::size_t i = 0; i < units_.size(); ++i) {
            Unit& r = units_[i];
            if (r.id != target.id && r.side == target.side && InFight(r) && r.rescued.count(target.id) == 0) {
                const Num below = r.mods.Get(Mod::rescueBelow);
                if (below > 0 && Crossed(target, before, below) && Distance(r.x, r.y, target.x, target.y) <= r.mods.Get(Mod::rescueRange)) {
                    r.rescued.insert(target.id);
                    EvPassive(r.id, "Rescue");
                    if (Distance(r.x, r.y, target.x, target.y) > 1) {
                        const std::optional<Pos> spot = FreeBeside(r, target);
                        if (spot) {
                            Grid(target.x, target.y) = 0;
                            EvDash(target.id, target.x, target.y, spot->x, spot->y);
                            target.x = spot->x;
                            target.y = spot->y;
                            Grid(spot->x, spot->y) = target.id;
                        }
                    }
                    const Num shield = PercentOf(r.maxHp, r.mods.Get(Mod::rescueShieldPercent));
                    GrantShield(r.id, target.id, shield, tick_ + r.mods.Get(Mod::rescueShieldTicks));
                    return;
                }
            }
        }
    }
    void HitByAbility(int sourceId, int targetId, Num hit) {
        Unit& target = U(targetId);
        if (target.hp <= 0) return;
        GainMana(target, target.mods.Get(Mod::manaWhenHitBySpell));
        const Num shieldPercent = target.mods.Get(Mod::spellShieldPercent);
        if (shieldPercent > 0) {
            GrantShield(target.id, target.id, PercentOf(hit, shieldPercent), tick_ + target.mods.Get(Mod::spellShieldTicks));
            target.ap += target.mods.Get(Mod::apWhenHitBySpell);
        }
        Unit& source = U(sourceId);
        const Num pull = source.mods.Get(Mod::spellPullRadius);
        if (pull > 0) {
            for (std::size_t i = 0; i < units_.size(); ++i) {
                Unit& e = units_[i];
                const Num d = Distance(target.x, target.y, e.x, e.y);
                if (e.id != target.id && e.side == target.side && InFight(e) && d >= 2 && d <= pull + 1) {
                    std::optional<Pos> best;
                    for (const Pos& n : Neighbors(e.x, e.y)) {
                        if (!best && Grid(n.x, n.y) == 0 && Distance(target.x, target.y, n.x, n.y) < d) best = n;
                    }
                    if (best && Displace(source, e)) {
                        Grid(e.x, e.y) = 0;
                        EvDash(e.id, e.x, e.y, best->x, best->y);
                        e.x = best->x;
                        e.y = best->y;
                        Grid(best->x, best->y) = e.id;
                    }
                }
            }
        }
        const Num mrShred = source.mods.Get(Mod::spellMrShred);
        if (mrShred > 0) {
            const Num ticks = source.mods.Get(Mod::spellMrShredTicks);
            ApplyStatus(target, StatusKind::MagicResistPercent, -mrShred, tick_ + ticks, source.id, std::to_string(source.id) + ":mrShred");
        }
        const Num shred = source.mods.Get(Mod::spellShred);
        if (shred > 0) {
            const std::string stackKey = std::to_string(source.id) + ":shred";
            const Num stacks = std::min(target.stacks[stackKey] + 1, source.mods.Get(Mod::spellShredMax));
            target.stacks[stackKey] = stacks;
            ApplyStatus(target, StatusKind::MagicResist, -shred * stacks, FOREVER, source.id, stackKey);
        }
    }
    void CritLanded(int sourceId, int targetId) {
        Unit& source = U(sourceId);
        Unit& target = U(targetId);
        if (source.mods.Has(Mod::critInterrupt)) Interrupt(target, true);
        const Num shred = source.mods.Get(Mod::critShred);
        if (shred > 0) {
            const std::string stackKey = std::to_string(source.id) + ":shatter";
            const Num total = target.stacks[stackKey] + shred;
            target.stacks[stackKey] = total;
            ApplyStatus(target, StatusKind::Armor, -total, FOREVER, source.id, stackKey);
        }
        const Num markTicks = source.mods.Get(Mod::critMarkTicks);
        if (markTicks > 0) {
            const Num amp = source.mods.Get(Mod::critMarkAmp);
            ApplyStatus(target, StatusKind::Marked, amp, tick_ + markTicks, source.id, std::to_string(source.id) + ":mark");
            EvStatus(source.id, target.id, StatusKind::Marked, markTicks, amp);
        }
    }
    Num Land(int sourceId, int targetId, Num remaining, Num raw, DamageType damageType, const std::string& cause, bool crit) {
        Unit& target = U(targetId);
        Num absorbed = 0;
        std::vector<Shield> broken;
        const bool pierce = sourceId != 0 && U(sourceId).side != target.side && U(sourceId).mods.Has(Mod::ignoreShields);
        while (remaining > 0 && !target.shields.empty() && !pierce) {
            Shield& shield = target.shields.front();
            const Num take = std::min(shield.amount, remaining);
            shield.amount -= take;
            shield.absorbed += take;
            remaining -= take;
            absorbed += take;
            if (shield.amount <= 0) {
                broken.push_back(shield);
                target.shields.erase(target.shields.begin());
            }
        }
        Num lost = std::min(remaining, target.hp);
        const bool saved = lost >= target.hp && HasStatus(target, StatusKind::DeathWard);
        if (saved || (lost >= target.hp && HoldsOn(target))) lost = target.hp - 1;
        target.hp -= lost;
        if (sourceId != 0) {
            Unit& source = U(sourceId);
            target.lastHitBy = source.id;
            if (source.side != target.side) {
                target.recentHits[source.id] = tick_;
                RecordDealt(source, target, lost + absorbed);
            }
        }
        Event e = Ev(EventType::Damage);
        e.source = sourceId;
        e.target = target.id;
        e.amount = lost;
        e.absorbed = absorbed;
        e.damageType = damageType;
        e.name = cause;
        e.hp = target.hp;
        e.crit = crit;
        Emit(std::move(e));
        if (target.manaMax > 0) target.damageTaken += raw;
        const Num shieldMana = target.mods.Get(Mod::manaOnShieldBreak);
        if (!broken.empty() && shieldMana > 0) GainMana(target, static_cast<Num>(broken.size()) * shieldMana);
        if (saved) Ward(target);
        const Num selfHeal = StatusMax(target, StatusKind::DamageHeal);
        if (selfHeal > 0 && lost > 0 && target.hp > 0) Heal(target.id, target.id, PercentOf(lost, selfHeal));
        for (const Shield& shield : broken) BurstShield(targetId, shield);
        return lost;
    }

    std::vector<Status> LinksOf(const Unit& u) {
        std::vector<Status> out;
        for (const Status& st : u.statuses) {
            if (st.kind == StatusKind::Link) out.push_back(st);
        }
        return out;
    }
    static bool HasLink(const Unit& u, const std::string& key) {
        for (const Status& st : u.statuses) {
            if (st.kind == StatusKind::Link && st.key == key) return true;
        }
        return false;
    }

    Num Deal(int sourceId, int targetId, Num amount, DamageType damageType, const std::string& cause, bool crit = false, Num armorPen = 0) {
        Unit& target = U(targetId);
        if (target.hp <= 0 || amount <= 0 || target.out) return 0;
        const bool enemy = sourceId != 0 && U(sourceId).side != target.side;
        const Num parry = target.mods.Get(Mod::parryEvery);
        if (sourceId != 0 && enemy && cause == "Attack" && parry > 0) {
            target.attacksTaken += 1;
            if (FloorMod(target.attacksTaken, parry) == 0) {
                EvPassive(target.id, "Parry");
                if (U(sourceId).hp > 0) Deal(target.id, sourceId, AttackDamage(target), DamageType::Physical, "Riposte");
                return 0;
            }
        }
        if (sourceId != 0 && enemy) {
            const Unit& source = U(sourceId);
            Num amp = source.mods.Get(Mod::damageAmp);
            for (const Status& st : target.statuses) {
                if (st.kind == StatusKind::Marked && st.source != source.id && Valid(st.source)) {
                    if (U(st.source).side == source.side) amp += st.amount;
                }
            }
            const Num far = source.mods.Get(Mod::farDistance);
            if (far > 0 && (cause == "Attack" || cause == "TwinShot") && Distance(source.x, source.y, target.x, target.y) >= far) {
                amp += source.mods.Get(Mod::farDamage);
            }
            if (cause == "Spell" && MagicResist(target) <= 0) amp += source.mods.Get(Mod::zeroResistBonus);
            if (amp > 0) amount = PercentOf(amount, 100 + amp);
            const Num perDeath = source.mods.Get(Mod::damagePerEnemyDeath);
            if (perDeath > 0) amount = PercentOf(amount, 100 + perDeath * deaths_[target.side]);
            const Status* duel = FirstStatus(source, StatusKind::Duel);
            if (duel) {
                amount = duel->source == target.id ? PercentOf(amount, 100 + duel->amount)
                                                   : PercentOf(amount, 100 - (duel->hasPenalty ? duel->penalty : 0));
            }
        }
        const Num ramp = SuddenDeathRamp();
        if (ramp > 0) amount = PercentOf(amount, 100 + ramp);
        Num remaining = amount;
        const Num kept = 100 - armorPen;
        if (damageType == DamageType::Physical) {
            remaining = FloorDiv(amount * 100, 100 + PercentOf(Armor(target), kept));
        } else if (damageType == DamageType::Magic) {
            remaining = FloorDiv(amount * 100, 100 + PercentOf(MagicResist(target), kept));
        }
        remaining = std::max<Num>(1, remaining);
        const Num reduction = DamageReduction(target, cause);
        if (reduction > 0) remaining = PercentOf(remaining, 100 - reduction);

        if (const Status* tetherP = FirstStatus(target, StatusKind::Tether)) {
            const Status tether = *tetherP;
            if (Valid(tether.source) && tether.source != target.id && U(tether.source).hp > 0) {
                const Num share = PercentOf(remaining, tether.amount);
                if (share > 0) {
                    remaining -= share;
                    Land(sourceId, tether.source, share, PercentOf(amount, tether.amount), damageType, "Tether", crit);
                }
            }
        }

        const Num mitigated = remaining;
        const Num before = target.hp;
        Num lost = Land(sourceId, targetId, remaining, amount, damageType, cause, crit);
        if (sourceId != 0 && enemy) {
            if (cause == "Spell") HitByAbility(sourceId, targetId, mitigated);
            if (crit) CritLanded(sourceId, targetId);
        }
        Thresholds(targetId, before);
        if (sourceId != 0 && enemy && mitigated > 0) {
            const bool echoable = cause != "Soul" && cause != "Mutation";
            const Num echo = echoable ? U(sourceId).mods.Get(Mod::soulEcho) : 0;
            if (echo > 0 && U(targetId).hp > 0) Deal(sourceId, targetId, PercentOf(mitigated, echo), DamageType::Magic, "Soul");
            const Num extra = echoable ? U(sourceId).mods.Get(Mod::trueDamagePercent) : 0;
            if (extra > 0 && U(targetId).hp > 0) Deal(sourceId, targetId, PercentOf(mitigated, extra), DamageType::True, "Mutation");
        }
        if (sourceId != 0 && U(sourceId).side != U(targetId).side && U(sourceId).hp > 0) {
            const Num vamp = U(sourceId).mods.Get(Mod::omnivamp);
            if (vamp > 0) Heal(sourceId, sourceId, PercentOf(mitigated, vamp));
        }
        if (sourceId != 0 && ExecutingCause(cause) && U(targetId).hp > 0) {
            const Num below = U(sourceId).mods.Get(Mod::executeBelow);
            Unit& t = U(targetId);
            if (below > 0 && t.hp * 100 < below * t.maxHp) {
                const Num rest = t.hp;
                if (Execute(sourceId, targetId)) lost += rest;
            }
        }
        if (sourceId != 0 && ReflectedCause(cause) && U(sourceId).hp > 0) {
            const Num reflect = StatusMax(U(targetId), StatusKind::Reflect);
            if (reflect > 0) Deal(targetId, sourceId, PercentOf(mitigated, reflect), DamageType::Magic, "Reflect");
        }
        if (cause != "Link") {
            for (const Status& link : LinksOf(U(targetId))) {
                const Num share = PercentOf(mitigated, link.amount);
                if (share > 0) {
                    for (std::size_t i = 0; i < units_.size(); ++i) {
                        Unit& u = units_[i];
                        if (u.id != targetId && u.hp > 0 && HasLink(u, link.key)) Deal(sourceId, u.id, share, DamageType::True, "Link");
                    }
                }
            }
        }
        return lost;
    }

    bool Heartbroken(const Unit& source, const Unit& target) const {
        return target.flagHeartbreak && source.id != target.id && source.side == target.side;
    }
    // Returns (healed, overheal).
    std::pair<Num, Num> Heal(int sourceId, int targetId, Num amount) {
        Unit& target = U(targetId);
        const Unit& source = U(sourceId);
        amount = SuddenDeathHealing(PercentOf(amount, 100 + target.mods.Get(Mod::healingReceived)));
        if (target.hp <= 0 || amount <= 0 || target.mods.Has(Mod::noHeal) || Heartbroken(source, target)) return {0, 0};
        const Num wound = std::min<Num>(100, StatusMax(target, StatusKind::Wound));
        const Num effective = PercentOf(amount, 100 - wound);
        const Num healed = std::min(effective, target.maxHp - target.hp);
        if (healed > 0) {
            target.hp += healed;
            Event e = Ev(EventType::Heal);
            e.source = source.id;
            e.target = target.id;
            e.amount = healed;
            e.hp = target.hp;
            Emit(std::move(e));
        }
        return {std::max<Num>(0, healed), effective - std::max<Num>(0, healed)};
    }

    struct ShieldOptions {
        bool hasKey = false;
        std::string key;
        bool hasCap = false;
        Num cap = 0;
        bool hasBurst = false;
        Burst burst;
        bool raw = false;
    };
    void GrantShield(int sourceId, int targetId, Num amount, Num expires) { GrantShield(sourceId, targetId, amount, expires, ShieldOptions{}); }
    void GrantShield(int sourceId, int targetId, Num amount, Num expires, const ShieldOptions& o) {
        Unit& target = U(targetId);
        const Unit& source = U(sourceId);
        if (!o.raw) amount = SuddenDeathHealing(PercentOf(amount, 100 + target.mods.Get(Mod::shieldingReceived)));
        if (target.hp <= 0 || amount <= 0 || Heartbroken(source, target)) return;
        if (o.hasKey) {
            for (Shield& shield : target.shields) {
                if (shield.hasKey && shield.key == o.key) {
                    const Num added = o.hasCap ? std::min(amount, o.cap - shield.amount) : amount;
                    if (added > 0) {
                        shield.amount += added;
                        Event e = Ev(EventType::Shield);
                        e.source = source.id;
                        e.target = target.id;
                        e.amount = added;
                        e.expires = shield.expires;
                        Emit(std::move(e));
                    }
                    return;
                }
            }
            if (o.hasCap) amount = std::min(amount, o.cap);
        }
        Shield s;
        s.amount = amount;
        s.expires = expires;
        s.hasKey = o.hasKey;
        s.key = o.key;
        s.hasCap = o.hasCap;
        s.cap = o.cap;
        s.hasBurst = o.hasBurst;
        s.burst = o.burst;
        target.shields.push_back(s);
        Event e = Ev(EventType::Shield);
        e.source = source.id;
        e.target = target.id;
        e.amount = amount;
        e.expires = expires;
        Emit(std::move(e));
    }
    void ExpireShields(int unitId) {
        Unit& unit = U(unitId);
        std::vector<Shield> expired;
        for (std::size_t i = unit.shields.size(); i-- > 0;) {
            if (unit.shields[i].expires <= tick_) {
                expired.insert(expired.begin(), unit.shields[i]);
                unit.shields.erase(unit.shields.begin() + static_cast<std::ptrdiff_t>(i));
            }
        }
        for (const Shield& s : expired) BurstShield(unitId, s);
    }

    // ---- Ability.luau
    static Num AmountOf(const Unit& caster, const Value& value, const Cast& cast) { return PercentOf(AtStar(value, caster.star), cast.strength); }
    static Num DurationOf(const Unit& caster, const Effect& effect) { return AtStar(effect.duration, caster.star); }
    static Num Scaled(const Unit& caster, DamageType damageType, Num amount) {
        if (damageType == DamageType::Magic) {
            amount = PercentOf(amount, AbilityPower(caster));
        } else if (damageType == DamageType::Physical && caster.baseAd > 0) {
            amount = MulDiv(amount, AttackDamage(caster), caster.baseAd);
        }
        return PercentOf(amount, 100 + caster.mods.Get(Mod::abilityDamage) + caster.spellBonus);
    }

    void Jump(Unit& u, int x, int y) {
        if (x == u.x && y == u.y) return;
        Grid(u.x, u.y) = 0;
        EvDash(u.id, u.x, u.y, x, y);
        u.x = x;
        u.y = y;
        Grid(x, y) = u.id;
    }
    auto BlockedFor(int selfId) {
        return [this, selfId](int x, int y) {
            const int at = Grid(x, y);
            return at != 0 && at != selfId;
        };
    }
    void JumpBehind(int uId, int targetId) {
        Unit& u = U(uId);
        const Unit& target = U(targetId);
        const Pos behind = Behind(u.x, u.y, target.x, target.y);
        const std::optional<Pos> spot = NearestFree(behind.x, behind.y, BlockedFor(u.id));
        if (spot) Jump(u, spot->x, spot->y);
    }
    std::optional<Pos> BesideTarget(const Unit& u, const Unit& t) {
        std::optional<Pos> best;
        Num bestDist = kHuge;
        for (const Pos& n : Neighbors(t.x, t.y)) {
            const int at = Grid(n.x, n.y);
            if (at == 0 || at == u.id) {
                const Num d = Distance(u.x, u.y, n.x, n.y);
                if (d < bestDist) {
                    best = n;
                    bestDist = d;
                }
            }
        }
        return best;
    }
    void AllyStrike(int casterId, const Effect& effect, int tId) {
        if (U(tId).hp <= 0) return;
        const Unit& caster = U(casterId);
        for (std::size_t i = 0; i < units_.size(); ++i) {
            Unit& ally = units_[i];
            if (ally.id != caster.id && ally.side == caster.side && ally.champion == effect.allyStrike && InFight(ally)) {
                const Unit& t = U(tId);
                if (Distance(ally.x, ally.y, t.x, t.y) > 1) {
                    const std::optional<Pos> spot = BesideTarget(ally, t);
                    if (spot) Jump(ally, spot->x, spot->y);
                }
                const Num amount = PercentOf(AttackDamage(ally), effect.hasAllyStrikePercent ? effect.allyStrikePercent : 100);
                Deal(ally.id, tId, amount, DamageType::Physical, "AllyStrike");
                return;
            }
        }
    }
    void Hit(int casterId, const Effect& effect, const std::vector<int>& targets, const Cast& cast, const std::map<int, Num>& bonus) {
        const Unit& caster = U(casterId);
        const DamageType damageType = effect.hasDamageType ? effect.damageType : DamageType::Physical;
        Num amount = Scaled(caster, damageType, AmountOf(caster, effect.amount, cast));
        const bool canCrit = effect.canCrit || caster.mods.Has(Mod::abilityCrit);
        for (std::size_t i = 0; i < targets.size(); ++i) {
            const int tId = targets[i];
            auto b = bonus.find(tId);
            const Num thisAmount = PercentOf(amount, 100 + (b == bonus.end() ? 0 : b->second));
            const bool crit = canCrit && U(tId).hp > 0 && rng_.Chance(U(casterId).critChance) && Critable(U(tId));
            const Num dealt = crit ? CritAmount(U(casterId), thisAmount) : thisAmount;
            Deal(casterId, tId, dealt, damageType, "Spell", crit, effect.armorPen);
            if (effect.allyStrike != 0) AllyStrike(casterId, effect, tId);
            if (effect.hasGrowth) amount = PercentOf(amount, 100 + effect.growth);
            if (effect.hasFalloff && i == 0) amount = PercentOf(amount, effect.falloff);
        }
    }
    bool Channelling(int casterId, Num castNumber) {
        const Unit& caster = U(casterId);
        return InFight(caster) && caster.casts == castNumber && tick_ <= caster.castUntil;
    }
    void Wave(const Pending& p) {
        const Effect& effect = *p.effect;
        if (p.channel && !Channelling(p.caster, p.cast)) return;
        const std::vector<int> targets = Select(p.caster, effect.target);
        if (!targets.empty()) {
            if (IsArea(effect.target.kind)) {
                const int centre = effect.target.kind == TargetKind::DensestEnemyArea ? DensestCentre(U(p.caster), effect.target.RadiusOr(1)) : 0;
                const int at = centre != 0 ? centre : targets[0];
                EvArea(p.caster, U(at).x, U(at).y, effect.target.RadiusOr(0), p.ability->name);
            }
            Cast c;
            c.strength = p.strength;
            Hit(p.caster, effect, targets, c, p.bonus);
        }
        if (p.wave < effect.waves) {
            std::map<int, Num> nextBonus;
            for (int t : targets) {
                auto b = p.bonus.find(t);
                nextBonus[t] = (b == p.bonus.end() ? 0 : b->second) + effect.waveBonus;
            }
            Pending following;
            following.at = tick_ + (effect.hasWaveInterval ? effect.waveInterval : 1);
            following.caster = p.caster;
            following.ability = p.ability;
            following.effect = p.effect;
            following.strength = p.strength;
            following.wave = p.wave + 1;
            following.bonus = std::move(nextBonus);
            following.cast = p.cast;
            following.channel = p.channel;
            pending_.push_back(std::move(following));
        }
    }

    void GrowMaxHealth(Unit& u, Num percent, Num expires, int source, const std::string& statusKey) {
        for (Status& st : u.statuses) {
            if (st.kind == StatusKind::HealthPercent && st.key == statusKey) ShrinkMaxHealth(u, st);
        }
        const Num added = PercentOf(u.maxHp, percent);
        Status& st = ApplyStatus(u, StatusKind::HealthPercent, percent, expires, source, statusKey);
        st.value = added;
        u.maxHp += added;
        u.hp += added;
        Event e = Ev(EventType::MaxHp);
        e.unit = u.id;
        e.maxHp = u.maxHp;
        e.hp = u.hp;
        Emit(std::move(e));
    }
    void ShrinkMaxHealth(Unit& u, Status& st) {
        const Num added = st.value;
        st.value = 0;
        if (added <= 0) return;
        u.maxHp -= added;
        u.hp = std::max<Num>(1, std::min(u.hp, u.maxHp));
        Event e = Ev(EventType::MaxHp);
        e.unit = u.id;
        e.maxHp = u.maxHp;
        e.hp = u.hp;
        Emit(std::move(e));
    }
    void StartDot(int sourceId, int targetId, const std::string& dotKey, DamageType damageType, Num total, Num duration, const std::string& visual,
                  bool jumps, Num healPercent, Num convertPercent) {
        Unit& target = U(targetId);
        const Num payouts = std::max<Num>(1, FloorDiv(duration, DOT_INTERVAL));
        const Num per = FloorDiv(total, payouts);
        for (std::size_t i = target.dots.size(); i-- > 0;) {
            if (target.dots[i].key == dotKey) target.dots.erase(target.dots.begin() + static_cast<std::ptrdiff_t>(i));
        }
        Dot d;
        d.key = dotKey;
        d.source = sourceId;
        d.damageType = damageType;
        d.per = per;
        d.remainder = total - per * payouts;
        d.ticksLeft = payouts;
        d.nextTick = tick_ + DOT_INTERVAL;
        d.visual = visual;
        d.total = total;
        d.duration = duration;
        d.jumps = jumps;
        d.healPercent = healPercent;
        d.convertPercent = convertPercent;
        target.dots.push_back(std::move(d));
        Event e = Ev(EventType::Dot);
        e.source = sourceId;
        e.target = targetId;
        e.name = visual;
        e.damageType = damageType;
        e.total = total;
        e.duration = payouts * DOT_INTERVAL;
        Emit(std::move(e));
    }

    void HandleEffect(int casterId, const Ability& ability, const Effect& effect, const std::vector<int>& targets, Cast& cast) {
        switch (effect.type) {
            case EffectType::Damage: {
                if (effect.waves > 1) {
                    Pending p;
                    p.at = tick_;
                    p.caster = casterId;
                    p.ability = &ability;
                    p.effect = &effect;
                    p.strength = cast.strength;
                    p.wave = 1;
                    p.cast = U(casterId).casts;
                    p.channel = ability.channel && !cast.copy;
                    Wave(p);
                } else {
                    Hit(casterId, effect, targets, cast, {});
                }
                return;
            }
            case EffectType::Shield: {
                const Unit& caster = U(casterId);
                Num amount = AmountOf(caster, effect.amount, cast);
                if (effect.hasHealthPercent) amount += PercentOf(caster.maxHp, AmountOf(caster, effect.healthPercent, cast));
                const Num expires = tick_ + DurationOf(caster, effect);
                ShieldOptions o;
                if (effect.hasBurst) {
                    o.hasBurst = true;
                    o.burst.source = caster.id;
                    o.burst.damageType = effect.burstType;
                    o.burst.amount = Scaled(caster, effect.burstType, AmountOf(caster, effect.burstDamage, cast));
                    o.burst.radius = effect.burstRadius;
                }
                for (int t : targets) GrantShield(casterId, t, amount, expires, o);
                return;
            }
            case EffectType::Heal: {
                for (int t : targets) {
                    const Unit& caster = U(casterId);
                    const Num amount = effect.hasHealthPercent ? PercentOf(U(t).maxHp, AmountOf(caster, effect.healthPercent, cast))
                                                               : AmountOf(caster, effect.amount, cast);
                    const Num overheal = Heal(casterId, t, amount).second;
                    if (effect.hasOverheal && overheal > 0) {
                        ShieldOptions o;
                        o.raw = true;
                        GrantShield(casterId, t, overheal, tick_ + effect.overhealShield, o);
                    }
                }
                return;
            }
            case EffectType::Status: {
                Unit& caster = U(casterId);
                const StatusKind kind = effect.status;
                Num duration = DurationOf(caster, effect);
                if (effect.hasStepDamage) {
                    const Num recent = RecentDamage(caster, caster.target);
                    duration += FloorDiv(recent, effect.stepDamage) * effect.stepDuration;
                    if (effect.hasMaxDuration) duration = std::min(duration, effect.maxDuration);
                }
                if (effect.hasDurationPercent) duration = PercentOf(duration, effect.durationPercent);
                const Num expires = (effect.hasAttacks && duration == 0) ? HARD_LIMIT_TICK + 1 : tick_ + duration;
                const Num amount = effect.hasAmount ? AmountOf(caster, effect.amount, cast) : 0;
                for (int tId : targets) {
                    Unit& t = U(tId);
                    const std::string statusKey = std::to_string(caster.id) + ":" + ability.name + ":" + StatusName(kind);
                    if (t.hp <= 0) continue;
                    if (IsCrowdControl(kind)) {
                        ControlApply(U(casterId), t, kind, expires - tick_, statusKey, effect.knockUp);
                    } else {
                        if (kind == StatusKind::HealthPercent) {
                            GrowMaxHealth(t, amount, expires, caster.id, statusKey);
                        } else {
                            ApplyStatus(t, kind, amount, expires, caster.id, statusKey, effect.hasAttacks, effect.attacks);
                        }
                        EvStatus(caster.id, t.id, kind, expires - tick_, amount);
                    }
                }
                return;
            }
            case EffectType::DoT: {
                const Unit& caster = U(casterId);
                const DamageType damageType = effect.hasDamageType ? effect.damageType : DamageType::Magic;
                Num total = effect.hasAmount ? Scaled(caster, damageType, AmountOf(caster, effect.amount, cast)) : 0;
                const Num seconds = FloorDiv(DurationOf(caster, effect), DOT_INTERVAL);
                for (int t : targets) {
                    if (effect.hasHealthPercent) total = PercentOf(U(t).maxHp, AmountOf(U(casterId), effect.healthPercent, cast) * seconds);
                    if (U(t).hp > 0) {
                        StartDot(casterId, t, std::to_string(casterId) + ":" + ability.name, damageType, total, DurationOf(U(casterId), effect),
                                 effect.hasVisual ? effect.visual : "Burn", effect.jumps, effect.healPercent,
                                 effect.hasConvert ? AtStar(effect.convertPercent, U(casterId).star) : 0);
                    }
                }
                return;
            }
            case EffectType::Dash: {
                if (!targets.empty() && U(casterId).hp > 0) JumpBehind(casterId, targets[0]);
                return;
            }
            case EffectType::Blink: {
                if (targets.empty() || U(casterId).hp <= 0) return;
                Unit& caster = U(casterId);
                const Unit& t = U(targets[0]);
                caster.target = t.id;
                if (Distance(caster.x, caster.y, t.x, t.y) == 1) return;
                const std::optional<Pos> best = BesideTarget(caster, t);
                if (best) Jump(caster, best->x, best->y);
                return;
            }
            case EffectType::Steal: {
                const Num percent = AmountOf(U(casterId), effect.amount, cast);
                for (int tId : targets) {
                    if (U(tId).hp > 0) {
                        for (const std::string& stat : effect.stats) {
                            Unit& from = U(tId);
                            Unit& to = U(casterId);
                            Num* f = nullptr;
                            Num* t = nullptr;
                            if (stat == "AttackDamage") {
                                f = &from.ad;
                                t = &to.ad;
                            } else if (stat == "Armor") {
                                f = &from.armor;
                                t = &to.armor;
                            } else if (stat == "MagicResist") {
                                f = &from.mr;
                                t = &to.mr;
                            } else {
                                continue;
                            }
                            const Num taken = PercentOf(*f, percent);
                            if (taken > 0) {
                                *f -= taken;
                                *t += taken;
                                Event e = Ev(EventType::Steal);
                                e.source = casterId;
                                e.target = tId;
                                e.name = stat;
                                e.amount = taken;
                                Emit(std::move(e));
                            }
                        }
                    }
                }
                return;
            }
            case EffectType::Knockback: {
                const Num push = effect.hasRange ? effect.range : 1;
                for (int tId : targets) {
                    Unit& t = U(tId);
                    if (t.hp > 0 && InFight(t)) {
                        const Unit& caster = U(casterId);
                        const Num d = Distance(caster.x, caster.y, t.x, t.y);
                        std::optional<Pos> to;
                        for (const Pos& p : Ray(caster.x, caster.y, t.x, t.y, static_cast<int>(d + push))) {
                            const Num step = Distance(caster.x, caster.y, p.x, p.y);
                            if (step > d) {
                                if (!InBounds(p.x, p.y) || Grid(p.x, p.y) != 0) break;
                                to = p;
                            }
                        }
                        if (to && Displace(U(casterId), t)) {
                            Grid(t.x, t.y) = 0;
                            EvDash(t.id, t.x, t.y, to->x, to->y);
                            t.x = to->x;
                            t.y = to->y;
                            Grid(t.x, t.y) = t.id;
                        }
                    }
                }
                return;
            }
            case EffectType::Swap: {
                if (targets.empty() || U(casterId).hp <= 0) return;
                Unit& t = U(targets[0]);
                Unit& caster = U(casterId);
                if (!Displace(caster, t)) return;
                Event e = Ev(EventType::Swap);
                e.unit = caster.id;
                e.x = caster.x;
                e.y = caster.y;
                e.other = t.id;
                e.otherX = t.x;
                e.otherY = t.y;
                Emit(std::move(e));
                std::swap(caster.x, t.x);
                std::swap(caster.y, t.y);
                Grid(caster.x, caster.y) = caster.id;
                Grid(t.x, t.y) = t.id;
                return;
            }
            case EffectType::ManaSteal: {
                const Num amount = AmountOf(U(casterId), effect.amount, cast);
                Num stolen = 0;
                for (int tId : targets) {
                    Unit& t = U(tId);
                    const Num taken = std::min(t.mana, amount);
                    if (taken > 0 && t.hp > 0) {
                        t.mana -= taken;
                        stolen += taken;
                        EvMana(t.id, t.mana);
                        Event e = Ev(EventType::Steal);
                        e.source = casterId;
                        e.target = t.id;
                        e.name = "Mana";
                        e.amount = taken;
                        Emit(std::move(e));
                    }
                }
                int best = 0;
                Num bestShare = -1;
                const Unit& caster = U(casterId);
                for (const Unit& u : units_) {
                    if (u.id != caster.id && u.side == caster.side && u.hp > 0 && u.manaMax > 0 && u.mana < u.manaMax) {
                        const Num share = FloorDiv(u.mana * 1000, u.manaMax);
                        if (share > bestShare) {
                            best = u.id;
                            bestShare = share;
                        }
                    }
                }
                if (best != 0 && stolen > 0) GainMana(U(best), stolen);
                return;
            }
            case EffectType::Duel: {
                if (targets.empty()) return;
                Unit& t = U(targets[0]);
                Unit& caster = U(casterId);
                if (t.hp <= 0 || caster.hp <= 0) return;
                const Num duration = DurationOf(caster, effect);
                const Num expires = tick_ + duration;
                const Num bonus = effect.hasAmount ? AtStar(effect.amount, caster.star) : 0;
                const std::string statusKey = std::to_string(caster.id) + ":" + ability.name + ":Duel";
                Status& mine = ApplyStatus(caster, StatusKind::Duel, bonus, expires, t.id, statusKey);
                mine.hasPenalty = effect.hasPenalty;
                mine.penalty = effect.penalty;
                Status& theirs = ApplyStatus(t, StatusKind::Duel, bonus, expires, caster.id, statusKey);
                theirs.hasPenalty = effect.hasPenalty;
                theirs.penalty = effect.penalty;
                theirs.hasReward = true;
                theirs.reward.unit = caster.id;
                theirs.reward.healPercent = effect.winHealPercent;
                theirs.reward.attackDamage = AmountOf(caster, effect.winAttackDamage, cast);
                EvStatus(t.id, caster.id, StatusKind::Duel, duration, bonus);
                EvStatus(caster.id, t.id, StatusKind::Duel, duration, bonus);
                return;
            }
            case EffectType::Trap: {
                const Unit& caster = U(casterId);
                const DamageType damageType = effect.hasDamageType ? effect.damageType : DamageType::Physical;
                const Num damage = Scaled(caster, damageType, AmountOf(caster, effect.amount, cast));
                const Num armAt = tick_ + effect.delay;
                const Num expires = armAt + effect.linger;
                for (int tId : targets) {
                    Trap trap;
                    trap.x = U(tId).x;
                    trap.y = U(tId).y;
                    trap.side = caster.side;
                    trap.source = caster.id;
                    trap.armAt = armAt;
                    trap.expires = expires;
                    trap.damage = damage;
                    trap.damageType = damageType;
                    trap.root = DurationOf(caster, effect);
                    traps_.push_back(trap);
                    Event e = Ev(EventType::Trap);
                    e.unit = caster.id;
                    e.x = trap.x;
                    e.y = trap.y;
                    e.arm = armAt;
                    e.expires = expires;
                    Emit(std::move(e));
                }
                return;
            }
            case EffectType::Execute: {
                const Num below = effect.hasAmount ? AtStar(effect.amount, U(casterId).star) : 0;
                for (int tId : targets) {
                    Unit& t = U(tId);
                    if (t.hp > 0 && t.hp * 100 < below * t.maxHp && Execute(casterId, tId)) {
                        if (effect.hasGrowHealth && U(casterId).side != U(tId).side) {
                            Event e = Ev(EventType::Grow);
                            e.unit = casterId;
                            e.name = "Health";
                            e.amount = effect.growHealth;
                            Emit(std::move(e));
                        }
                    }
                }
                return;
            }
            case EffectType::Summon: {
                const std::vector<Num> counts = effect.counts.empty() ? std::vector<Num>{1} : effect.counts;
                const Num idx = std::min<Num>(U(casterId).casts, static_cast<Num>(counts.size()));
                const Num count = counts[static_cast<std::size_t>(idx - 1)];
                for (Num i = 0; i < count; ++i) {
                    const Unit& caster = U(casterId);
                    const std::optional<Pos> spot = NearestFree(caster.x, caster.y, [this](int x, int y) { return Grid(x, y) != 0; });
                    if (!spot) return;
                    ChampionDef def;
                    def.id = 0;
                    def.name = effect.summon.name;
                    def.cost = 0;
                    def.hp = effect.summon.hp;
                    def.ad = effect.summon.ad;
                    def.armor = effect.summon.armor;
                    def.mr = effect.summon.mr;
                    def.attackSpeed = effect.summon.attackSpeed;
                    def.range = effect.summon.range;
                    ownedDefs_.push_back(std::move(def));
                    Unit u = NewUnit(static_cast<int>(units_.size()) + 1, caster.side, &ownedDefs_.back(), caster.star, spot->x, spot->y);
                    u.attackReady = tick_ + 1;
                    Spawn(std::move(u), casterId);
                }
                return;
            }
            case EffectType::Banish: {
                const Unit& caster = U(casterId);
                const DamageType damageType = effect.hasDamageType ? effect.damageType : DamageType::Magic;
                const Num damage = Scaled(caster, damageType, AmountOf(caster, effect.amount, cast));
                const Num below = effect.hasExecuteBelow ? AtStar(effect.executeBelow, caster.star) : 0;
                for (int tId : targets) {
                    Unit& t = U(tId);
                    if (InFight(t) && !Shrugs(U(casterId), t, std::nullopt)) {
                        TakeOut(t, tick_ + DurationOf(U(casterId), effect), "Banish");
                        t.hasBack = true;
                        t.back = Return{casterId, damage, damageType, below};
                    }
                }
                return;
            }
            case EffectType::Throw: {
                if (targets.empty() || !InFight(U(casterId))) return;
                const Num radius = effect.target.RadiusOr(1);
                const int centreId = DensestCentre(U(casterId), radius);
                const int c = centreId != 0 ? centreId : targets[0];
                // The centre is a unit, read live (Luau keeps the reference): a rescue mid-spell moves the circle.
                int thrown = casterId;
                Num bestDist = kHuge;
                for (const Unit& u : units_) {
                    if (u.id != casterId && u.side == U(casterId).side && InFight(u)) {
                        bool fits = false;
                        for (const std::string& trait : u.traits) {
                            fits = fits || std::find(effect.traits.begin(), effect.traits.end(), trait) != effect.traits.end();
                        }
                        const Num d = Distance(U(casterId).x, U(casterId).y, u.x, u.y);
                        if (fits && d < bestDist) {
                            thrown = u.id;
                            bestDist = d;
                        }
                    }
                }
                const std::optional<Pos> spot = NearestFree(U(c).x, U(c).y, BlockedFor(thrown));
                if (!spot) return;
                if (thrown != casterId) EvPassive(thrown, "Thrown");
                Jump(U(thrown), spot->x, spot->y);
                EvArea(casterId, U(c).x, U(c).y, radius, ability.name);
                const DamageType damageType = effect.hasDamageType ? effect.damageType : DamageType::Magic;
                const Num damage = Scaled(U(casterId), damageType, AmountOf(U(casterId), effect.amount, cast));
                const Num duration = DurationOf(U(casterId), effect);
                for (std::size_t i = 0; i < units_.size(); ++i) {
                    Unit& e = units_[i];
                    if (e.side != U(casterId).side && CanBeTargeted(e) && Distance(U(c).x, U(c).y, e.x, e.y) <= radius) {
                        Deal(casterId, e.id, damage, damageType, "Spell");
                        ControlApply(U(casterId), U(e.id), StatusKind::Stun, duration,
                                     std::to_string(casterId) + ":" + ability.name + ":Stun", true);
                    }
                }
                return;
            }
            case EffectType::Echo: {
                Echo e;
                e.unit = casterId;
                e.expires = tick_ + DurationOf(U(casterId), effect);
                e.strength = effect.strength;
                e.range = effect.hasRange ? effect.range : 1;
                e.fallback = &effect.fallback;
                e.ability = &ability;
                echoes_.push_back(e);
                EvPassive(casterId, "Listening");
                return;
            }
            case EffectType::Delayed: {
                if (targets.empty()) return;
                const Num radius = effect.target.RadiusOr(0);
                int centre = targets[0];
                if (effect.target.kind == TargetKind::DensestEnemyArea) {
                    const int d = DensestCentre(U(casterId), radius);
                    if (d != 0) centre = d;
                }
                Zone zone{U(centre).x, U(centre).y, radius};
                const Num at = tick_ + effect.delay;
                EvZone(tick_, casterId, zone.x, zone.y, radius, at);
                Pending p;
                p.at = at;
                p.caster = casterId;
                p.ability = &ability;
                p.effect = &effect;
                p.strength = cast.strength;
                p.wave = 1;
                p.cast = U(casterId).casts;
                p.channel = ability.channel && !cast.copy;
                p.hasZone = true;
                p.zone = zone;
                pending_.push_back(std::move(p));
                return;
            }
        }
    }

    void Spawn(Unit u, int sourceId) {
        u.summon = true;
        units_.push_back(std::move(u));
        Unit& s = units_.back();
        Grid(s.x, s.y) = s.id;
        Event e = Ev(EventType::Spawn);
        e.unit = s.id;
        e.info = Info(s);
        e.source = sourceId;
        Emit(std::move(e));
    }
    std::optional<Pos> FreeNear(int x, int y) {
        return NearestFree(x, y, [this](int hx, int hy) { return Grid(hx, hy) != 0; });
    }
    void TakeOut(Unit& u, Num untilTick, const std::string& reason) {
        Grid(u.x, u.y) = 0;
        u.out = true;
        u.outUntil = untilTick;
        u.target = 0;
        Event e = Ev(EventType::Out);
        e.unit = u.id;
        e.name = reason;
        Emit(std::move(e));
    }
    bool BringBack(Unit& u, int x, int y) {
        const std::optional<Pos> spot = FreeNear(x, y);
        if (!spot) return false;
        u.out = false;
        u.outUntil = 0;
        u.x = spot->x;
        u.y = spot->y;
        Grid(spot->x, spot->y) = u.id;
        Event e = Ev(EventType::Return);
        e.unit = u.id;
        e.x = spot->x;
        e.y = spot->y;
        Emit(std::move(e));
        return true;
    }

    std::vector<int> Targets(int casterId, const TargetSpec& spec, const std::vector<int>& previous, const Cast& cast) {
        if (spec.kind == TargetKind::ZoneEnemies || spec.kind == TargetKind::ZoneAllies) {
            std::vector<int> out;
            if (!cast.hasZone) return out;
            const bool enemies = spec.kind == TargetKind::ZoneEnemies;
            const Unit& caster = U(casterId);
            for (const Unit& u : units_) {
                const bool fits = enemies ? (u.side != caster.side && CanBeTargeted(u)) : (u.side == caster.side && InFight(u));
                if (fits && Distance(cast.zone.x, cast.zone.y, u.x, u.y) <= cast.zone.radius) out.push_back(u.id);
            }
            return out;
        }
        if (spec.kind != TargetKind::Previous) return Select(casterId, spec);
        std::vector<int> out;
        for (int id : previous) {
            if (U(id).hp > 0) out.push_back(id);
        }
        return out;
    }
    static std::pair<std::string, const std::vector<Effect>*> PhaseOf(const Ability& ability, Num castNumber) {
        if (!ability.cycle.empty()) {
            const Num n = static_cast<Num>(ability.cycle.size());
            const Phase& phase = ability.cycle[static_cast<std::size_t>(FloorMod(castNumber - 1, n))];
            return {ability.name + ": " + phase.name, &phase.effects};
        }
        return {ability.name, &ability.effects};
    }
    bool CanRun(int casterId, const std::vector<Effect>& effects) {
        const Effect& first = effects[0];
        const std::vector<int> targets = Select(casterId, first.target);
        if (targets.empty()) return false;
        if (Anchored(first.target.kind)) {
            const Unit& caster = U(casterId);
            if (caster.target == 0) return false;
            const Unit& t = U(caster.target);
            return Distance(caster.x, caster.y, t.x, t.y) <= caster.range;
        }
        return true;
    }
    bool CanCast(int casterId, const Ability& ability) { return CanRun(casterId, *PhaseOf(ability, U(casterId).casts + 1).second); }

    std::vector<int> LivingEnemies(const Unit& caster) {
        std::vector<int> out;
        for (const Unit& u : units_) {
            if (u.side != caster.side && u.hp > 0) out.push_back(u.id);
        }
        return out;
    }
    bool RunEffects(int casterId, const Ability& ability, const std::vector<Effect>& effects, Cast& cast) {
        const std::vector<int> before = LivingEnemies(U(casterId));
        for (const Effect& effect : effects) {
            if (!effect.onKill || cast.killed) {
                std::vector<int> targets = Targets(casterId, effect.target, cast.previous, cast);
                cast.previous = targets;
                HandleEffect(casterId, ability, effect, targets, cast);
                for (int e : before) {
                    if (U(e).hp <= 0) cast.killed = true;
                }
            }
        }
        return cast.killed;
    }
    void EchoCast(int casterId, const Ability& ability, const Copy& heard) {
        if (echoes_.empty()) return;
        std::vector<Echo> kept, fired;
        const Unit& caster = U(casterId);
        for (const Echo& e : echoes_) {
            const Unit& u = U(e.unit);
            if (u.side != caster.side && InFight(u) && tick_ < e.expires && Distance(u.x, u.y, caster.x, caster.y) <= e.range) {
                fired.push_back(e);
            } else {
                kept.push_back(e);
            }
        }
        echoes_ = std::move(kept);
        for (const Echo& e : fired) {
            EvPassive(e.unit, "Echo");
            if (CanRun(e.unit, *heard.effects)) CastAbility(e.unit, ability, 0, e.strength, &heard);
        }
    }
    void PartnerCast(int casterId) {
        const std::int64_t champion = U(casterId).champion;
        const int side = U(casterId).side;
        for (std::size_t i = 0; i < units_.size(); ++i) {
            Unit& a = units_[i];
            if (a.id != casterId && a.side == side && InFight(a) && a.mods.Get(Mod::allyCastFrom) == champion) {
                const Num percent = a.mods.Get(Mod::allyCastShieldPercent);
                if (percent > 0) {
                    GrantShield(a.id, a.id, PercentOf(a.maxHp, percent), tick_ + a.mods.Get(Mod::allyCastShieldTicks));
                }
                GainMana(a, a.mods.Get(Mod::allyCastMana));
            }
        }
    }
    void CastAbility(int casterId, const Ability& ability, Num windup, Num strength = 100, const Copy* copy = nullptr) {
        Num recasts = 0;
        Num thisWindup = windup;
        while (true) {
            U(casterId).casts += 1;
            auto [name, effects] = PhaseOf(ability, U(casterId).casts);
            if (copy) {
                name = copy->name;
                effects = copy->effects;
            }
            const std::vector<int> firstTargets = Select(casterId, (*effects)[0].target);
            Event e = Ev(EventType::SpellCast);
            e.unit = casterId;
            e.name = name;
            e.targets = firstTargets;
            e.castTicks = static_cast<int>(ability.castTicks);
            e.windup = static_cast<int>(thisWindup);
            Emit(std::move(e));
            Cast cast;
            cast.strength = strength;
            cast.copy = copy != nullptr;
            PartnerCast(casterId);
            const bool killed = RunEffects(casterId, ability, *effects, cast);
            if (copy == nullptr) {
                Copy heard{name, effects};
                EchoCast(casterId, ability, heard);
            }
            if (!killed || recasts >= ability.recastOnKill || !CanRun(casterId, *effects)) return;
            recasts += 1;
            thisWindup = 0;
        }
    }
    void LandDelayed(const Pending& p) {
        if (p.channel && !Channelling(p.caster, p.cast)) return;
        EvArea(p.caster, p.zone.x, p.zone.y, p.zone.radius, p.ability->name);
        Cast cast;
        cast.strength = p.strength;
        cast.hasZone = true;
        cast.zone = p.zone;
        cast.copy = !p.channel;
        RunEffects(p.caster, *p.ability, p.effect->effects, cast);
    }
    void EchoesRunOut() {
        if (echoes_.empty()) return;
        std::vector<Echo> kept, done;
        for (const Echo& e : echoes_) (tick_ >= e.expires ? done : kept).push_back(e);
        echoes_ = std::move(kept);
        for (const Echo& e : done) {
            if (InFight(U(e.unit)) && !e.fallback->empty()) {
                EvPassive(e.unit, "Echo faded");
                Cast cast;
                RunEffects(e.unit, *e.ability, *e.fallback, cast);
            }
        }
    }
    void ResolveRecasts() {
        if (recasts_.empty()) return;
        std::vector<Recast> due, later;
        for (const Recast& r : recasts_) (r.at <= tick_ ? due : later).push_back(r);
        recasts_ = std::move(later);
        for (const Recast& r : due) {
            if (InFight(U(r.unit)) && CanRun(r.unit, *r.effects)) {
                EvPassive(r.unit, "Echo cast");
                Copy copy{r.name, r.effects};
                CastAbility(r.unit, *r.ability, 0, r.strength, &copy);
            }
        }
    }
    void ResolvePending() {
        if (!pending_.empty()) {
            std::vector<Pending> due, later;
            for (Pending& p : pending_) (p.at <= tick_ ? due : later).push_back(std::move(p));
            pending_ = std::move(later);
            for (const Pending& p : due) {
                if (p.hasZone) LandDelayed(p);
                else Wave(p);
            }
        }
        EchoesRunOut();
        ResolveRecasts();
    }

    // ---- CombatSimulator.luau
    bool BuildUnits(std::string* error) {
        for (int side = 0; side < 2; ++side) {
            const std::vector<Placement>& board = side == 0 ? setup_.boardA : setup_.boardB;
            for (std::size_t i = 0; i < board.size(); ++i) {
                const Placement& p = board[i];
                const std::string where = std::string("board") + SideChar(side) + "[" + std::to_string(i + 1) + "]";
                const ChampionDef* def = data_.Champion(p.champion);
                if (def == nullptr) return Fail(error, where + ": unknown champion " + std::to_string(p.champion));
                if (p.star < 1 || p.star > 3) return Fail(error, where + ": star must be 1, 2 or 3");
                if (!InBounds(p.x, p.y)) return Fail(error, where + ": outside the arena");
                if (Grid(p.x, p.y) != 0) return Fail(error, where + ": hex already taken");
                Unit u = NewUnit(static_cast<int>(units_.size()) + 1, side, def, p.star, p.x, p.y);
                const int id = u.id;
                units_.push_back(std::move(u));
                Grid(p.x, p.y) = id;
                if (p.unit != 0) refs_[id] = p.unit;
                if (p.bonusHealth > 0) U(id).mods.Put(Mod::health, p.bonusHealth);
                if (!p.items.empty()) {
                    for (int item : p.items) {
                        if (data_.Item(item) == nullptr) return Fail(error, where + ": unknown item " + std::to_string(item));
                    }
                    items_[id] = p.items;
                }
            }
        }
        return true;
    }
    static bool Fail(std::string* error, const std::string& message) {
        if (error) *error = message;
        return false;
    }

    static void ApplyPilotBonus(Unit& u, const std::string& name, Num v) {
        if (name == "omnivamp") u.mods.Put(Mod::omnivamp, v);
        else if (name == "damageAmp") u.mods.Put(Mod::damageAmp, v);
        else if (name == "critChance") u.critChance += v;
        else if (name == "manaRegen") u.manaRegen += v;
        else if (name == "attackDamagePercent") u.ad = PercentOf(u.ad, 100 + v);
    }
    void BoardPilot(int uId) {
        Unit& u = U(uId);
        if (!u.def->hasPilot || !u.mods.Has(Mod::pilotSeat)) return;
        const PilotDef& def = u.def->pilot;
        const int backRow = u.side == 0 ? u.y - 1 : u.y + 1;
        std::vector<Pos> seats;
        for (const Pos& n : Neighbors(u.x, u.y)) {
            if (n.y == backRow) seats.push_back(n);
        }
        std::sort(seats.begin(), seats.end(), [&](const Pos& a, const Pos& b) {
            const int da = std::abs(a.x - u.x), db = std::abs(b.x - u.x);
            if (da != db) return da < db;
            return a.x < b.x;
        });
        for (const Pos& seat : seats) {
            const int id = Grid(seat.x, seat.y);
            if (id == 0) continue;
            Unit& pilot = U(id);
            if (pilot.side == u.side && !pilot.def->hasPilot) {
                TakeOut(pilot, kHuge, "Pilot");
                u.pilot = pilot.id;
                EvPassive(u.id, "Pilot");
                const Num added = PercentOf(pilot.maxHp, def.healthPercent);
                u.maxHp += added;
                u.hp = u.maxHp;
                teamMaxHp_[u.side] += added;
                for (const std::string& trait : pilot.traits) {
                    auto bonus = def.classes.find(trait);
                    if (bonus != def.classes.end()) {
                        for (const auto& [name, value] : bonus->second) ApplyPilotBonus(u, name, AtStar(value, pilot.star));
                        break;
                    }
                }
                return;
            }
        }
    }

    void FightStartItems(Unit& u) {
        const Num startMana = u.mods.Get(Mod::startManaPercent);
        if (startMana > 0 && u.manaMax > 0) u.mana = std::max(u.mana, PercentOf(u.manaMax, startMana));
        const Num hidden = u.mods.Get(Mod::startUntargetableTicks);
        if (hidden > 0) {
            ApplyStatus(u, StatusKind::Untargetable, 0, hidden, u.id, "veil");
            EvStatus(u.id, u.id, StatusKind::Untargetable, hidden, 0);
            u.flagAmbush = true;
        }
        if (u.mods.Has(Mod::fickle)) {
            const Num before = u.maxHp;
            static const char* const names[] = {"+30% AD", "+30 AP", "+30% Attack Speed", "+25% max Health", "20% Omnivamp", "+40 Armor and MR"};
            const Num roll = Rng(setup_.seed).Stream("fickle" + std::to_string(u.id)).Below(6);
            switch (roll) {
                case 0: u.ad = PercentOf(u.ad, 130); break;
                case 1: u.ap += 30; break;
                case 2: u.attackSpeedBonus += 30; break;
                case 3:
                    u.maxHp = PercentOf(u.maxHp, 125);
                    u.hp = u.maxHp;
                    break;
                case 4: u.mods.Put(Mod::omnivamp, 20); break;
                default:
                    u.armor += 40;
                    u.mr += 40;
                    break;
            }
            teamMaxHp_[u.side] += u.maxHp - before;
            EvPassive(u.id, std::string("Fickle: ") + names[roll]);
        }
        const Num ticks = u.mods.Get(Mod::sanctuaryTicks);
        if (ticks > 0) {
            sanctuaries_.push_back({u.x, u.y, u.side, u.id, ticks, u.mods.Get(Mod::sanctuaryReduction), u.mods.Get(Mod::sanctuaryHeal)});
            EvZone(tick_, u.id, u.x, u.y, 1, ticks);
        }
    }

    void FightStartOrigins() {
        Num tax[2] = {0, 0};
        for (Unit& u : units_) {
            const Mods& m = u.mods;
            const SideContext* context = setup_.hasSide[u.side] ? &setup_.sides[u.side] : nullptr;
            tax[u.side] = std::max(tax[u.side], m.Get(Mod::enemyManaTax));
            const Num base = m.Get(Mod::seliniBase);
            if (base > 0) {
                Num percent = base;
                if (context && context->seliniPath == "Enlightenment") {
                    percent += m.Get(Mod::seliniPerLevel) * context->level;
                } else if (context && context->seliniPath == "Prosperity") {
                    percent += FloorDiv(m.Get(Mod::seliniPerGoldTenths) * context->seliniGold, 10);
                }
                u.ad = PercentOf(u.ad, 100 + percent);
                u.ap += percent;
            }
            const Num plantHealth = m.Get(Mod::plantHealthPercent);
            const Num perLevel = m.Get(Mod::healthPerLevel);
            const Num grow = (u.plant ? plantHealth : 0) + (context ? perLevel * context->level : 0);
            if (grow > 0) {
                const Num before = u.maxHp;
                u.maxHp = PercentOf(u.maxHp, 100 + grow);
                u.hp = u.maxHp;
                if (!u.plant) teamMaxHp_[u.side] += u.maxHp - before;
            }
            if (m.Has(Mod::startCcImmune)) ApplyStatus(u, StatusKind::CcImmune, 0, FOREVER, u.id, "startCcImmune");
        }
        for (Unit& u : units_) {
            const Num t = u.side == 0 ? tax[1] : tax[0];
            if (t > 0 && u.manaMax > 0) u.manaMax += t;
        }
    }

    // Traits.luau
    std::vector<TraitCount> CountTraits(int side) {
        struct Entry {
            std::set<std::int64_t> seen;
            int count = 0;
        };
        std::map<std::string, Entry> counts;
        for (const Unit& u : units_) {
            if (u.side != side || u.plant || u.summon) continue;
            const bool twice = u.mods.Has(Mod::classCountsTwice);
            for (const std::string& name : u.traits) {
                const TraitDef* def = data_.Trait(name);
                if (def == nullptr) continue;
                Entry& e = counts[name];
                if (e.seen.insert(u.champion).second) e.count += 1;
                if (def->kind == TraitKind::Class && twice) e.count += 1;
            }
        }
        std::vector<TraitCount> out;
        for (const auto& [name, e] : counts) {
            const TraitDef& def = *data_.Trait(name);
            int tier = 0;
            for (std::size_t i = 0; i < def.breakpoints.size(); ++i) {
                if (e.count >= def.breakpoints[i]) tier = static_cast<int>(i) + 1;
            }
            out.push_back({name, e.count, tier});
        }
        return out;   // std::map: sorted by name (byte order), like table.sort on strings
    }
    std::vector<TraitCount> ApplyTraits(int side) {
        std::vector<TraitCount> active = CountTraits(side);
        for (const TraitCount& a : active) {
            if (a.tier <= 0) continue;
            const TraitTier& tier = data_.Trait(a.name)->tiers[static_cast<std::size_t>(a.tier - 1)];
            for (Unit& u : units_) {
                if (u.side != side) continue;
                const bool member = u.HasTrait(a.name);
                if (!tier.team.Empty()) u.mods.Add(tier.team.Flat());
                if (member && !tier.members.Empty()) u.mods.Add(tier.members.Flat());
                else if (!member && !tier.others.Empty()) u.mods.Add(tier.others.Flat());
                if (member && u.def->role != Role::None) {
                    auto r = tier.roles.find(u.def->role);
                    if (r != tier.roles.end()) u.mods.Add(r->second.Flat());
                }
            }
        }
        return active;
    }

    void Prepare(std::vector<TraitCount> (&traits)[2]) {
        for (Unit& u : units_) {
            auto it = items_.find(u.id);
            if (it == items_.end()) continue;
            for (int id : it->second) u.mods.Add(data_.Item(id)->AsMods());
        }
        for (Unit& u : units_) {
            auto it = items_.find(u.id);
            if (it == items_.end()) continue;
            for (int id : it->second) {
                const std::string& trait = data_.Item(id)->trait;
                if (!trait.empty() && !u.HasTrait(trait)) u.traits.push_back(trait);
            }
        }
        if (setup_.traits) {
            for (int side = 0; side < 2; ++side) traits[side] = ApplyTraits(side);
        }
        for (Unit& u : units_) {
            if (setup_.hasSide[u.side] && setup_.sides[u.side].hasTeamMods) u.mods.Add(setup_.sides[u.side].teamMods);
        }
        for (std::size_t h = 0; h < units_.size(); ++h) {
            const Unit& holder = units_[h];
            Mods aura;
            const Num regen = holder.mods.Get(Mod::rowManaRegen), mr = holder.mods.Get(Mod::rowMagicResist);
            if (regen > 0) aura.Put(Mod::manaRegen, regen);
            if (mr > 0) aura.Put(Mod::magicResist, mr);
            if (!aura.Empty()) {
                for (Unit& ally : units_) {
                    if (ally.side == holder.side && ally.startRow == holder.startRow) ally.mods.Add(aura);
                }
            }
            const Num column = units_[h].mods.Get(Mod::columnAmp);
            if (column > 0) {
                for (Unit& ally : units_) {
                    if (ally.side == units_[h].side && ally.x == units_[h].x) ally.mods.Put(Mod::damageAmp, column);
                }
            }
        }
        for (Unit& u : units_) {
            Bake(u);
            if (!u.plant) teamMaxHp_[u.side] += u.maxHp;
            const Num early = u.mods.Get(Mod::earlyResist);
            if (early > 0) {
                const Num untilTick = u.mods.Get(Mod::earlyResistTicks);
                ApplyStatus(u, StatusKind::Armor, early, untilTick, u.id, "earlyResist");
                ApplyStatus(u, StatusKind::MagicResist, early, untilTick, u.id, "earlyResist");
                EvStatus(u.id, u.id, StatusKind::Armor, untilTick, early);
                EvStatus(u.id, u.id, StatusKind::MagicResist, untilTick, early);
            }
            const Num shell = u.mods.Get(Mod::startShieldPercent);
            if (shell > 0) {
                const Num amount = PercentOf(u.maxHp, shell);
                ShieldOptions o;
                o.hasKey = true;
                o.key = "shell";
                o.hasCap = true;
                o.cap = amount;
                o.raw = true;
                GrantShield(u.id, u.id, amount, HARD_LIMIT_TICK + 1, o);
            }
        }
        for (std::size_t i = 0; i < units_.size(); ++i) BoardPilot(units_[i].id);
        for (std::size_t i = 0; i < units_.size(); ++i) FightStartItems(units_[i]);
        FightStartOrigins();
        const TraitDef* hexagon = setup_.traits ? data_.Trait("Hexagon") : nullptr;
        if (hexagon && !hexagon->modules.empty()) {
            for (int side = 0; side < 2; ++side) {
                if (!setup_.hasSide[side]) continue;
                const SideContext& context = setup_.sides[side];
                Num fires = 0;
                for (const Unit& u : units_) {
                    if (u.side == side) fires = std::max(fires, u.mods.Get(Mod::inventionFires));
                }
                if (fires > 0 && !context.modules.empty()) {
                    Invention plan;
                    plan.fires = fires;
                    for (const std::string& id : context.modules) {
                        for (const ModuleDef& m : hexagon->modules) {
                            if (m.id == id) plan.modules.push_back(&m);
                        }
                    }
                    hasInvention_[side] = true;
                    inventions_[side] = std::move(plan);
                    const int x = side == 0 ? WIDTH - 1 : 0;
                    const int y = side == 0 ? 0 : HEIGHT - 1;
                    EvZone(0, 0, x, y, 0, INVENTION_TICKS);
                }
            }
        }
    }

    void AdjacentAllies(Unit& u) {
        const Num per = u.mods.Get(Mod::adjacentAllyResist);
        if (per <= 0) return;
        Num count = 0;
        for (const Unit& ally : units_) {
            if (ally.id != u.id && ally.side == u.side && InFight(ally) && Distance(u.x, u.y, ally.x, ally.y) == 1) count += 1;
        }
        const Num bonus = std::min(count, u.mods.Get(Mod::adjacentAllyMax)) * per;
        if (bonus != u.adjacentBonus) {
            u.adjacentBonus = bonus;
            ApplyStatus(u, StatusKind::Armor, bonus, FOREVER, u.id, "adjacentAllies");
            ApplyStatus(u, StatusKind::MagicResist, bonus, FOREVER, u.id, "adjacentAllies");
            EvStatus(u.id, u.id, StatusKind::Armor, FOREVER - tick_, bonus);
            EvStatus(u.id, u.id, StatusKind::MagicResist, FOREVER - tick_, bonus);
        }
    }

    void ExpirePhase() {
        for (std::size_t i = 0; i < units_.size(); ++i) {
            Unit& u = units_[i];
            if (u.hp > 0) {
                for (Status& st : u.statuses) {
                    if (st.kind == StatusKind::HealthPercent && st.expires <= tick_) ShrinkMaxHealth(u, st);
                }
                ExpireStatuses(u, tick_);
                ExpireShields(u.id);
                if (!units_[i].out) AdjacentAllies(units_[i]);
            }
        }
    }

    Num FlightTicks(const Unit& u, Num distance) const {
        if (u.range < 2) return 0;
        const Num hexMilli = std::max<Num>(1, distance) * kTicksPerSecond * 1000;
        const Num ticks = FloorDiv(hexMilli + PROJECTILE_SPEED_MILLI - 1, PROJECTILE_SPEED_MILLI);
        return std::max<Num>(1, FloorDiv(ticks, SpeedFactor()));
    }

    std::vector<Declaration> ActPhase() {
        std::vector<Declaration> declarations;
        const bool overtime = overtime_;
        for (std::size_t i = 0; i < units_.size(); ++i) {
            Unit& u = units_[i];
            if (!(InFight(u) && tick_ >= u.castUntil && tick_ >= u.moveUntil && CanAct(u) && !u.mods.Has(Mod::noAttack))) continue;
            int target = u.target;
            const Status* taunt = FirstStatus(u, StatusKind::Taunt);
            int taunter = taunt ? taunt->source : 0;
            if (taunter == 0) {
                for (const Unit& e : units_) {
                    if (e.side != u.side && e.mods.Has(Mod::tauntAdjacent) && CanBeTargeted(e) && Distance(u.x, u.y, e.x, e.y) == 1) {
                        taunter = e.id;
                        break;
                    }
                }
            }
            if (taunter != 0 && CanBeTargeted(U(taunter))) {
                target = taunter;
                u.target = taunter;
            } else if (target == 0 || !CanBeTargeted(U(target))) {
                target = Nearest(u);
                u.target = target;
            } else if (Distance(u.x, u.y, U(target).x, U(target).y) > u.range) {
                const int nearby = NearestInRange(u);
                if (nearby != 0) {
                    target = nearby;
                    u.target = nearby;
                }
            }
            if (target == 0) continue;
            const Unit& t = U(target);
            const Num distance = Distance(u.x, u.y, t.x, t.y);
            const Ability* ability = u.ability;
            if (ability && u.manaMax > 0 && u.mana >= u.manaMax && CanCast(u.id, *ability)) {
                Declaration d;
                d.kind = Declaration::Kind::Cast;
                d.unit = u.id;
                declarations.push_back(d);
            } else if (distance <= u.range) {
                if (tick_ >= u.attackReady) {
                    u.attackReady = tick_ + AttackInterval(u, overtime);
                    Declaration d;
                    d.kind = Declaration::Kind::Attack;
                    d.unit = u.id;
                    d.target = target;
                    d.windup = FloorDiv(ATTACK_WINDUP_TICKS, SpeedFactor());
                    d.flight = FlightTicks(u, distance);
                    declarations.push_back(d);
                }
            } else if (CanMove(u) && tick_ >= u.pathRetry) {
                auto path = Path(u.x, u.y, t.x, t.y, [this](int x, int y) { return Grid(x, y) != 0; });
                if (path && !path->empty()) {
                    Declaration d;
                    d.kind = Declaration::Kind::Move;
                    d.unit = u.id;
                    d.toX = (*path)[0].x;
                    d.toY = (*path)[0].y;
                    declarations.push_back(d);
                } else {
                    u.pathRetry = tick_ + REPATH_BACKOFF_TICKS;
                }
            }
        }
        return declarations;
    }

    void ResolveTraps() {
        if (traps_.empty()) return;
        std::vector<Trap> kept;
        const std::vector<Trap> traps = traps_;
        for (const Trap& trap : traps) {
            int caught = 0;
            if (tick_ >= trap.armAt) {
                for (const Unit& u : units_) {
                    if (u.side != trap.side && InFight(u) && u.x == trap.x && u.y == trap.y) {
                        caught = u.id;
                        break;
                    }
                }
            }
            if (caught != 0) {
                EvArea(trap.source, trap.x, trap.y, 0, "Trap");
                ControlApply(U(trap.source), U(caught), StatusKind::Root, trap.root, std::to_string(trap.source) + ":trap", false);
                Deal(U(trap.source).hp > 0 ? trap.source : 0, caught, trap.damage, trap.damageType, "Trap");
            } else if (tick_ < trap.expires) {
                kept.push_back(trap);
            }
        }
        traps_ = std::move(kept);
    }

    void ResolveDots() {
        for (std::size_t ui = 0; ui < units_.size(); ++ui) {
            if (!InFight(units_[ui])) continue;
            for (std::size_t i = units_[ui].dots.size(); i-- > 0;) {
                Unit& u = units_[ui];
                if (i >= u.dots.size()) continue;
                Dot& dot = u.dots[i];
                if (tick_ >= dot.nextTick) {
                    Num amount = dot.per;
                    dot.ticksLeft -= 1;
                    dot.nextTick += DOT_INTERVAL;
                    const int source = dot.source;
                    const DamageType damageType = dot.damageType;
                    const Num healPercent = dot.healPercent;
                    if (dot.ticksLeft == 0) {
                        amount += dot.remainder;
                        u.dots.erase(u.dots.begin() + static_cast<std::ptrdiff_t>(i));
                    }
                    const Num lost = Deal(source, u.id, amount, damageType, "DoT");
                    if (healPercent > 0 && U(source).hp > 0 && lost > 0) Heal(source, source, PercentOf(lost, healPercent));
                }
            }
        }
    }

    void FireModule(int side, const ModuleDef& m, int anchor) {
        if (m.id == "Overload") {
            for (std::size_t i = 0; i < units_.size(); ++i) {
                Unit& e = units_[i];
                if (e.side != side && InFight(e)) Deal(anchor, e.id, PercentOf(e.maxHp, m.amount), DamageType::True, "Invention");
            }
        } else if (m.id == "BlastShield") {
            for (std::size_t i = 0; i < units_.size(); ++i) {
                Unit& a = units_[i];
                if (a.side == side && InFight(a)) GrantShield(a.id, a.id, PercentOf(a.maxHp, m.amount), tick_ + (m.hasDuration ? m.duration : 0));
            }
        } else if (m.id == "Nets") {
            std::vector<int> list;
            for (const Unit& e : units_) {
                if (e.side != side && InFight(e)) list.push_back(e.id);
            }
            std::sort(list.begin(), list.end(), [&](int a, int b) {
                if (U(a).totalDealt != U(b).totalDealt) return U(a).totalDealt > U(b).totalDealt;
                return a < b;
            });
            const Num n = std::min<Num>(m.hasCount ? m.count : 1, static_cast<Num>(list.size()));
            for (Num i = 0; i < n; ++i) {
                ControlApply(U(anchor), U(list[static_cast<std::size_t>(i)]), StatusKind::Stun, m.hasDuration ? m.duration : 0, "invention:nets", false);
            }
        } else if (m.id == "EMP") {
            for (Unit& e : units_) {
                if (e.side != side && InFight(e) && e.mana > 0) {
                    e.mana = std::max<Num>(0, e.mana - m.amount);
                    EvMana(e.id, e.mana);
                }
            }
        } else if (m.id == "Overclock") {
            for (Unit& a : units_) {
                if (a.side == side && InFight(a)) {
                    const Num d = m.hasDuration ? m.duration : 0;
                    ApplyStatus(a, StatusKind::AttackSpeed, m.amount, tick_ + d, a.id, "invention:overclock");
                    EvStatus(a.id, a.id, StatusKind::AttackSpeed, d, m.amount);
                }
            }
        } else if (m.id == "Oscillator") {
            for (Unit& a : units_) {
                if (a.side == side && a.hp > 0) {
                    a.mods.Put(Mod::healingReceived, m.amount);
                    a.mods.Put(Mod::shieldingReceived, m.amount);
                }
            }
        }
    }
    void RunInvention() {
        if (FloorMod(tick_, INVENTION_TICKS) != 0) return;
        for (int side = 0; side < 2; ++side) {
            if (!hasInvention_[side]) continue;
            const Invention& plan = inventions_[side];
            if (FloorDiv(tick_, INVENTION_TICKS) > plan.fires) continue;
            int anchor = 0;
            for (const Unit& u : units_) {
                if (u.side == side && u.hp > 0) {
                    anchor = u.id;
                    break;
                }
            }
            if (anchor == 0) continue;
            const int x = side == 0 ? WIDTH - 1 : 0;
            const int y = side == 0 ? 0 : HEIGHT - 1;
            for (const ModuleDef* m : plan.modules) {
                EvArea(anchor, x, y, 0, "Invention: " + m->name);
                FireModule(side, *m, anchor);
            }
        }
    }

    void ComeBack(Unit& u) {
        if (!BringBack(u, u.x, u.y)) return;
        if (!u.hasBack) return;
        const Return back = u.back;
        u.hasBack = false;
        Deal(back.source, u.id, back.damage, back.damageType, "Spell");
        Unit& v = U(u.id);
        if (v.hp > 0 && back.executeBelow > 0 && v.hp * 100 < back.executeBelow * v.maxHp) Execute(back.source, v.id);
    }

    void ResolveTimers() {
        const Num factor = SpeedFactor();
        RunInvention();
        for (std::size_t i = 0; i < units_.size(); ++i) {
            if (!InFight(units_[i])) continue;
            Unit& u = units_[i];
            const Num regen = u.mods.Get(Mod::regenPercent);
            if (regen > 0 && FloorMod(tick_, kTicksPerSecond) == 0) Heal(u.id, u.id, PercentOf(u.maxHp, regen));
            const Num bloom = u.mods.Get(Mod::bloomTicks);
            if (bloom > 0 && FloorMod(tick_, bloom) == 0) {
                const Num amount = u.mods.Get(Mod::bloomBase) + u.mods.Get(Mod::bloomStep) * (FloorDiv(tick_, bloom) - 1);
                EvPassive(u.id, "Bloom");
                for (Unit& a : units_) {
                    if (a.side == u.side && a.hp > 0 && a.HasTrait("Nature")) {
                        ApplyStatus(a, StatusKind::AttackDamage, amount, FOREVER, u.id, std::to_string(u.id) + ":bloom");
                        ApplyStatus(a, StatusKind::AbilityPower, amount, FOREVER, u.id, std::to_string(u.id) + ":bloom");
                    }
                }
            }
            const Num every = units_[i].mods.Get(Mod::intervalCastTicks);
            const Ability* ability = units_[i].ability;
            if (every > 0 && ability && FloorMod(tick_, every) == 0 && CanCast(units_[i].id, *ability)) {
                CastAbility(units_[i].id, *ability, FloorDiv(CAST_WINDUP_TICKS, SpeedFactor()));
            }
        }
        for (std::size_t s = 0; s < sanctuaries_.size(); ++s) {
            const Sanctuary place = sanctuaries_[s];
            if (tick_ < place.expires && FloorMod(tick_, kTicksPerSecond) == 0 && place.heal > 0) {
                for (std::size_t i = 0; i < units_.size(); ++i) {
                    Unit& a = units_[i];
                    if (a.side == place.side && InFight(a) && Distance(place.x, place.y, a.x, a.y) <= 1) {
                        Heal(place.source, a.id, PercentOf(a.maxHp, place.heal));
                    }
                }
            }
        }
        for (std::size_t i = 0; i < units_.size(); ++i) {
            {
                Unit& u = units_[i];
                if (u.out && u.hp > 0 && tick_ >= u.outUntil) ComeBack(u);
            }
            {
                Unit& u = units_[i];
                if (u.hasSurfaceAt && tick_ >= u.surfaceAt) {
                    u.hasSurfaceAt = false;
                    if (InFight(u)) {
                        EvPassive(u.id, "Surface");
                        const Num ticks = u.mods.Get(Mod::diveKnockTicks);
                        for (std::size_t j = 0; j < units_.size(); ++j) {
                            Unit& e = units_[j];
                            if (e.side != units_[i].side && InFight(e) && Distance(units_[i].x, units_[i].y, e.x, e.y) == 1) {
                                ControlApply(units_[i], e, StatusKind::Stun, ticks, std::to_string(units_[i].id) + ":surface", true);
                            }
                        }
                    }
                }
            }
            Unit& u = units_[i];
            if (u.hasReviveAt && !u.dead && tick_ >= u.reviveAt) {
                u.hasReviveAt = false;
                u.hp = std::max<Num>(1, PercentOf(u.maxHp, u.mods.Get(Mod::revivePercent)));
                Event e = Ev(EventType::Revive);
                e.unit = u.id;
                e.hp = u.hp;
                Emit(std::move(e));
            }
            if (u.hp > 0) {
                if (u.manaRegen > 0) {
                    u.manaFraction += u.manaRegen * factor;
                    const Num gain = FloorDiv(u.manaFraction, kTicksPerSecond);
                    u.manaFraction -= gain * kTicksPerSecond;
                    if (gain > 0 && tick_ >= u.castUntil) GainMana(u, gain);
                }
                const Num every = u.mods.Get(Mod::pulseTicks);
                if (every > 0 && FloorMod(tick_, every) == 0) {
                    const Num heal = u.mods.Get(Mod::pulseHeal);
                    if (heal > 0) Heal(u.id, u.id, PercentOf(u.maxHp, heal));
                    const Num damage = PercentOf(units_[i].maxHp, units_[i].mods.Get(Mod::pulseDamage));
                    if (damage > 0) {
                        for (std::size_t j = 0; j < units_.size(); ++j) {
                            Unit& e = units_[j];
                            if (e.side != units_[i].side && e.hp > 0 && Distance(units_[i].x, units_[i].y, e.x, e.y) == 1) {
                                Deal(units_[i].id, e.id, damage, DamageType::Magic, "Pulse");
                            }
                        }
                    }
                }
            }
        }
    }

    void WoundOnHit(int attackerId, int targetId) {
        const Unit& attacker = U(attackerId);
        const Num wound = attacker.mods.Get(Mod::attackWound);
        if (wound > 0 && U(targetId).hp > 0) {
            const Num duration = attacker.mods.Get(Mod::attackWoundTicks);
            ApplyStatus(U(targetId), StatusKind::Wound, wound, tick_ + duration, attackerId, std::to_string(attackerId) + ":attackWound");
            EvStatus(attackerId, targetId, StatusKind::Wound, duration, wound);
        }
    }
    std::vector<int> NearestTo(int side, int targetId, Num count) {
        std::vector<int> list;
        for (const Unit& e : units_) {
            if (e.id != targetId && e.side != side && CanBeTargeted(e)) list.push_back(e.id);
        }
        const Unit& target = U(targetId);
        std::sort(list.begin(), list.end(), [&](int a, int b) {
            const Num da = Distance(target.x, target.y, U(a).x, U(a).y);
            const Num db = Distance(target.x, target.y, U(b).x, U(b).y);
            if (da != db) return da < db;
            return a < b;
        });
        if (static_cast<Num>(list.size()) > count) list.resize(static_cast<std::size_t>(std::max<Num>(0, count)));
        return list;
    }
    void BulletLanded(int attackerId, int targetId) {
        WoundOnHit(attackerId, targetId);
        const Mods& m = U(attackerId).mods;
        const Num detonate = m.Get(Mod::markDetonate);
        if (detonate > 0 && U(targetId).hp > 0) {
            Unit& target = U(targetId);
            const Num marks = target.marks[attackerId] + 1;
            if (marks >= detonate) {
                target.marks[attackerId] = 0;
                EvArea(attackerId, target.x, target.y, 0, "Detonate");
                Deal(attackerId, targetId, m.Get(Mod::markDamage), DamageType::Magic, "Detonate");
                if (U(targetId).hp > 0) {
                    const Num ticks = m.Get(Mod::markWoundTicks);
                    const Num wound = m.Get(Mod::markWound);
                    ApplyStatus(U(targetId), StatusKind::Wound, wound, tick_ + ticks, attackerId, std::to_string(attackerId) + ":marks");
                    EvStatus(attackerId, targetId, StatusKind::Wound, ticks, wound);
                }
            } else {
                target.marks[attackerId] = marks;
            }
        }
    }
    void AttackExtras(int attackerId, int targetId) {
        const Mods& m = U(attackerId).mods;
        const Num jet = m.Get(Mod::jetEvery);
        if (jet > 0 && FloorMod(U(attackerId).attackCount, jet) == 0 && CanBeTargeted(U(targetId))) {
            const int saved = U(attackerId).target;
            U(attackerId).target = targetId;
            TargetSpec spec;
            spec.kind = TargetKind::PierceLine;
            spec.hasRadius = true;
            spec.radius = static_cast<int>(m.Get(Mod::jetReach));
            const std::vector<int> line = Select(attackerId, spec);
            U(attackerId).target = saved;
            EvArea(attackerId, U(targetId).x, U(targetId).y, 0, "Jet");
            const Num burn = m.Get(Mod::jetManaBurn);
            for (int e : line) {
                Deal(attackerId, e, m.Get(Mod::jetDamage), DamageType::Magic, "Jet");
                Unit& eu = U(e);
                const Num lost = std::min(eu.mana, burn);
                if (lost > 0 && eu.hp > 0) {
                    eu.mana -= lost;
                    EvMana(eu.id, eu.mana);
                }
            }
        }
        const Num pulse = m.Get(Mod::pulseAttackEvery);
        if (pulse > 0 && FloorMod(U(attackerId).attackCount, pulse) == 0) {
            const Num radius = m.Get(Mod::pulseAttackRadius);
            EvArea(attackerId, U(attackerId).x, U(attackerId).y, radius, "Pulse");
            for (std::size_t i = 0; i < units_.size(); ++i) {
                Unit& e = units_[i];
                if (e.side != U(attackerId).side && CanBeTargeted(e) && Distance(U(attackerId).x, U(attackerId).y, e.x, e.y) <= radius) {
                    Deal(attackerId, e.id, m.Get(Mod::pulseAttackDamage), DamageType::Magic, "Pulse");
                }
            }
        }
        if (U(attackerId).charges > 0) {
            U(attackerId).charges -= 1;
            for (int e : NearestTo(U(attackerId).side, targetId, m.Get(Mod::chainCount))) {
                Deal(attackerId, e, m.Get(Mod::chainDamage), DamageType::Magic, "Chain");
            }
        }
    }

    void ResolveAttack(const Declaration& d) {
        const int attackerId = d.unit;
        const int targetId = d.target;
        if (!InFight(U(targetId)) || U(attackerId).out) return;
        const Mods& m = U(attackerId).mods;
        bool crit = rng_.Chance(U(attackerId).critChance) && Critable(U(targetId));
        const bool ambush = U(attackerId).flagAmbush && !HasStatus(U(attackerId), StatusKind::Untargetable);
        if (ambush) {
            U(attackerId).flagAmbush = false;
            crit = Critable(U(targetId));
        }
        bool miss = HasStatus(U(attackerId), StatusKind::Blind);
        if (!miss && U(targetId).mods.Has(Mod::dodgeFirst) && U(targetId).dodged.count(attackerId) == 0) {
            U(targetId).dodged.insert(attackerId);
            miss = true;
        }
        {
            Event e = Ev(EventType::Attack);
            e.unit = attackerId;
            e.target = targetId;
            e.miss = miss;
            e.crit = crit && !miss;
            e.windup = static_cast<int>(d.windup);
            e.flight = static_cast<int>(d.flight);
            Emit(std::move(e));
        }
        U(attackerId).attackCount += 1;
        const Num rocketAfter = m.Get(Mod::rocketAfter);
        const bool rockets = rocketAfter > 0 && U(attackerId).attackCount > rocketAfter;
        const Num streakMax = m.Get(Mod::sameTargetMax);
        if (streakMax > 0) {
            Unit& a = U(attackerId);
            if (a.streakTarget == targetId) {
                a.streakCount = std::min(a.streakCount + 1, streakMax);
            } else {
                a.streakTarget = targetId;
                a.streakCount = 0;
            }
        }
        if (rockets && !miss) {
            for (Num r = 0; r < m.Get(Mod::rocketCount); ++r) {
                std::vector<int> enemies;
                for (const Unit& e : units_) {
                    if (e.side != U(attackerId).side && CanBeTargeted(e)) enemies.push_back(e.id);
                }
                if (enemies.empty()) break;
                const int victim = enemies[static_cast<std::size_t>(rng_.Below(static_cast<Num>(enemies.size())))];
                const bool rocketCrit = rng_.Chance(U(attackerId).critChance) && Critable(U(victim));
                const Num damage = m.Get(Mod::rocketDamage);
                Deal(attackerId, victim, rocketCrit ? CritAmount(U(attackerId), damage) : damage, DamageType::Physical, "Rocket", rocketCrit);
            }
        } else if (!miss) {
            Num amount = PercentOf(AttackDamage(U(attackerId)), 100 + U(attackerId).streakCount * m.Get(Mod::sameTargetDamage));
            if (crit) {
                amount = CritAmount(U(attackerId), amount);
                if (ambush) amount = PercentOf(amount, 100 + m.Get(Mod::ambushCritBonus));
            }
            Deal(attackerId, targetId, amount, DamageType::Physical, "Attack", crit);
            BulletLanded(attackerId, targetId);
            const Num every = m.Get(Mod::twinShotEvery);
            if (every > 0 && FloorMod(U(attackerId).attackCount, every) == 0 && U(targetId).hp > 0) {
                const Num twin = PercentOf(amount, m.Get(Mod::twinShotDamage));
                Deal(attackerId, targetId, twin, DamageType::Physical, "TwinShot", crit);
                BulletLanded(attackerId, targetId);
            }
            AttackExtras(attackerId, targetId);
            const Num cleave = m.Get(Mod::cleave);
            if (cleave > 0) {
                for (std::size_t i = 0; i < units_.size(); ++i) {
                    Unit& e = units_[i];
                    if (e.id != targetId && e.side != U(attackerId).side && CanBeTargeted(e) && Distance(U(targetId).x, U(targetId).y, e.x, e.y) == 1) {
                        Deal(attackerId, e.id, PercentOf(amount, cleave), DamageType::Physical, "Cleave");
                    }
                }
            }
            const Num splashEvery = m.Get(Mod::splashEvery);
            if (splashEvery > 0 && FloorMod(U(attackerId).attackCount, splashEvery) == 0) {
                int near = 0;
                Num nearDist = kHuge;
                for (const Unit& e : units_) {
                    if (e.id != targetId && e.side != U(attackerId).side && CanBeTargeted(e)) {
                        const Num dist = Distance(U(targetId).x, U(targetId).y, e.x, e.y);
                        if (dist < nearDist) {
                            near = e.id;
                            nearDist = dist;
                        }
                    }
                }
                if (near != 0) {
                    const Num splash = PercentOf(AttackDamage(U(attackerId)), m.Get(Mod::splashDamage));
                    Deal(attackerId, near, splash, DamageType::Physical, "Splash");
                }
            }
        }
        Unit& attacker = U(attackerId);
        const Num stacksMax = m.Get(Mod::attackStacksMax);
        if (stacksMax > 0) attacker.attackStacks = std::min(attacker.attackStacks + 1, stacksMax);
        if (rocketAfter > 0 && attacker.attackCount == rocketAfter) EvPassive(attacker.id, "Rockets");
        const Num refill = m.Get(Mod::attackShieldPercent);
        if (refill > 0) {
            const Num cap = PercentOf(attacker.maxHp, m.Get(Mod::startShieldPercent));
            ShieldOptions o;
            o.hasKey = true;
            o.key = "shell";
            o.hasCap = true;
            o.cap = cap;
            o.raw = true;
            GrantShield(attacker.id, attacker.id, PercentOf(attacker.maxHp, refill), HARD_LIMIT_TICK + 1, o);
        }
        CountAttack(U(attackerId));
        GainMana(U(attackerId), ATTACK_MANA);
        const Num castEvery = m.Get(Mod::attackCastEvery);
        const Ability* ability = U(attackerId).ability;
        if (castEvery > 0 && ability && FloorMod(U(attackerId).attackCount, castEvery) == 0 && CanCast(attackerId, *ability)) {
            CastAbility(attackerId, *ability, 0);
        }
    }

    void ResolveMove(const Declaration& d) {
        Unit& u = U(d.unit);
        if (Grid(d.toX, d.toY) != 0 || !InFight(u) || Distance(u.x, u.y, d.toX, d.toY) != 1) return;
        const Num duration = MoveTicks(overtime_);
        Grid(u.x, u.y) = 0;
        Event e = Ev(EventType::Move);
        e.unit = u.id;
        e.fromX = u.x;
        e.fromY = u.y;
        e.toX = d.toX;
        e.toY = d.toY;
        e.duration = duration;
        Emit(std::move(e));
        u.x = d.toX;
        u.y = d.toY;
        Grid(d.toX, d.toY) = u.id;
        u.moveUntil = tick_ + duration;
    }

    void ResolveCast(const Declaration& d) {
        const int uId = d.unit;
        if (U(uId).out) return;
        const Ability& ability = *U(uId).ability;
        U(uId).mana = 0;
        EvMana(uId, 0);
        U(uId).castUntil = tick_ + ability.castTicks;
        U(uId).attackReady = std::max(U(uId).attackReady, tick_) + ability.castTicks;
        Num strength = 100;
        const Num book = U(uId).mods.Get(Mod::bookEvery);
        if (book > 0 && FloorMod(U(uId).casts + 1, book) == 0) {
            strength = 200;
            EvPassive(uId, "Book");
        }
        CastAbility(uId, ability, FloorDiv(CAST_WINDUP_TICKS, SpeedFactor()), strength);
        Unit& u = U(uId);
        u.spellBonus = 0;
        u.charges = std::max(u.charges, u.mods.Get(Mod::chargedAttacks));
        const Num share = u.mods.Get(Mod::castManaShare);
        if (share > 0) {
            GainMana(u, share);
            int best = 0;
            Num bestShare = -1;
            for (const Unit& a : units_) {
                if (a.id != uId && a.side == U(uId).side && InFight(a) && a.manaMax > 0 && Distance(U(uId).x, U(uId).y, a.x, a.y) == 1) {
                    const Num fill = FloorDiv(a.mana * 1000, a.manaMax);
                    if (a.mana < a.manaMax && fill > bestShare) {
                        best = a.id;
                        bestShare = fill;
                    }
                }
            }
            if (best != 0) GainMana(U(best), share);
        }
        const Num echoTicks = U(uId).mods.Get(Mod::echoCastTicks);
        if (echoTicks > 0) {
            auto [name, effects] = PhaseOf(ability, U(uId).casts);
            Recast r;
            r.at = tick_ + echoTicks;
            r.unit = uId;
            r.ability = &ability;
            r.strength = U(uId).mods.Get(Mod::echoCastStrength);
            r.name = name;
            r.effects = effects;
            recasts_.push_back(std::move(r));
        }
    }

    void Rally(int side) {
        Event ev = Ev(EventType::Rally);
        ev.name = std::string(1, SideChar(side));
        ev.count = rallies_[side];
        Emit(std::move(ev));
        Num smite = 0;
        int smiter = 0;
        for (std::size_t i = 0; i < units_.size(); ++i) {
            if (!(units_[i].side == side && units_[i].hp > 0)) continue;
            const int uId = units_[i].id;
            const Num heal = U(uId).mods.Get(Mod::rallyHeal);
            if (heal > 0) Heal(uId, uId, PercentOf(U(uId).maxHp, heal));
            GainMana(U(uId), U(uId).mods.Get(Mod::rallyMana) + U(uId).mods.Get(Mod::rallyManaBonus));
            const Num recast = U(uId).mods.Get(Mod::rallyRecast);
            const Ability* ability = U(uId).ability;
            if (recast > 0 && ability && CanCast(uId, *ability)) CastAbility(uId, *ability, FloorDiv(CAST_WINDUP_TICKS, SpeedFactor()), recast);
            if (U(uId).mods.Get(Mod::rallySmite) > smite) {
                smite = U(uId).mods.Get(Mod::rallySmite);
                smiter = uId;
            }
        }
        if (smiter != 0) {
            for (std::size_t i = 0; i < units_.size(); ++i) {
                Unit& e = units_[i];
                if (e.side != side && e.hp > 0) Deal(smiter, e.id, PercentOf(e.maxHp, smite), DamageType::True, "Rally");
            }
        }
    }
    void CheckRallies() {
        for (int side = 0; side < 2; ++side) {
            Num step = 0, cap = 0, current = 0;
            for (const Unit& u : units_) {
                if (u.side == side && u.hp > 0) {
                    step = std::max(step, u.mods.Get(Mod::rallyStep));
                    cap = std::max(cap, u.mods.Get(Mod::rallyMax));
                    if (!u.plant && !u.summon) current += u.hp;
                }
            }
            const Num max = teamMaxHp_[side];
            if (step > 0 && max > 0) {
                const Num lost = std::max<Num>(0, max - current);
                const Num steps = std::min(cap, FloorDiv(lost * 100, max * step));
                while (rallies_[side] < steps) {
                    rallies_[side] += 1;
                    Rally(side);
                }
            }
        }
    }

    void JumpDots(int holderId) {
        const std::vector<Dot> dots = U(holderId).dots;
        for (const Dot& dot : dots) {
            if (!dot.jumps) continue;
            int best = 0;
            Num bestDist = kHuge;
            const Unit& holder = U(holderId);
            for (const Unit& u : units_) {
                if (u.side == holder.side && InFight(u)) {
                    const Num d = Distance(holder.x, holder.y, u.x, u.y);
                    if (d < bestDist) {
                        best = u.id;
                        bestDist = d;
                    }
                }
            }
            if (best != 0) StartDot(dot.source, best, dot.key, dot.damageType, dot.total, dot.duration, dot.visual, true, 0, 0);
        }
    }
    void RaiseThrall(int uId) {
        const std::vector<Dot> dots = U(uId).dots;
        for (const Dot& dot : dots) {
            if (dot.convertPercent <= 0) continue;
            const Unit& u = U(uId);
            if (!Valid(dot.source) || U(dot.source).side == u.side || Grid(u.x, u.y) != 0) return;
            const int sourceSide = U(dot.source).side;
            Unit thrall = NewUnit(static_cast<int>(units_.size()) + 1, sourceSide, u.def, u.star, u.x, u.y);
            thrall.name = u.name + " Thrall";
            thrall.maxHp = std::max<Num>(1, PercentOf(u.maxHp, dot.convertPercent));
            thrall.hp = thrall.maxHp;
            thrall.ad = u.ad;
            thrall.baseAd = u.ad;
            thrall.armor = u.armor;
            thrall.mr = u.mr;
            thrall.attackSpeedBonus = u.attackSpeedBonus;
            thrall.critChance = u.critChance;
            thrall.critDamage = u.critDamage;
            thrall.ability = nullptr;
            thrall.mana = 0;
            thrall.manaMax = 0;
            thrall.attackReady = tick_ + 1;
            const int id = thrall.id;
            Spawn(std::move(thrall), dot.source);
            EvPassive(id, "Thrall");
            return;
        }
    }
    void Eject(int uId) {
        Unit& u = U(uId);
        const int pilotId = u.pilot;
        if (pilotId == 0 || !u.def->hasPilot) return;
        u.pilot = 0;
        Unit& pilot = U(pilotId);
        if (pilot.hp <= 0 || !pilot.out || !BringBack(pilot, U(uId).x, U(uId).y)) return;
        EvPassive(uId, "Wreck");
        for (std::size_t i = 0; i < units_.size(); ++i) {
            Unit& e = units_[i];
            const Unit& w = U(uId);
            if (e.side != w.side && InFight(e) && Distance(w.x, w.y, e.x, e.y) == 1) {
                const Pos away = Behind(w.x, w.y, e.x, e.y);
                const bool free = InBounds(away.x, away.y) && Grid(away.x, away.y) == 0;
                if (free && Displace(U(uId), e)) {
                    Grid(e.x, e.y) = 0;
                    EvDash(e.id, e.x, e.y, away.x, away.y);
                    e.x = away.x;
                    e.y = away.y;
                    Grid(e.x, e.y) = e.id;
                }
                ControlApply(U(uId), e, StatusKind::Stun, U(uId).def->pilot.wreckStun, std::to_string(uId) + ":wreck", false);
            }
        }
    }
    void DeathItems(int uId) {
        const Num explosion = U(uId).mods.Get(Mod::deathExplosion);
        if (explosion > 0) {
            const Num radius = U(uId).mods.Get(Mod::deathExplosionRadius);
            EvArea(uId, U(uId).x, U(uId).y, radius, "Supernova");
            for (std::size_t i = 0; i < units_.size(); ++i) {
                Unit& e = units_[i];
                if (e.side != U(uId).side && InFight(e) && Distance(U(uId).x, U(uId).y, e.x, e.y) <= radius) {
                    Deal(uId, e.id, PercentOf(U(uId).maxHp, explosion), DamageType::Magic, "Supernova");
                }
            }
        }
        const int killer = U(uId).lastHitBy;
        if (killer != 0 && U(killer).side != U(uId).side && U(killer).hp > 0) {
            const Num retribution = U(uId).mods.Get(Mod::deathRetribution);
            if (retribution > 0) Deal(uId, killer, PercentOf(U(uId).maxHp, retribution), DamageType::True, "Retribution");
            Unit& k = U(killer);
            if (k.hp > 0 && k.mods.Get(Mod::killMana) > 0) {
                GainMana(k, k.mods.Get(Mod::killMana));
                k.spellBonus = std::max(k.spellBonus, k.mods.Get(Mod::killSpellBonus));
            }
        }
        for (Unit& a : units_) {
            const Num grow = a.mods.Get(Mod::adjacentDeathAttackDamage);
            if (grow > 0 && a.side == U(uId).side && InFight(a) && Distance(a.x, a.y, U(uId).x, U(uId).y) == 1) {
                const Num stacks = a.stacks["adjacentDeaths"] + 1;
                a.stacks["adjacentDeaths"] = stacks;
                const Num resist = a.mods.Get(Mod::adjacentDeathResist) * stacks;
                ApplyStatus(a, StatusKind::AttackDamage, grow * stacks, FOREVER, a.id, "adjacentDeaths");
                ApplyStatus(a, StatusKind::Armor, resist, FOREVER, a.id, "adjacentDeaths");
                ApplyStatus(a, StatusKind::MagicResist, resist, FOREVER, a.id, "adjacentDeaths");
                EvPassive(a.id, "Vengeance");
            }
        }
    }
    void LastAct(int uId) {
        const Num stuns = U(uId).mods.Get(Mod::deathStunCount);
        if (stuns > 0) {
            const Num ticks = U(uId).mods.Get(Mod::deathStunTicks);
            for (int e : NearestTo(U(uId).side, uId, stuns)) ControlApply(U(uId), U(e), StatusKind::Stun, ticks, std::to_string(uId) + ":lastAct", false);
        }
        if (U(uId).HasTrait("Nature")) {
            for (Unit& a : units_) {
                const Num rage = a.mods.Get(Mod::natureDeathAttackSpeed);
                if (rage > 0 && a.id != uId && a.side == U(uId).side && InFight(a)) {
                    const Num ticks = a.mods.Get(Mod::natureDeathTicks);
                    ApplyStatus(a, StatusKind::AttackSpeed, rage, tick_ + ticks, a.id, "natureRage");
                    EvStatus(a.id, a.id, StatusKind::AttackSpeed, ticks, rage);
                }
            }
        }
    }
    void DuelLost(int uId) {
        const std::vector<Status> statuses = U(uId).statuses;
        for (const Status& st : statuses) {
            if (st.kind == StatusKind::Duel && st.hasReward) {
                const DuelReward& reward = st.reward;
                if (Valid(reward.unit) && U(reward.unit).hp > 0) {
                    Unit& winner = U(reward.unit);
                    EvPassive(winner.id, "Duel won");
                    Heal(winner.id, winner.id, PercentOf(winner.maxHp, reward.healPercent));
                    if (reward.attackDamage > 0) {
                        U(reward.unit).ad += reward.attackDamage;
                        Event e = Ev(EventType::Steal);
                        e.source = reward.unit;
                        e.target = uId;
                        e.name = "AttackDamage";
                        e.amount = reward.attackDamage;
                        Emit(std::move(e));
                    }
                }
            }
        }
    }
    bool DeathPass(bool (&died)[2]) {
        bool any = false;
        for (std::size_t i = 0; i < units_.size(); ++i) {
            const int uId = units_[i].id;
            if (!(U(uId).hp <= 0 && !U(uId).dead && !U(uId).hasReviveAt)) continue;
            DuelLost(uId);
            U(uId).statuses.clear();
            U(uId).shields.clear();
            if (!U(uId).revived && U(uId).mods.Get(Mod::revivePercent) > 0) {
                Unit& u = U(uId);
                u.revived = true;
                u.hasReviveAt = true;
                u.reviveAt = tick_ + u.mods.Get(Mod::reviveTicks);
                u.dots.clear();
                EvPassive(u.id, "Revive");
                continue;
            }
            any = true;
            U(uId).dead = true;
            if (!U(uId).out) Grid(U(uId).x, U(uId).y) = 0;
            JumpDots(uId);
            {
                Event e = Ev(EventType::Death);
                e.unit = uId;
                e.killer = U(uId).lastHitBy;
                Emit(std::move(e));
            }
            RaiseThrall(uId);
            U(uId).dots.clear();
            Eject(uId);
            DeathItems(uId);
            deaths_[U(uId).side] += 1;
            died[U(uId).side] = true;
            for (std::size_t j = 0; j < units_.size(); ++j) {
                const int eId = units_[j].id;
                auto at = U(uId).recentHits.find(eId);
                if (at != U(uId).recentHits.end() && U(eId).hp > 0 && tick_ - at->second < TAKEDOWN_TICKS) {
                    GainMana(U(eId), U(eId).mods.Get(Mod::manaOnTakedown));
                    for (std::size_t k = 0; k < units_.size(); ++k) {
                        Unit& a = units_[k];
                        if (a.id != eId && a.side == U(eId).side && a.hp > 0 && a.mods.Get(Mod::allyTakedownFrom) == U(eId).champion) {
                            GainMana(a, a.mods.Get(Mod::allyTakedownMana));
                        }
                    }
                }
            }
            LastAct(uId);
            const Ability* ability = U(uId).ability;
            if (ability && U(uId).mods.Has(Mod::castOnDeath) && CanCast(uId, *ability)) CastAbility(uId, *ability, 0);
        }
        return any;
    }
    void ProcessDeaths() {
        bool died[2] = {false, false};
        while (DeathPass(died)) {
        }
        for (int side = 0; side < 2; ++side) {
            if (!died[side]) continue;
            int alive = 0;
            int last = 0;
            for (const Unit& u : units_) {
                if (u.side == side && u.hp > 0) {
                    alive += 1;
                    last = u.id;
                }
            }
            if (alive == 1 && last != 0 && !U(last).lastStandingDone) {
                Unit& l = U(last);
                const Num heal = l.mods.Get(Mod::lastStandingHeal);
                const Num speed = l.mods.Get(Mod::lastStandingAttackSpeed);
                if (heal > 0 || speed > 0) {
                    l.lastStandingDone = true;
                    if (heal > 0) Heal(last, last, PercentOf(l.maxHp, heal));
                    if (speed > 0) {
                        ApplyStatus(U(last), StatusKind::AttackSpeed, speed, FOREVER, last, "lastStanding");
                        EvStatus(last, last, StatusKind::AttackSpeed, FOREVER - tick_, speed);
                    }
                }
            }
        }
    }

    void ResolvePhase(const std::vector<Declaration>& declarations) {
        ResolveTimers();
        ResolvePending();
        ResolveTraps();
        ResolveDots();
        for (const Declaration& d : declarations) {
            if (d.kind == Declaration::Kind::Attack) ResolveAttack(d);
            else if (d.kind == Declaration::Kind::Move) ResolveMove(d);
            else ResolveCast(d);
        }
        ApplyDamageMana();
        CheckRallies();
        ProcessDeaths();
    }

    void CountAlive(Num& a, Num& b) const {
        a = 0;
        b = 0;
        for (const Unit& u : units_) {
            if (u.hp > 0 || (u.hasReviveAt && !u.dead)) (u.side == 0 ? a : b) += 1;
        }
    }
    char CheckEnd() const {
        Num a, b;
        CountAlive(a, b);
        if (a == 0 && b == 0) return 'D';
        if (b == 0) return 'A';
        if (a == 0) return 'B';
        return 0;
    }
    Num TotalHp(int side) const {
        Num sum = 0;
        for (const Unit& u : units_) {
            if (u.side == side && u.hp > 0) sum += u.hp;
        }
        return sum;
    }
    char DecideAtLimit() {
        Num a, b;
        CountAlive(a, b);
        if (a != b) return a > b ? 'A' : 'B';
        const Num hpA = TotalHp(0), hpB = TotalHp(1);
        if (hpA != hpB) return hpA > hpB ? 'A' : 'B';
        return rng_.Below(2) == 0 ? 'A' : 'B';
    }
    void Openers() {
        for (std::size_t i = 0; i < units_.size(); ++i) {
            const int uId = units_[i].id;
            if (!(InFight(U(uId)) && U(uId).mods.Has(Mod::openingLeap))) continue;
            int far = 0;
            Num farDist = -1;
            for (const Unit& e : units_) {
                if (e.side != U(uId).side && InFight(e)) {
                    const Num d = Distance(U(uId).x, U(uId).y, e.x, e.y);
                    if (d > farDist) {
                        far = e.id;
                        farDist = d;
                    }
                }
            }
            if (far != 0) {
                EvPassive(uId, "Leap");
                JumpBehind(uId, far);
                const Num ticks = U(uId).mods.Get(Mod::openingUntargetableTicks);
                ApplyStatus(U(uId), StatusKind::Untargetable, 0, tick_ + ticks, uId, "openingLeap");
                EvStatus(uId, uId, StatusKind::Untargetable, ticks, 0);
            }
        }
    }
    void EnterOvertime() {
        overtime_ = true;
        for (Unit& u : units_) {
            u.attackReady = tick_ + FloorDiv(std::max<Num>(0, u.attackReady - tick_), OVERTIME_MULTIPLIER);
            u.moveUntil = tick_ + FloorDiv(std::max<Num>(0, u.moveUntil - tick_), OVERTIME_MULTIPLIER);
        }
        Emit(Ev(EventType::Overtime));
    }
    void Step() {
        tick_ += 1;
        if (tick_ == OVERTIME_TICK) EnterOvertime();
        ExpirePhase();
        if (tick_ == 1) Openers();
        ResolvePhase(ActPhase());
    }
};

bool Sim::Run(Log& log, std::string* error) {
    if (setup_.data == nullptr) return Fail(error, "setup has no data");
    if (!BuildUnits(error)) return false;
    std::vector<TraitCount> traits[2];
    Prepare(traits);

    log = Log{};
    log.seed = setup_.seed;
    for (const Unit& u : units_) {
        UnitInfo info = Info(u);
        auto r = refs_.find(u.id);
        if (r != refs_.end()) info.unit = r->second;
        auto it = items_.find(u.id);
        if (it != items_.end()) {
            info.hasItems = true;
            info.items = it->second;
        }
        log.units.push_back(std::move(info));
    }
    char winner = CheckEnd();
    while (winner == 0 && tick_ < HARD_LIMIT_TICK) {
        Step();
        winner = CheckEnd();
    }
    bool limit = false;
    if (winner == 0) {
        winner = DecideAtLimit();
        limit = true;
    }
    Event end = Ev(EventType::End);
    end.name = winner == 'D' ? "Draw" : std::string(1, winner);
    end.reason = limit ? "Limit" : "Wipe";
    Emit(std::move(end));
    for (const Unit& u : units_) {
        if (!u.summon && !u.plant && (u.hp > 0 || (u.hasReviveAt && !u.dead))) log.survivors[u.side] += 1;
    }
    log.events = std::move(events_);
    log.winner = winner;
    log.limit = limit;
    log.endTick = T();
    log.traits[0] = std::move(traits[0]);
    log.traits[1] = std::move(traits[1]);
    return true;
}

// ---- Canonical text (the parity tool's `serialize`) ---------------------------------------------------------------------
using Fields = std::vector<std::pair<std::string, std::string>>;

std::string Table(Fields fields) {
    std::sort(fields.begin(), fields.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    std::string out = "{";
    for (const auto& [k, v] : fields) out += k + "=" + v + ",";
    return out + "}";
}
std::string List(const std::vector<std::string>& items) {
    Fields f;
    for (std::size_t i = 0; i < items.size(); ++i) f.push_back({std::to_string(i + 1), items[i]});
    return Table(std::move(f));
}
std::string N(Num n) { return std::to_string(n); }
std::string B(bool b) { return b ? "1" : "0"; }

}  // namespace

std::string DumpUnitInfo(const UnitInfo& u) {
    Fields f{{"champion", N(u.champion)}, {"hp", N(u.hp)},           {"id", N(u.id)},       {"mana", N(u.mana)},
             {"manaMax", N(u.manaMax)},   {"maxHp", N(u.maxHp)},     {"name", u.name},       {"range", N(u.range)},
             {"side", std::string(1, u.side)}, {"star", N(u.star)}, {"x", N(u.x)},          {"y", N(u.y)}};
    if (u.unit != 0) f.push_back({"unit", N(u.unit)});
    if (u.hasItems) {
        std::vector<std::string> items;
        for (int i : u.items) items.push_back(N(i));
        f.push_back({"items", List(items)});
    }
    return Table(std::move(f));
}

std::string DumpTraits(const Log& log) {
    Fields sides;
    for (int s = 0; s < 2; ++s) {
        std::vector<std::string> list;
        for (const TraitCount& t : log.traits[s]) list.push_back(Table({{"count", N(t.count)}, {"name", t.name}, {"tier", N(t.tier)}}));
        sides.push_back({s == 0 ? "A" : "B", List(list)});
    }
    return Table(std::move(sides));
}

std::string Event::Dump() const {
    Fields f{{"tick", N(tick)}};
    auto add = [&](const char* k, const std::string& v) { f.push_back({k, v}); };
    switch (t) {
        case EventType::Move:
        case EventType::Dash:
            add("t", t == EventType::Move ? "Move" : "Dash");
            add("unit", N(unit));
            add("fromX", N(fromX));
            add("fromY", N(fromY));
            add("toX", N(toX));
            add("toY", N(toY));
            add("duration", N(duration));
            break;
        case EventType::Attack:
            add("t", "Attack");
            add("unit", N(unit));
            add("target", N(target));
            add("miss", B(miss));
            add("crit", B(crit));
            add("windup", N(windup));
            add("flight", N(flight));
            break;
        case EventType::Damage:
            add("t", "Damage");
            add("source", N(source));
            add("target", N(target));
            add("amount", N(amount));
            add("absorbed", N(absorbed));
            add("damageType", DamageTypeName(damageType));
            add("cause", name);
            add("hp", N(hp));
            if (crit) add("crit", "1");
            break;
        case EventType::Heal:
            add("t", "Heal");
            add("source", N(source));
            add("target", N(target));
            add("amount", N(amount));
            add("hp", N(hp));
            break;
        case EventType::Shield:
            add("t", "Shield");
            add("source", N(source));
            add("target", N(target));
            add("amount", N(amount));
            add("expires", N(expires));
            break;
        case EventType::Status:
            add("t", "Status");
            add("source", N(source));
            add("target", N(target));
            add("status", name);
            add("duration", N(duration));
            add("amount", N(amount));
            break;
        case EventType::Dot:
            add("t", "Dot");
            add("source", N(source));
            add("target", N(target));
            add("visual", name);
            add("damageType", DamageTypeName(damageType));
            add("total", N(total));
            add("duration", N(duration));
            break;
        case EventType::Mana:
            add("t", "Mana");
            add("unit", N(unit));
            add("mana", N(mana));
            break;
        case EventType::SpellCast: {
            add("t", "SpellCast");
            add("unit", N(unit));
            add("ability", name);
            std::vector<std::string> ids;
            for (int id : targets) ids.push_back(N(id));
            add("targets", List(ids));
            add("castTicks", N(castTicks));
            add("windup", N(windup));
            break;
        }
        case EventType::Death:
            add("t", "Death");
            add("unit", N(unit));
            add("killer", N(killer));
            break;
        case EventType::Rally:
            add("t", "Rally");
            add("side", name);
            add("count", N(count));
            break;
        case EventType::Revive:
            add("t", "Revive");
            add("unit", N(unit));
            add("hp", N(hp));
            break;
        case EventType::Area:
            add("t", "Area");
            add("unit", N(unit));
            add("x", N(x));
            add("y", N(y));
            add("radius", N(radius));
            add("name", name);
            break;
        case EventType::Passive:
            add("t", "Passive");
            add("unit", N(unit));
            add("name", name);
            break;
        case EventType::Steal:
            add("t", "Steal");
            add("source", N(source));
            add("target", N(target));
            add("stat", name);
            add("amount", N(amount));
            break;
        case EventType::Swap:
            add("t", "Swap");
            add("unit", N(unit));
            add("x", N(x));
            add("y", N(y));
            add("other", N(other));
            add("otherX", N(otherX));
            add("otherY", N(otherY));
            break;
        case EventType::Trap:
            add("t", "Trap");
            add("unit", N(unit));
            add("x", N(x));
            add("y", N(y));
            add("arm", N(arm));
            add("expires", N(expires));
            break;
        case EventType::Grow:
            add("t", "Grow");
            add("unit", N(unit));
            add("stat", name);
            add("amount", N(amount));
            break;
        case EventType::Spawn:
            add("t", "Spawn");
            add("unit", N(unit));
            add("info", DumpUnitInfo(info));
            add("source", N(source));
            break;
        case EventType::Out:
            add("t", "Out");
            add("unit", N(unit));
            add("reason", name);
            break;
        case EventType::Return:
            add("t", "Return");
            add("unit", N(unit));
            add("x", N(x));
            add("y", N(y));
            break;
        case EventType::MaxHp:
            add("t", "MaxHp");
            add("unit", N(unit));
            add("maxHp", N(maxHp));
            add("hp", N(hp));
            break;
        case EventType::Zone:
            add("t", "Zone");
            add("unit", N(unit));
            add("x", N(x));
            add("y", N(y));
            add("radius", N(radius));
            add("lands", N(lands));
            break;
        case EventType::Overtime: add("t", "Overtime"); break;
        case EventType::End:
            add("t", "End");
            add("winner", name);
            add("reason", reason);
            break;
    }
    return Table(std::move(f));
}

bool Simulate(const Setup& setup, Log& out, std::string* error) {
    Sim sim(setup);
    return sim.Run(out, error);
}

}  // namespace w2f::v2
