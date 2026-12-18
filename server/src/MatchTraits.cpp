// The origins' match rules: what lasts between fights, for one player at a time. A 1:1 port of w2f-roblox
// src/Shared/Match/Origins.luau (the fight does the combat part: V2Sim), except Najmi, which follows the newer design
// (docs/design/ROSTER_V2.md "Najmi", 2026-12-18):
//   * Selini: the path (picked for every player from the match seed), XP after player combats (Enlightenment) or gold for takedowns
//     (Prosperity);
//   * Najmi: the Win / Lose side, star dust after player combats, the cash-out window and its rewards (prototypes of the side);
//   * Hexagon: a module offer while the player has fewer modules than the breakpoint's slots; installed modules ride into every fight;
//   * Nature: plants on free board cells, following the breakpoint (they take no slot and never leave the board);
//   * Phaisa: Vyolith joins after 2 player combats at (4) and leaves when (4) is gone; at (5) and level 9+ the Phaisa Queen is offered
//     in the special shop slot;
//   * Crown of the Seed: one more board slot for each one on a fielded unit (PlayerState::SyncBoardCapacity).
// The trait tiers' match keys (seliniXp, starDustPercent, moduleSlots, plantKinds, phaisaReward ...) come from data/v2/traits.json.
// Everything is deterministic: random picks use their own RNG streams (Rng.h).

#include <algorithm>
#include <map>
#include <set>

#include "w2f/MatchManager.h"
#include "w2f/Trait.h"
#include "w2f/V2Data.h"

namespace w2f {

namespace {

constexpr int kOfferSize = 3;            // Origins.OFFER_SIZE
constexpr int kQueenLevel = 9;           // Origins.QUEEN_LEVEL
constexpr int kVyolithCombats = 2;       // Origins.VYOLITH_COMBATS
constexpr int kColumnsFromCentre[kBoardColumns] = {3, 2, 4, 1, 5, 0, 6};

// Najmi (ROSTER_V2): dust per matching result = 4 + 1 per earlier result of the streak (max +4), Lose side +2; +2 per Najmi takedown
// (max +6); the window opens at 2 results in a row; a cash-out spends everything for the highest tier the dust reaches.
constexpr int kDustBase = 4;
constexpr int kDustStreakMax = 4;
constexpr int kDustLoseBonus = 2;
constexpr int kDustPerTakedown = 2;
constexpr int kDustTakedownMax = 6;
constexpr int kWindowStreak = 2;
constexpr int kMaxPrototypes = 3;
constexpr int kNoPrototypeGold = 8;      // the Prototype part when none is left to give
struct CashOutTier {
    int dust;            // the least dust for this tier
    int gold;
    bool prototype;
    int components;      // random components
    int championCost;    // a random champion of this cost from the pool (0 = none)
};
constexpr CashOutTier kCashOuts[] = {
    {0, 3, false, 0, 0},  {15, 3, false, 1, 0}, {30, 2, true, 0, 0},
    {50, 5, true, 1, 0},  {75, 8, true, 0, 4},  {110, 12, true, 1, 5},
};
constexpr int kCashOutTiers = static_cast<int>(sizeof(kCashOuts) / sizeof(kCashOuts[0]));

int CashOutTierFor(int dust) {
    int tier = 1;
    for (int t = 0; t < kCashOutTiers; ++t) tier = dust >= kCashOuts[t].dust ? t + 1 : tier;
    return tier;
}

// The traits a roster unit carries: its champion's, then its emblems' (never one it has).
std::vector<std::string> UnitTraits(const UnitInstance& u, const ItemDatabase* items) {
    std::vector<std::string> out = u.champion->traits;
    if (items == nullptr) return out;
    for (ItemId item : u.items) {
        const ItemDefinition* def = item != 0 ? items->Find(item) : nullptr;
        if (def == nullptr) continue;
        for (const std::string& t : def->grantsTraits) {
            if (std::find(out.begin(), out.end(), t) == out.end()) out.push_back(t);
        }
    }
    return out;
}

// Traits.CountEntries over the player's fielded units (plants excluded; emblems included; the Orb of Echoes counts classes twice).
std::map<std::string, int> BoardCounts(const PlayerState& player, const ItemDatabase* items, const v2::Data* data) {
    std::map<std::string, std::set<ChampionId>> seen;
    std::map<std::string, int> counts;
    for (const UnitInstance& u : player.Roster().Units()) {
        if (u.location != LocationType::Board || u.champion == nullptr || u.champion->plant || u.champion->summon) continue;
        bool twice = false;
        if (items != nullptr) {
            for (ItemId item : u.items) {
                const ItemDefinition* def = item != 0 ? items->Find(item) : nullptr;
                twice = twice || (def != nullptr && def->classCountsTwice);
            }
        }
        for (const std::string& name : UnitTraits(u, items)) {
            const v2::TraitDef* def = data != nullptr ? data->Trait(name) : nullptr;
            if (data != nullptr && def == nullptr) continue;
            if (seen[name].insert(u.champion->id).second) counts[name] += 1;
            if (def != nullptr && def->kind == v2::TraitKind::Class && twice) counts[name] += 1;
        }
    }
    return counts;
}

int TierOf(const std::vector<int>& breakpoints, int count) {
    int tier = 0;
    for (std::size_t i = 0; i < breakpoints.size(); ++i) tier = count >= breakpoints[i] ? static_cast<int>(i) + 1 : tier;
    return tier;
}

const ChampionDefinition* Owned(const PlayerState& player, ChampionId champion, UnitId* unit = nullptr) {
    for (const UnitInstance& u : player.Roster().Units()) {
        if (u.champion != nullptr && u.champion->id == champion) {
            if (unit != nullptr) *unit = u.id;
            return u.champion;
        }
    }
    return nullptr;
}

}  // namespace

// ---- Reading the board ---------------------------------------------------------------------------------------------------

namespace {
// Traits.TierMods: the merged mods (members + team) of the trait's active tier on the player's board, to read match keys; empty if inactive.
v2::Mods TierMods(const PlayerState& player, const ItemDatabase* items, const v2::Data& data, const std::string& name) {
    v2::Mods out;
    const v2::TraitDef* def = data.Trait(name);
    if (def == nullptr) return out;
    const std::map<std::string, int> counts = BoardCounts(player, items, &data);
    const auto it = counts.find(name);
    const int tier = it != counts.end() ? TierOf(def->breakpoints, it->second) : 0;
    if (tier <= 0 || static_cast<std::size_t>(tier) > def->tiers.size()) return out;
    const v2::TraitTier& t = def->tiers[static_cast<std::size_t>(tier - 1)];
    out.Add(t.members.Flat());
    out.Add(t.team.Flat());
    return out;
}

int Key(const v2::Mods& mods, v2::Mod key) { return static_cast<int>(mods.Get(key)); }

// The special champion of a kind by name (Vyolith, Phaisa Queen), or 0.
ChampionId Special(const v2::Data& data, const char* name) {
    for (std::int64_t id : data.specialIds) {
        const v2::ChampionDef* def = data.Champion(id);
        if (def != nullptr && def->name == name) return static_cast<ChampionId>(id);
    }
    return 0;
}
}  // namespace

void MatchManager::ChooseSeliniPaths() {
    Rng rng(seed_, kRngStreamSelini);
    for (int seat = 0; seat < config_.match.playerCount; ++seat) {   // one roll per seat, in seat order
        PlayerState* p = players_.Get(static_cast<PlayerId>(seat));
        const SeliniPath path = rng.NextBelow(2) == 0 ? SeliniPath::Enlightenment : SeliniPath::Prosperity;
        if (p != nullptr && origins_ != nullptr) p->TraitsMutable().seliniPath = path;
    }
}

const TraitChoice& MatchManager::PendingTraitChoice(PlayerId player) const {
    static const TraitChoice kNone;
    return player < choices_.size() ? choices_[player] : kNone;
}

int MatchManager::TraitTier(PlayerId player, const TraitDefinition& trait, int* countOut) const {
    const PlayerState* p = players_.Get(player);
    const std::map<std::string, int> counts = p != nullptr ? BoardCounts(*p, items_, origins_) : std::map<std::string, int>{};
    const auto it = counts.find(trait.name);
    const int count = it != counts.end() ? it->second : 0;
    if (countOut) *countOut = count;
    std::vector<int> breakpoints;
    for (const TraitBreakpoint& bp : trait.breakpoints) breakpoints.push_back(bp.count);
    return TierOf(breakpoints, count);
}

// ---- Upkeep (Planning: at its start and after every accepted action) ----------------------------------------------------

void MatchManager::AfterRosterChange(PlayerId id) {
    PlayerState* p = players_.Get(id);
    if (p == nullptr || !p->IsAlive()) return;
    if (origins_ != nullptr && phase_ == MatchPhase::Planning) Upkeep(*p);
    CheckUnlocks(*p);
}

// Unlockable champions: once the star levels of the rule's trait on the board add up to enough while the player is at the level, the
// champion can appear in their shop for the rest of the match. (No v2 champion is gated.)
void MatchManager::CheckUnlocks(PlayerState& player) {
    for (const ChampionDefinition& def : database_.All()) {
        if (!def.unlock.Gated() || player.HasUnlocked(def.id) || player.Level() < def.unlock.playerLevel) continue;
        int stars = 0;
        for (const UnitInstance& u : player.Roster().Units()) {
            if (u.location != LocationType::Board || u.champion == nullptr || u.champion->summon || u.champion->plant) continue;
            if (std::find(u.champion->traits.begin(), u.champion->traits.end(), def.unlock.trait) != u.champion->traits.end()) stars += u.starLevel;
        }
        if (stars < def.unlock.starLevel) continue;
        player.TraitsMutable().unlocked.push_back(def.id);
        for (IMatchListener* listener : listeners_) listener->OnChampionUnlocked(player.Id(), def.id);
    }
}

// Origins.Upkeep: plants, board slots, Vyolith's stay, the special shop offer, a Hexagon module offer, a Najmi cash-out offer.
void MatchManager::Upkeep(PlayerState& player) {
    const v2::Data& data = *origins_;
    SyncPlants(player);
    player.SyncBoardCapacity();
    const int phaisa = Key(TierMods(player, items_, data, "Phaisa"), v2::Mod::phaisaReward);
    UnitId vyolith = kInvalidUnitId;
    if (const ChampionId id = Special(data, "Vyolith"); id != 0 && Owned(player, id, &vyolith) != nullptr && phaisa < 1) {
        player.RemoveGrantedUnit(vyolith);
    }
    if (const ChampionDefinition* queen = database_.Find(Special(data, "Phaisa Queen")); queen != nullptr && !IsShopClosed()) {
        if (phaisa >= 2 && player.Level() >= kQueenLevel && Owned(player, queen->id) == nullptr) player.Shop().OfferSpecial(queen);
        else player.Shop().WithdrawSpecial(queen);
    }
    OfferModule(player);
    OfferCashOut(player);
}

// Plants follow the Nature breakpoint: the first `plantKinds` plants (by id) stand on the board, the rest go. A missing plant grows on a
// free cell: tanks in the front row, the rest in the back row, centre first; a full board waits.
void MatchManager::SyncPlants(PlayerState& player) {
    const v2::Data& data = *origins_;
    const int kinds = Key(TierMods(player, items_, data, "Nature"), v2::Mod::plantKinds);
    std::vector<std::int64_t> plants;
    for (std::int64_t id : data.specialIds) {
        const v2::ChampionDef* def = data.Champion(id);
        if (def != nullptr && def->special == v2::Special::Plant) plants.push_back(id);
    }
    std::sort(plants.begin(), plants.end());
    const std::size_t wanted = std::min(plants.size(), static_cast<std::size_t>(std::max(0, kinds)));
    const auto isWanted = [&](ChampionId id) { return std::find(plants.begin(), plants.begin() + static_cast<std::ptrdiff_t>(wanted), id) != plants.begin() + static_cast<std::ptrdiff_t>(wanted); };
    std::vector<UnitId> unwanted;
    for (const UnitInstance& u : player.Roster().Units()) {
        if (u.champion != nullptr && u.champion->plant && !isWanted(u.champion->id)) unwanted.push_back(u.id);
    }
    for (UnitId u : unwanted) player.RemoveGrantedUnit(u);
    for (std::size_t i = 0; i < wanted; ++i) {
        const ChampionDefinition* def = database_.Find(static_cast<ChampionId>(plants[i]));
        const v2::ChampionDef* v2def = data.Champion(plants[i]);
        if (def == nullptr || v2def == nullptr || Owned(player, def->id) != nullptr) continue;
        const bool front = v2def->role == v2::Role::Tank;
        bool placed = false;
        for (int pass = 0; pass < kBoardRows && !placed; ++pass) {
            const int y = front ? kBoardRows - 1 - pass : pass;
            for (int x : kColumnsFromCentre) {
                if (!placed && player.Roster().BoardAt(x, y) == nullptr) placed = player.GrantPlant(def, 1, x, y);
            }
        }
    }
}

// Hexagon: while the player has fewer modules than the breakpoint's slots, an offer of up to 3 modules not installed yet. It stays until
// answered (a Najmi cash-out on offer steps aside and comes back after).
void MatchManager::OfferModule(PlayerState& player) {
    TraitChoice& choice = choices_[player.Id()];
    if (choice.kind == TraitChoiceKind::Module) return;
    const v2::Data& data = *origins_;
    const v2::TraitDef* hexagon = data.Trait("Hexagon");
    const TraitProgress& tp = player.Traits();
    const int slots = Key(TierMods(player, items_, data, "Hexagon"), v2::Mod::moduleSlots);
    if (hexagon == nullptr || hexagon->modules.empty() || static_cast<int>(tp.modules.size()) >= slots) return;
    std::vector<std::uint32_t> pool;   // module ids = 1-based index into the trait's modules
    for (std::size_t m = 0; m < hexagon->modules.size(); ++m) {
        const std::uint32_t id = static_cast<std::uint32_t>(m + 1);
        if (std::find(tp.modules.begin(), tp.modules.end(), id) == tp.modules.end()) pool.push_back(id);
    }
    if (pool.empty()) return;
    Rng rng(seed_, kRngStreamTraitBase + static_cast<std::uint64_t>(round_) * 16u + player.Id() + 4096u * tp.modules.size());
    choice = TraitChoice{};
    choice.kind = TraitChoiceKind::Module;
    choice.trait = hexagon->id;
    choice.tier = 1;
    while (!pool.empty() && static_cast<int>(choice.options.size()) < kOfferSize) {   // Origins `pick`
        const std::size_t pick = rng.NextBelow(static_cast<std::uint32_t>(pool.size()));
        choice.options.push_back(pool[pick]);
        pool.erase(pool.begin() + static_cast<std::ptrdiff_t>(pick));
    }
    for (IMatchListener* listener : listeners_) listener->OnTraitChoiceOffered(player.Id(), choice);
}

// Najmi: while the window is open (2+ results in a row on the player's side) a cash-out is on offer in Planning. Options = the side's
// prototypes the player may still get, or {0} when this cash-out gives none.
void MatchManager::OfferCashOut(PlayerState& player) {
    TraitChoice& choice = choices_[player.Id()];
    if (choice.kind == TraitChoiceKind::Module) return;
    const v2::Data& data = *origins_;
    const v2::TraitDef* najmi = data.Trait("Najmi");
    const TraitProgress& tp = player.Traits();
    if (najmi == nullptr || tp.sideStreak < kWindowStreak) {
        if (choice.kind == TraitChoiceKind::Prototype) {
            choice = TraitChoice{};
            for (IMatchListener* listener : listeners_) listener->OnTraitChoiceOffered(player.Id(), choice);
        }
        return;
    }
    TraitChoice offer;
    offer.kind = TraitChoiceKind::Prototype;
    offer.trait = najmi->id;
    offer.tier = CashOutTierFor(tp.starDust);
    const CashOutTier& rule = kCashOuts[offer.tier - 1];
    offer.bonusGold = rule.gold;
    if (rule.prototype) {
        const char* side = tp.najmiSide == NajmiSide::Win ? "Win" : "Lose";
        for (const auto& [id, item] : data.items) {
            const bool held = std::find(tp.prototypes.begin(), tp.prototypes.end(), static_cast<ItemId>(id)) != tp.prototypes.end();
            if (item.kind == v2::ItemKind::Prototype && item.side == side && !held) offer.options.push_back(static_cast<std::uint32_t>(id));
        }
        if (static_cast<int>(tp.prototypes.size()) >= kMaxPrototypes) offer.options.clear();
        if (offer.options.empty()) offer.bonusGold += kNoPrototypeGold;
    }
    if (offer.options.empty()) offer.options.push_back(0);
    if (offer == choice) return;
    choice = offer;
    for (IMatchListener* listener : listeners_) listener->OnTraitChoiceOffered(player.Id(), choice);
}

// ---- After a fight ------------------------------------------------------------------------------------------------------

// Origins.AfterFight, after one of the player's player combats (a ghost fight counts for its home side; creep rounds never come here):
// Selini pays its path, Najmi collects dust and moves the streak, Phaisa counts towards Vyolith.
void MatchManager::GrantTraitRewards(PlayerState& player, const CombatOutcome& outcome, bool home) {
    if (origins_ == nullptr || !player.IsAlive()) return;
    const v2::Data& data = *origins_;
    TraitProgress& tp = player.TraitsMutable();
    TraitRewards rewards;
    // Takedowns by this player's units that carry `trait` (Death events whose killer is one of them).
    const auto takedowns = [&](const char* trait) {
        int n = 0;
        for (const auto& [unitId, kills] : outcome.kills) {
            const UnitInstance* u = player.Roster().Find(unitId);
            if (u == nullptr) continue;
            const std::vector<std::string> traits = UnitTraits(*u, items_);
            if (std::find(traits.begin(), traits.end(), trait) != traits.end()) n += kills;
        }
        return n;
    };
    const v2::Mods selini = TierMods(player, items_, data, "Selini");
    if (Key(selini, v2::Mod::seliniBase) > 0) {
        if (tp.seliniPath == SeliniPath::Enlightenment) {
            rewards.xp += Key(selini, v2::Mod::seliniXp);
        } else {
            tp.takedownCounter += takedowns("Selini");
            const int per = std::max(1, Key(selini, v2::Mod::seliniTakedowns));
            while (tp.takedownCounter >= per) {
                tp.takedownCounter -= per;
                tp.traitGold += 1;
                rewards.gold += 1;
            }
        }
    }
    // Najmi (ROSTER_V2, 2026-12-18): only while Najmi is active on the board. Draws pay nothing and keep the streak.
    const int dustPercent = Key(TierMods(player, items_, data, "Najmi"), v2::Mod::starDustPercent);
    if (dustPercent > 0 && outcome.winner != CombatWinner::Draw) {
        const bool won = outcome.winner == (home ? CombatWinner::Home : CombatWinner::Away);
        const bool winSide = tp.najmiSide == NajmiSide::Win;
        int dust = std::min(kDustTakedownMax, kDustPerTakedown * takedowns("Najmi"));   // either way
        if (won == winSide) {
            dust += kDustBase + std::min(kDustStreakMax, tp.sideStreak) + (winSide ? 0 : kDustLoseBonus);
            tp.sideStreak += 1;
        } else {
            tp.sideStreak = 0;   // the window closes; the dust stays
        }
        dust = dust * dustPercent / 100;
        tp.starDust += dust;
        rewards.starDust += dust;
    }
    if (Key(TierMods(player, items_, data, "Phaisa"), v2::Mod::phaisaReward) >= 1) {
        tp.phaisaCombats += 1;
        const ChampionDefinition* vyolith = database_.Find(Special(data, "Vyolith"));
        if (vyolith != nullptr && tp.phaisaCombats >= kVyolithCombats && Owned(player, vyolith->id) == nullptr && player.CanAcquire(vyolith)) {
            player.AcquireUnit(vyolith, 0);
            rewards.unit = vyolith->id;
        }
    }
    if (rewards.xp > 0) player.AddXp(rewards.xp);
    if (rewards.gold > 0) player.AddGold(rewards.gold);
    if (rewards.Any()) {
        for (IMatchListener* listener : listeners_) listener->OnTraitRewards(player.Id(), rewards);
    }
}

// ---- Choices ------------------------------------------------------------------------------------------------------------

// Najmi's cash-out: everything the tier pays, then dust = 0 and the streak starts again. Random parts use the player's najmi stream.
void MatchManager::CashOut(PlayerState& player, std::uint32_t prototype) {
    TraitProgress& tp = player.TraitsMutable();
    const CashOutTier& rule = kCashOuts[CashOutTierFor(tp.starDust) - 1];
    Rng rng(seed_, kRngStreamNajmiBase + static_cast<std::uint64_t>(round_) * 16u + player.Id());
    int gold = 0;
    if (prototype != 0) {
        player.AddItemToBag(prototype);
        tp.prototypes.push_back(prototype);
    }
    if (items_ != nullptr) {
        std::vector<ItemId> components;
        for (const ItemDefinition& d : items_->All()) {
            if (items_->IsComponent(d.id) && !d.IsCombined()) components.push_back(d.id);
        }
        for (int k = 0; k < rule.components && !components.empty(); ++k) {
            player.AddItemToBag(components[rng.NextBelow(static_cast<std::uint32_t>(components.size()))]);
        }
    }
    if (rule.championCost > 0) {
        // A random copy of that cost from the pool; with no room, its cost in gold (and the copy stays in the pool).
        std::vector<const ChampionDefinition*> candidates;
        std::uint32_t total = 0;
        for (const ChampionDefinition& d : database_.All()) {
            if (d.IsPooled() && d.cost == rule.championCost && pool_.Remaining(d.id) > 0) {
                candidates.push_back(&d);
                total += static_cast<std::uint32_t>(pool_.Remaining(d.id));
            }
        }
        if (total > 0) {
            std::uint32_t roll = rng.NextBelow(total);
            const ChampionDefinition* pick = candidates.back();
            for (const ChampionDefinition* d : candidates) {
                const std::uint32_t n = static_cast<std::uint32_t>(pool_.Remaining(d->id));
                if (roll < n) {
                    pick = d;
                    break;
                }
                roll -= n;
            }
            if (player.CanAcquire(pick) && pool_.Take(pick, 1)) player.AcquireUnit(pick, 0);
            else gold += pick->cost;
        } else {
            gold += rule.championCost;
        }
    }
    const TraitChoice& offered = choices_[player.Id()];
    gold += offered.bonusGold;
    player.AddGold(gold);
    tp.starDust = 0;
    tp.sideStreak = 0;
}

ActionResult MatchManager::ResolveTraitChoice(PlayerId id, int index, bool automatic) {
    PlayerState* p = players_.Get(id);
    if (p == nullptr) return ActionResult::InvalidPlayer;
    if (!p->IsAlive()) return ActionResult::PlayerEliminated;
    TraitChoice& open = choices_[id];
    if (!open.Pending()) return ActionResult::AlreadyPicked;
    if (index == -1 ? open.kind != TraitChoiceKind::Prototype : (index < 0 || static_cast<std::size_t>(index) >= open.options.size())) {
        return ActionResult::InvalidSlot;
    }
    if (open.kind == TraitChoiceKind::Prototype && index >= 0 && phase_ != MatchPhase::Planning) return ActionResult::WrongPhase;
    const TraitChoice choice = open;
    if (index >= 0) {
        const std::uint32_t picked = choice.options[static_cast<std::size_t>(index)];
        if (choice.kind == TraitChoiceKind::Module) p->TraitsMutable().modules.push_back(picked);
        else CashOut(*p, picked);
    }
    open = TraitChoice{};
    for (IMatchListener* listener : listeners_) listener->OnTraitChoiceResolved(id, choice, index, automatic);
    // A module: the next one may be waiting, then a cash-out it pushed aside. A cash-out put off (-1) comes back next Planning.
    if (choice.kind == TraitChoiceKind::Module) AfterRosterChange(id);
    return ActionResult::Ok;
}

ActionResult MatchManager::TryPickTraitChoice(PlayerId player, int index) {
    PlayerState* p = nullptr;
    const ActionResult check = ResolveActor(player, p, ActorRule::Shop);
    if (check != ActionResult::Ok) return check;
    return ResolveTraitChoice(player, index, false);
}

// A Combat begins: a cash-out still on offer is put off (the window is a Planning thing); a module offer stays.
void MatchManager::SettleTraitChoices() {
    for (PlayerId id : players_.AlivePlayerIds()) {
        if (choices_[id].kind == TraitChoiceKind::Prototype) ResolveTraitChoice(id, -1, true);
    }
}

}  // namespace w2f
