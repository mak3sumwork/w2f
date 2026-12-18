#include "w2f/MatchManager.h"

#include <algorithm>
#include <cassert>

#include "w2f/Hash.h"
#include "w2f/ShopManager.h"

namespace w2f {

std::unique_ptr<MatchManager> MatchManager::Create(const GameConfig& config, const ChampionDatabase& database,
                                                   std::uint64_t seed, std::unique_ptr<ICombatSimulator> simulator,
                                                   std::string* error, const ItemDatabase* items, const EncounterDatabase* encounters,
                                                   const MotherNatureDatabase* motherNature, const TraitDatabase* traits,
                                                   const v2::Data* origins) {
    if (!config.Validate(error)) return nullptr;
    // Private ctor: can't use make_unique.
    return std::unique_ptr<MatchManager>(
        new MatchManager(config, database, seed, std::move(simulator), items, encounters, motherNature, traits, origins));
}

MatchManager::MatchManager(const GameConfig& config, const ChampionDatabase& database, std::uint64_t seed,
                           std::unique_ptr<ICombatSimulator> simulator, const ItemDatabase* items, const EncounterDatabase* encounters,
                           const MotherNatureDatabase* motherNature, const TraitDatabase* traits, const v2::Data* origins)
    : config_(config),
      database_(database),
      items_(items),
      encounters_(encounters),
      motherNature_(motherNature),
      traits_(traits),
      seed_(seed),
      rng_(seed, kRngStreamMatch),
      pool_(database, config.pool),
      players_(config.match.playerCount, config.player, config.shop, pool_, seed, static_cast<IPlayerListener*>(this), items),
      simulator_(std::move(simulator)),
      gifts_(static_cast<std::size_t>(config.match.playerCount)),
      origins_(origins),
      choices_(static_cast<std::size_t>(config.match.playerCount)) {
    ChooseSeliniPaths();
}

// ---- Listeners ---------------------------------------------------------------------------

void MatchManager::AddListener(IMatchListener* listener) {
    if (listener != nullptr) listeners_.push_back(listener);
}

void MatchManager::RemoveListener(IMatchListener* listener) {
    listeners_.erase(std::remove(listeners_.begin(), listeners_.end(), listener), listeners_.end());
}

// ---- State machine -----------------------------------------------------------------------

void MatchManager::Start() {
    if (phase_ != MatchPhase::NotStarted) return;
    round_ = 1;
    DealOpeningUnits();
    BeginRound();
}

// The opening: every living player, in seat order, is dealt one random unit of each cost the config lists, taken from the shared pool like
// any other copy. A tier that has run dry is skipped; a unit that does not fit in the roster goes back.
void MatchManager::DealOpeningUnits() {
    if (config_.match.openingUnitCosts.empty()) return;
    Rng rng(seed_, kRngStreamOpening);
    for (int seat = 0; seat < players_.PlayerCount(); ++seat) {
        PlayerState* p = players_.Get(static_cast<PlayerId>(seat));
        if (p == nullptr || !p->IsAlive()) continue;
        for (int cost : config_.match.openingUnitCosts) {
            if (pool_.RemainingInTier(cost) <= 0) continue;
            const ChampionDefinition* champion = pool_.DrawFromTier(cost, rng);
            if (champion == nullptr) continue;
            if (p->CanAcquire(champion)) p->AcquireUnit(champion, 0);
            else pool_.Return(champion, 1);
        }
    }
}

void MatchManager::Tick() {
    if (phase_ == MatchPhase::NotStarted || phase_ == MatchPhase::MatchOver) return;
    ++ticksInPhase_;
    // Mother Nature's phase ends as soon as everybody has chosen (or had nothing to choose from), or when the time is up.
    if (phase_ == MatchPhase::MotherNature && AllGiftsSettled()) {
        AdvancePhase();
        return;
    }
    if (ticksInPhase_ >= PhaseDuration(phase_)) AdvancePhase();
}

int MatchManager::PhaseDuration(MatchPhase phase) const {
    switch (phase) {
        case MatchPhase::MotherNature: return config_.match.motherNatureTicks;
        case MatchPhase::Planning: return config_.match.planningTicks;
        case MatchPhase::Combat: return combatPhaseTicks_ > 0 ? combatPhaseTicks_ : config_.match.combatTicks;
        case MatchPhase::Resolution: return config_.match.resolutionTicks;
        case MatchPhase::NotStarted:
        case MatchPhase::MatchOver: break;
    }
    return 0;
}

int MatchManager::TicksRemainingInPhase() const {
    return std::max(PhaseDuration(phase_) - ticksInPhase_, 0);
}

void MatchManager::BeginRound() {
    // Income is paid when a round begins, from the gold/streak the player finished the last one with.
    players_.GrantRoundIncome(round_);
    EnterPhase(IsMotherNatureRound() ? MatchPhase::MotherNature : MatchPhase::Planning);
}

void MatchManager::AdvancePhase() {
    switch (phase_) {
        case MatchPhase::MotherNature:
            FinishGiftPhase();   // whoever has not chosen gets the first offer; the offers nobody took go back
            EnterPhase(MatchPhase::Planning);
            break;
        case MatchPhase::Planning: EnterPhase(MatchPhase::Combat); break;
        case MatchPhase::Combat: EnterPhase(MatchPhase::Resolution); break;
        case MatchPhase::Resolution:
            if (players_.AliveCount() <= 1) {
                EnterPhase(MatchPhase::MatchOver);
            } else {
                ++round_;
                BeginRound();
            }
            break;
        case MatchPhase::NotStarted:
        case MatchPhase::MatchOver: break;
    }
}

void MatchManager::EnterPhase(MatchPhase next) {
    const MatchPhase previous = phase_;
    phase_ = next;
    ticksInPhase_ = 0;

    switch (next) {
        case MatchPhase::MotherNature:
            GenerateGifts();
            break;
        case MatchPhase::Planning:
            // The shop opens in every Planning phase, a Mother Nature round's too (after the gift phase).
            if (IsShopClosed()) players_.CloseAllShops();
            else players_.RefreshAllShops();
            for (PlayerId id : players_.AlivePlayerIds()) AfterRosterChange(id);   // plants, module offers, the Queen
            if (config_.snapshot.atPlanningStart) TakeAutoSnapshot();
            break;
        case MatchPhase::Combat:
            SettleTraitChoices();
            BuildMatchups();
            RunCombat();
            break;
        case MatchPhase::Resolution:
            ApplyCombatOutcomes();
            break;
        case MatchPhase::MatchOver:
            EndMatch();
            break;
        case MatchPhase::NotStarted:
            break;
    }

    for (IMatchListener* listener : listeners_) listener->OnPhaseChanged(previous, next, round_);
    if (next == MatchPhase::MatchOver) {
        for (IMatchListener* listener : listeners_) listener->OnMatchEnded(winner_);
    }
}

// ---- Combat flow (matchmaking + applying results; the fighting itself is external) --------

void MatchManager::BuildMatchups() {
    matchups_.clear();
    std::vector<PlayerId> ids = players_.AlivePlayerIds();

    if (config_.match.IsPveRound(round_)) {
        // Everyone fights the same monster board (each on their own copy of it). Its own random stream, so a PvE round never
        // disturbs the shuffle of the PvP rounds around it.
        std::uint32_t encounter = 0;
        if (encounters_ != nullptr) {
            const StageRound sr = config_.match.StageOf(round_);
            const std::uint32_t roll = Rng(seed_, kRngStreamPveBase + static_cast<std::uint64_t>(round_)).Next32();
            if (const EncounterDefinition* e = encounters_->Select(sr.stage, sr.roundInStage, roll)) encounter = e->id;
        }
        for (PlayerId id : ids) matchups_.push_back(Matchup{id, kInvalidPlayerId, false, true, encounter});
        return;
    }
    rng_.Shuffle(ids);

    for (std::size_t i = 0; i + 1 < ids.size(); i += 2) {
        matchups_.push_back(Matchup{ids[i], ids[i + 1], false});
    }
    if (ids.size() % 2 == 1) {
        // Odd one out fights a ghost of a random other living player.
        const PlayerId lonely = ids.back();
        const PlayerId ghostOf = ids[rng_.NextBelow(static_cast<std::uint32_t>(ids.size() - 1))];
        matchups_.push_back(Matchup{lonely, ghostOf, true});
    }
}

int MatchManager::ComputeCombatTicks() const {
    const MatchConfig& m = config_.match;
    if (!m.combatEndsWithFights) return m.combatTicks;
    int lastEnd = 0;
    for (const CombatOutcome& outcome : outcomes_) lastEnd = std::max(lastEnd, outcome.log.endTick);
    return std::min(m.combatTicks, std::max(m.combatMinTicks, lastEnd + m.combatLingerTicks));
}

void MatchManager::RunCombat() {
    outcomes_.clear();
    if (simulator_) {
        const CombatContext context{round_, Rng(seed_, kRngStreamCombatBase + static_cast<std::uint64_t>(round_)).Next64(),
                                    players_, matchups_, config_.match.combatTicks, encounters_, &database_};
        outcomes_ = simulator_->Simulate(context);
    } else {
        for (const Matchup& m : matchups_) {
            CombatOutcome draw;
            draw.matchup = m;
            outcomes_.push_back(std::move(draw));
        }
    }
    combatPhaseTicks_ = ComputeCombatTicks();
    for (const CombatOutcome& outcome : outcomes_) {
        for (IMatchListener* listener : listeners_) listener->OnCombatSimulated(round_, outcome);
    }
}

void MatchManager::ApplyCombatOutcomes() {
    Rng dropRng(seed_, kRngStreamPveDropBase + static_cast<std::uint64_t>(round_));
    for (CombatOutcome& outcome : outcomes_) {
        PlayerState* home = players_.Get(outcome.matchup.home);
        if (home == nullptr) continue;  // Defensive: bad data from a simulator.
        outcome.damageToLoser = 0;
        outcome.drop = PveDrop{};

        if (outcome.matchup.awayIsMonsters) {
            // PvE: the encounter's guaranteed loot is paid win or lose, a win adds one random drop; from MatchConfig::pveLossDamageFromStage a loss
            // costs health (demo 1.7); streaks are left alone.
            outcome.loot.clear();
            GrantGuaranteedDrops(*home, outcome.matchup.encounter, dropRng, outcome.loot);
            if (outcome.winner == CombatWinner::Home) {
                outcome.drop = GrantPveDrop(*home, outcome.matchup.encounter, dropRng);
                if (outcome.drop.type != PveDropType::None) {
                    for (IMatchListener* listener : listeners_) listener->OnPveDrop(outcome.matchup.home, outcome.drop);
                }
            } else if (outcome.winner == CombatWinner::Away && config_.match.pveLossDamageFromStage > 0 &&
                       config_.match.StageOf(round_).stage >= config_.match.pveLossDamageFromStage) {
                // demo 1.7: the monsters won -- that hurts like a lost fight (streaks are still left alone)
                const int damage = config_.PlayerDamage(round_, outcome.winnerSurvivors);
                home->ApplyDamage(damage);
                outcome.damageToLoser = damage;
                for (IMatchListener* listener : listeners_) listener->OnPlayerDamaged(home->Id(), damage, home->Health());
            }
            continue;   // creep rounds pay the origins nothing (Origins.AfterFight: player combats only)
        }

        PlayerState* away = players_.Get(outcome.matchup.away);
        if (away == nullptr) continue;
        const bool ghost = outcome.matchup.awayIsGhost;
        // The loser's damage: the stage's base plus a bit per unit the winner kept alive. Nobody takes it in a draw, or when
        // the loser is only a ghost.
        const int damage = config_.PlayerDamage(round_, outcome.winnerSurvivors);
        const auto hurt = [&](PlayerState& loser) {
            loser.ApplyDamage(damage);
            outcome.damageToLoser = damage;
            for (IMatchListener* listener : listeners_) listener->OnPlayerDamaged(loser.Id(), damage, loser.Health());
        };

        switch (outcome.winner) {
            case CombatWinner::Home:
                home->RecordRoundResult(RoundResult::Win);
                if (!ghost) {
                    away->RecordRoundResult(RoundResult::Loss);
                    hurt(*away);
                }
                break;
            case CombatWinner::Away:
                home->RecordRoundResult(RoundResult::Loss);
                hurt(*home);
                if (!ghost) away->RecordRoundResult(RoundResult::Win);
                break;
            case CombatWinner::Draw:
                home->RecordRoundResult(RoundResult::Draw);
                if (!ghost) away->RecordRoundResult(RoundResult::Draw);
                break;
        }
        GrantTraitRewards(*home, outcome, true);   // a ghost fight counts for the home side
        if (!ghost) GrantTraitRewards(*away, outcome, false);
    }

    // Eliminate everyone who hit 0 this round. If several fall at once, the one who took the
    // most overkill (lowest health) places worst; equal health -> higher seat id places worse.
    std::vector<PlayerId> dying;
    for (PlayerId id : players_.AlivePlayerIds()) {
        if (players_.Get(id)->Health() <= 0) dying.push_back(id);
    }
    std::sort(dying.begin(), dying.end(), [this](PlayerId a, PlayerId b) {
        const int ha = players_.Get(a)->Health();
        const int hb = players_.Get(b)->Health();
        return ha != hb ? ha < hb : a > b;
    });

    int placement = players_.AliveCount();
    for (PlayerId id : dying) {
        players_.EliminatePlayer(id, placement);  // Returns their units + shop to the pool.
        for (IMatchListener* listener : listeners_) listener->OnPlayerEliminated(id, placement);
        --placement;
    }
}

PveDrop MatchManager::GrantPveDrop(PlayerState& player, std::uint32_t encounterId, Rng& rng) {
    PveDrop none;
    const EncounterDefinition* encounter = encounters_ != nullptr ? encounters_->Find(encounterId) : nullptr;
    if (encounter == nullptr) return none;
    const std::vector<PveDropEntry>& table = encounters_->DropsFor(*encounter);

    // Lines that cannot pay out right now (no items loaded, every listed tier sold out) are skipped, so a drop is never wasted
    // on a line that has nothing to give.
    const auto usableTiers = [&](const PveDropEntry& entry) {
        std::vector<int> tiers;
        for (int tier : entry.tiers) {
            if (pool_.RemainingInTier(tier) > 0 && std::find(tiers.begin(), tiers.end(), tier) == tiers.end()) tiers.push_back(tier);
        }
        return tiers;
    };
    const auto itemChoices = [&](const PveDropEntry& entry) {
        std::vector<ItemId> choices = entry.items;
        if (choices.empty() && items_ != nullptr) {
            for (const ItemDefinition& def : items_->All()) {
                if (!def.IsConsumable()) choices.push_back(def.id);   // "any item" never means a consumable: those drop only where a table names them
            }
        }
        return choices;
    };
    std::vector<std::uint32_t> weights;
    std::uint32_t total = 0;
    for (const PveDropEntry& entry : table) {
        std::uint32_t w = static_cast<std::uint32_t>(entry.weight);
        if (entry.type == PveDropType::Champion && usableTiers(entry).empty()) w = 0;
        if (entry.type == PveDropType::Item && (items_ == nullptr || itemChoices(entry).empty())) w = 0;
        weights.push_back(w);
        total += w;
    }
    if (total == 0) return none;
    std::uint32_t roll = rng.NextBelow(total);
    std::size_t chosen = 0;
    while (roll >= weights[chosen]) roll -= weights[chosen++];
    return PayDropLine(player, table[chosen], rng);
}

void MatchManager::GrantGuaranteedDrops(PlayerState& player, std::uint32_t encounterId, Rng& rng, std::vector<PveDrop>& paid) {
    const EncounterDefinition* encounter = encounters_ != nullptr ? encounters_->Find(encounterId) : nullptr;
    if (encounter == nullptr) return;
    for (const PveDropEntry& entry : encounter->guaranteed) {
        for (int n = 0; n < entry.count; ++n) {
            const PveDrop drop = PayDropLine(player, entry, rng);
            if (drop.type == PveDropType::None) continue;
            paid.push_back(drop);
            for (IMatchListener* listener : listeners_) listener->OnPveDrop(player.Id(), drop);
        }
    }
}

PveDrop MatchManager::PayDropLine(PlayerState& player, const PveDropEntry& entry, Rng& rng) {
    PveDrop none;
    const auto usableTiers = [&](const PveDropEntry& e) {
        std::vector<int> tiers;
        for (int tier : e.tiers) {
            if (pool_.RemainingInTier(tier) > 0 && std::find(tiers.begin(), tiers.end(), tier) == tiers.end()) tiers.push_back(tier);
        }
        return tiers;
    };
    const auto itemChoices = [&](const PveDropEntry& e) {
        std::vector<ItemId> choices = e.items;
        if (choices.empty() && items_ != nullptr) {
            for (const ItemDefinition& def : items_->All()) {
                if (!def.IsConsumable()) choices.push_back(def.id);
            }
        }
        return choices;
    };
    if (entry.type == PveDropType::Champion && usableTiers(entry).empty()) return none;
    if (entry.type == PveDropType::Item && (items_ == nullptr || itemChoices(entry).empty())) return none;

    PveDrop drop;
    switch (entry.type) {
        case PveDropType::Gold: {
            const int span = entry.maxGold - entry.minGold + 1;
            drop.type = PveDropType::Gold;
            drop.gold = entry.minGold + static_cast<int>(rng.NextBelow(static_cast<std::uint32_t>(span)));
            player.AddGold(drop.gold);
            break;
        }
        case PveDropType::Champion: {
            const std::vector<int> tiers = usableTiers(entry);
            const ChampionDefinition* champion = pool_.DrawFromTier(tiers[rng.NextBelow(static_cast<std::uint32_t>(tiers.size()))], rng);
            if (champion == nullptr) return none;
            if (player.CanAcquire(champion)) {
                player.AcquireUnit(champion, 0);
                drop.type = PveDropType::Champion;
                drop.champion = champion->id;
            } else {
                // No room on the bench or board and no merge to make: the copy goes back and the player is paid its cost instead.
                pool_.Return(champion, 1);
                player.AddGold(champion->cost);
                drop.type = PveDropType::Gold;
                drop.gold = champion->cost;
            }
            break;
        }
        case PveDropType::Item: {
            const std::vector<ItemId> choices = itemChoices(entry);
            const ItemId item = choices[rng.NextBelow(static_cast<std::uint32_t>(choices.size()))];
            if (!player.AddItemToBag(item)) return none;
            drop.type = PveDropType::Item;
            drop.item = item;
            break;
        }
        case PveDropType::None: return none;
    }
    return drop;
}

// ---- Mother Nature ------------------------------------------------------------------------

const std::vector<GiftOffer>& MatchManager::GiftOffers(PlayerId player) const {
    static const std::vector<GiftOffer> kNone;
    return player < gifts_.size() ? gifts_[player].offers : kNone;
}

bool MatchManager::GiftSettled(PlayerId player) const { return player < gifts_.size() && gifts_[player].settled; }

// A gift that cannot be handed out right now (no item of its kind exists, every cost tier it lists is sold out) is never offered.
bool MatchManager::GiftUsable(const GiftDefinition& gift) const {
    switch (gift.type) {
        case GiftType::Gold:
        case GiftType::Xp:
        case GiftType::Heal: return true;
        case GiftType::Item: return items_ != nullptr && !GiftItemChoices(gift, *items_).empty();
        case GiftType::Unit:
            for (int cost : gift.CostsAt(config_.match.StageOf(round_).stage)) {
                if (pool_.RemainingInTier(cost) > 0) return true;
            }
            return false;
    }
    return false;
}

// Turns a gift into a concrete offer: rolls the item, or checks a copy of the champion out of the shared pool.
bool MatchManager::RealizeGift(const GiftDefinition& gift, Rng& rng, GiftOffer& out) {
    out = GiftOffer{};
    out.gift = gift.id;
    out.type = gift.type;
    switch (gift.type) {
        case GiftType::Gold:
        case GiftType::Xp:
        case GiftType::Heal:
            out.amount = gift.amount;
            return true;
        case GiftType::Item: {
            if (items_ == nullptr) return false;
            const std::vector<ItemId> choices = GiftItemChoices(gift, *items_);
            if (choices.empty()) return false;
            out.item = choices[rng.NextBelow(static_cast<std::uint32_t>(choices.size()))];
            return true;
        }
        case GiftType::Unit: {
            std::vector<int> costs;
            for (int cost : gift.CostsAt(config_.match.StageOf(round_).stage)) {   // (a unit's cost scales with the stage)
                if (pool_.RemainingInTier(cost) > 0 && std::find(costs.begin(), costs.end(), cost) == costs.end()) costs.push_back(cost);
            }
            if (costs.empty()) return false;
            out.champion = pool_.DrawFromTier(costs[rng.NextBelow(static_cast<std::uint32_t>(costs.size()))], rng);
            return out.champion != nullptr;
        }
    }
    return false;
}

// The MotherNature phase opens: every living player gets `options` distinct gifts from the tier in force this stage (chosen by weight, one
// roll stream for the round, players in seat order).
void MatchManager::GenerateGifts() {
    for (PlayerGifts& g : gifts_) g = PlayerGifts{};
    if (motherNature_ == nullptr) return;
    const MotherNatureTier& tier = motherNature_->TierFor(config_.match.StageOf(round_).stage);
    Rng rng(seed_, kRngStreamMotherNatureBase + static_cast<std::uint64_t>(round_));
    for (PlayerId id : players_.AlivePlayerIds()) {
        std::vector<const GiftDefinition*> candidates;
        for (const GiftDefinition& gift : tier.gifts) {
            if (GiftUsable(gift)) candidates.push_back(&gift);
        }
        PlayerGifts& mine = gifts_[id];
        while (static_cast<int>(mine.offers.size()) < motherNature_->Options() && !candidates.empty()) {
            std::uint32_t total = 0;
            for (const GiftDefinition* gift : candidates) total += static_cast<std::uint32_t>(gift->weight);
            std::uint32_t roll = rng.NextBelow(total);
            std::size_t chosen = 0;
            while (roll >= static_cast<std::uint32_t>(candidates[chosen]->weight)) roll -= static_cast<std::uint32_t>(candidates[chosen++]->weight);
            const GiftDefinition* gift = candidates[chosen];
            candidates.erase(candidates.begin() + static_cast<std::ptrdiff_t>(chosen));   // distinct options
            GiftOffer offer;
            if (RealizeGift(*gift, rng, offer)) mine.offers.push_back(offer);
        }
        mine.settled = mine.offers.empty();   // nothing on offer: nothing to wait for
        for (IMatchListener* listener : listeners_) listener->OnGiftsOffered(id, mine.offers);
    }
}

bool MatchManager::AllGiftsSettled() const {
    for (PlayerId id : players_.AlivePlayerIds()) {
        if (!gifts_[id].settled) return false;
    }
    return true;
}

// The unit copies on offer that were not taken go back to the shared pool.
void MatchManager::ReleaseOffers(PlayerId player) {
    PlayerGifts& mine = gifts_[player];
    for (const GiftOffer& offer : mine.offers) {
        if (offer.champion != nullptr) {
            const bool returned = pool_.Return(offer.champion, 1);
            assert(returned);
            (void)returned;
        }
    }
    mine.offers.clear();
}

ActionResult MatchManager::PickGift(PlayerId player, std::size_t index, bool automatic) {
    PlayerState* p = players_.Get(player);
    if (p == nullptr) return ActionResult::InvalidPlayer;
    if (!p->IsAlive()) return ActionResult::PlayerEliminated;
    PlayerGifts& mine = gifts_[player];
    if (mine.settled) return ActionResult::AlreadyPicked;   // (also the answer when nothing was on offer: there is nothing left to take)
    if (index >= mine.offers.size()) return ActionResult::InvalidSlot;

    const GiftOffer taken = mine.offers[index];
    mine.offers.erase(mine.offers.begin() + static_cast<std::ptrdiff_t>(index));
    ReleaseOffers(player);   // the rest are gone
    mine.settled = true;

    int goldConverted = 0;
    switch (taken.type) {
        case GiftType::Gold: p->AddGold(taken.amount); break;
        case GiftType::Xp: p->AddXp(taken.amount); break;
        case GiftType::Heal: p->Heal(taken.amount); break;
        case GiftType::Item: p->AddItemToBag(taken.item); break;
        case GiftType::Unit:
            if (p->CanAcquire(taken.champion)) {
                p->AcquireUnit(taken.champion, 0);
            } else {
                // No room on the bench or board and no merge to make: the copy goes back and the player is paid its cost instead
                // (the same rule as a PvE champion drop).
                pool_.Return(taken.champion, 1);
                p->AddGold(taken.champion->cost);
                goldConverted = taken.champion->cost;
            }
            break;
    }
    for (IMatchListener* listener : listeners_) listener->OnGiftPicked(player, static_cast<int>(index), taken, automatic, goldConverted);
    return ActionResult::Ok;
}

ActionResult MatchManager::TryPickGift(PlayerId player, std::size_t index) {
    if (phase_ != MatchPhase::MotherNature) return ActionResult::WrongPhase;
    return PickGift(player, index, false);
}

// The phase is over: anyone who has not chosen receives the first offer, and nothing stays on offer.
void MatchManager::FinishGiftPhase() {
    for (PlayerId id : players_.AlivePlayerIds()) {
        if (!gifts_[id].settled) PickGift(id, 0, true);
    }
    for (PlayerId id = 0; id < gifts_.size(); ++id) ReleaseOffers(id);
    for (PlayerGifts& g : gifts_) g = PlayerGifts{};
}

void MatchManager::TakeAutoSnapshot() {
    autoSnapshot_ = Snapshot();
    autoSnapshotRound_ = round_;
    for (IMatchListener* listener : listeners_) listener->OnAutoSnapshot(round_, autoSnapshot_);
}

void MatchManager::EndMatch() {
    const std::vector<PlayerId> alive = players_.AlivePlayerIds();
    if (alive.size() == 1) {
        winner_ = alive.front();
        players_.Get(winner_)->SetPlacement(1);
        return;
    }
    // Everyone fell in the same round: the one holding placement 1 (least overkill) wins.
    for (int i = 0; i < players_.PlayerCount(); ++i) {
        if (players_.Get(static_cast<PlayerId>(i))->Placement() == 1) winner_ = static_cast<PlayerId>(i);
    }
}

// ---- Player actions ----------------------------------------------------------------------

// Which phases an action may run in. Planning: everything. Combat / Resolution: the shop (buy a champion -- onto the BENCH --, reroll, buy XP) and
// whatever touches only bench units; the board is locked, because its units are fighting (or have just fought).
ActionResult MatchManager::ResolveActor(PlayerId id, PlayerState*& outPlayer, ActorRule rule) {
    outPlayer = nullptr;
    const bool planning = phase_ == MatchPhase::Planning;
    const bool fighting = phase_ == MatchPhase::Combat || phase_ == MatchPhase::Resolution;
    if (!planning && !(fighting && rule != ActorRule::PlanningOnly)) return ActionResult::WrongPhase;
    PlayerState* player = players_.Get(id);
    if (player == nullptr) return ActionResult::InvalidPlayer;
    if (!player->IsAlive()) return ActionResult::PlayerEliminated;
    outPlayer = player;
    return ActionResult::Ok;
}

// True while the board is locked and `unit` is standing on it.
bool MatchManager::BoardUnitLocked(const PlayerState& player, UnitId unit) const {
    if (phase_ == MatchPhase::Planning) return false;
    const UnitInstance* u = player.Roster().Find(unit);
    return u != nullptr && u->location == LocationType::Board;
}

ActionResult MatchManager::TryRerollShop(PlayerId player) {
    PlayerState* p = nullptr;
    const ActionResult check = ResolveActor(player, p, ActorRule::Shop);
    if (check != ActionResult::Ok) return check;
    if (IsShopClosed()) return ActionResult::ShopClosed;
    const ActionResult result = p->Shop().TryReroll();
    if (result == ActionResult::Ok) AfterRosterChange(player);   // the Queen stays on offer while the player qualifies
    return result;
}

ActionResult MatchManager::TryBuyShopUnit(PlayerId player, std::size_t shopSlot) {
    PlayerState* p = nullptr;
    const ActionResult check = ResolveActor(player, p, ActorRule::Shop);
    if (check != ActionResult::Ok) return check;
    if (IsShopClosed()) return ActionResult::ShopClosed;
    p->SetBenchOnlyPurchases(phase_ != MatchPhase::Planning);   // a champion bought while the board is locked goes to the bench
    const ActionResult result = p->Shop().TryBuy(shopSlot);
    p->SetBenchOnlyPurchases(false);
    if (result == ActionResult::Ok) AfterRosterChange(player);
    return result;
}

ActionResult MatchManager::TrySetShopLock(PlayerId player, bool locked) {
    PlayerState* p = nullptr;
    const ActionResult check = ResolveActor(player, p, ActorRule::Shop);
    if (check != ActionResult::Ok) return check;
    p->SetShopLocked(locked);
    return ActionResult::Ok;
}

// Najmi's win/lose loop: pick the side in Planning. Switching starts the streak toward the cash-out window over (the dust is kept).
ActionResult MatchManager::TrySetNajmiSide(PlayerId player, NajmiSide side) {
    PlayerState* p = nullptr;
    const ActionResult check = ResolveActor(player, p, ActorRule::PlanningOnly);
    if (check != ActionResult::Ok) return check;
    TraitProgress& tp = p->TraitsMutable();
    if (tp.najmiSide != side) {
        tp.najmiSide = side;
        tp.sideStreak = 0;
        AfterRosterChange(player);   // the cash-out window closes
    }
    return ActionResult::Ok;
}

ActionResult MatchManager::TryBuyXp(PlayerId player) {
    PlayerState* p = nullptr;
    const ActionResult check = ResolveActor(player, p, ActorRule::Shop);
    if (check != ActionResult::Ok) return check;
    const ActionResult result = p->TryBuyXp();
    if (result == ActionResult::Ok) AfterRosterChange(player);   // a new level: board slots, the Queen, unlocks
    return result;
}

ActionResult MatchManager::TrySellUnit(PlayerId player, UnitId unit) {
    PlayerState* p = nullptr;
    const ActionResult check = ResolveActor(player, p, ActorRule::Bench);
    if (check != ActionResult::Ok) return check;
    if (BoardUnitLocked(*p, unit)) return ActionResult::UnitInCombat;
    const ActionResult result = p->SellUnit(unit);
    if (result == ActionResult::Ok) AfterRosterChange(player);
    return result;
}

ActionResult MatchManager::TryMoveUnit(PlayerId player, UnitId unit, LocationType location, int x, int y) {
    PlayerState* p = nullptr;
    const ActionResult check = ResolveActor(player, p, ActorRule::Bench);
    if (check != ActionResult::Ok) return check;
    // While the board is locked only bench <-> bench moves are allowed (a swap with a board unit would move a fighter).
    if (phase_ != MatchPhase::Planning && (location == LocationType::Board || BoardUnitLocked(*p, unit))) return ActionResult::UnitInCombat;
    const ActionResult result = p->TryMoveUnit(unit, location, x, y);
    if (result == ActionResult::Ok) AfterRosterChange(player);
    return result;
}

ActionResult MatchManager::TryEquipItem(PlayerId player, UnitId unit, ItemId item) {
    PlayerState* p = nullptr;
    const ActionResult check = ResolveActor(player, p, ActorRule::Bench);
    if (check != ActionResult::Ok) return check;
    // Items may go onto board units during Combat / Resolution too (FEEDBACK V1): the round's fight was simulated when Combat began,
    // so the item counts from the next fight on.
    const ActionResult result = p->TryEquipItem(unit, item);
    if (result == ActionResult::Ok) AfterRosterChange(player);   // an emblem can change a trait count
    return result;
}

ActionResult MatchManager::TryCombineItems(PlayerId player, ItemId first, ItemId second) {
    PlayerState* p = nullptr;
    const ActionResult check = ResolveActor(player, p, ActorRule::Bench);
    if (check != ActionResult::Ok) return check;
    const ActionResult result = p->TryCombineBagItems(first, second);
    if (result == ActionResult::Ok) AfterRosterChange(player);
    return result;
}

ActionResult MatchManager::TryUnequipItem(PlayerId player, UnitId unit, int slot) {
    PlayerState* p = nullptr;
    const ActionResult check = ResolveActor(player, p, ActorRule::Bench);
    if (check != ActionResult::Ok) return check;
    if (BoardUnitLocked(*p, unit)) return ActionResult::UnitInCombat;
    const ActionResult result = p->TryUnequipItem(unit, slot);
    if (result == ActionResult::Ok) AfterRosterChange(player);
    return result;
}

// ---- Player event fan-out ----------------------------------------------------------------

void MatchManager::OnUnitBought(PlayerId player, const UnitInstance& unit, int goldSpent) {
    for (IMatchListener* l : listeners_) l->OnUnitBought(player, unit, goldSpent);
}
void MatchManager::OnUnitSold(PlayerId player, const UnitInstance& unit, int goldGained) {
    for (IMatchListener* l : listeners_) l->OnUnitSold(player, unit, goldGained);
}
void MatchManager::OnUnitMoved(PlayerId player, const UnitMove& move) {
    for (IMatchListener* l : listeners_) l->OnUnitMoved(player, move);
}
void MatchManager::OnUnitMerged(PlayerId player, const UnitMerge& merge) {
    for (IMatchListener* l : listeners_) l->OnUnitMerged(player, merge);
}
void MatchManager::OnItemEquipped(PlayerId player, const UnitInstance& unit, ItemId item) {
    for (IMatchListener* l : listeners_) l->OnItemEquipped(player, unit, item);
}
void MatchManager::OnItemUnequipped(PlayerId player, const UnitInstance& unit, ItemId item) {
    for (IMatchListener* l : listeners_) l->OnItemUnequipped(player, unit, item);
}
void MatchManager::OnItemConsumed(PlayerId player, const UnitInstance& unit, ItemId consumable, const std::vector<ItemId>& returned) {
    for (IMatchListener* l : listeners_) l->OnItemConsumed(player, unit, consumable, returned);
}
void MatchManager::OnBagItemsCombined(PlayerId player, ItemId first, ItemId second, ItemId result) {
    for (IMatchListener* l : listeners_) l->OnBagItemsCombined(player, first, second, result);
}

void MatchManager::OnItemsCombined(PlayerId player, const UnitInstance& unit, const ItemCombination& combination) {
    for (IMatchListener* l : listeners_) l->OnItemsCombined(player, unit, combination);
}
void MatchManager::OnIncomeGranted(PlayerId player, int round, const IncomeBreakdown& income) {
    for (IMatchListener* l : listeners_) l->OnIncomeGranted(player, round, income);
}

// ---- Diagnostics -------------------------------------------------------------------------

bool MatchManager::VerifyPoolIntegrity() const {
    const auto& all = database_.All();
    std::vector<int> outstanding(all.size(), 0);  // copies held outside the pool

    for (int i = 0; i < players_.PlayerCount(); ++i) {
        const PlayerState* p = players_.Get(static_cast<PlayerId>(i));
        for (const ChampionDefinition* slot : p->Shop().Slots()) {
            if (slot != nullptr && slot->IsPooled()) outstanding[database_.IndexOf(slot->id)] += 1;
        }
        for (const UnitInstance& unit : p->Roster().Units()) {
            if (!unit.champion->IsPooled()) continue;   // plants and special units never came from the pool
            outstanding[database_.IndexOf(unit.champion->id)] += SharedChampionPool::CopiesForStarLevel(unit.starLevel);
        }
        for (const GiftOffer& offer : gifts_[static_cast<std::size_t>(i)].offers) {   // a unit on offer is checked out of the pool
            if (offer.champion != nullptr) outstanding[database_.IndexOf(offer.champion->id)] += 1;
        }
    }
    for (std::size_t i = 0; i < all.size(); ++i) {
        if (pool_.Remaining(all[i].id) + outstanding[i] != pool_.InitialCopies(all[i].id)) return false;
    }
    return true;
}

bool MatchManager::VerifyRosterLayouts() const {
    for (int i = 0; i < players_.PlayerCount(); ++i) {
        if (!players_.Get(static_cast<PlayerId>(i))->Roster().CheckInvariants()) return false;
    }
    return true;
}


std::uint64_t MatchManager::StateHash() const {
    Fnv1a h;
    h.Add(seed_);   // every future fight's seed derives from it
    h.Add(static_cast<std::uint64_t>(phase_));
    h.AddInt(round_);
    h.AddInt(ticksInPhase_);
    h.Add(winner_);
    // Hidden state matters as much as visible state: two matches that look identical but hold different generators
    // or id counters would diverge on the next roll / purchase.
    const RngState matchRng = rng_.GetState();   // (a named copy: MSVC does not extend the temporary's life through `.words` in a range-for)
    for (std::uint64_t word : matchRng.words) h.Add(word);

    for (int i = 0; i < players_.PlayerCount(); ++i) {
        const PlayerState* p = players_.Get(static_cast<PlayerId>(i));
        h.AddInt(p->Health());
        h.AddInt(p->Level());
        h.AddInt(p->Xp());
        h.AddInt(p->Gold());
        h.AddInt(p->Streak());
        h.AddInt(p->ShopLocked() ? 1 : 0);
        h.AddInt(p->Placement());
        h.Add(p->IsAlive() ? 1 : 0);
        for (const UnitInstance& unit : p->Roster().Units()) {
            h.Add(unit.id);
            h.Add(unit.champion->id);
            h.AddInt(unit.starLevel);
            h.Add(static_cast<std::uint64_t>(unit.location));
            h.AddInt(unit.x);
            h.AddInt(unit.y);
            for (ItemId item : unit.items) h.Add(item);
        }
        h.Add(0xFFFFFFFEull);  // separator
        for (ItemId item : p->ItemBag()) h.Add(item);
        h.Add(0xFFFFFFFFull);  // separator
        for (const ChampionDefinition* slot : p->Shop().Slots()) h.Add(slot ? slot->id : 0);
        const PlayerGifts& gifts = gifts_[static_cast<std::size_t>(i)];
        h.Add(gifts.settled ? 1 : 0);
        for (const GiftOffer& offer : gifts.offers) {
            h.Add(offer.gift);
            h.Add(static_cast<std::uint64_t>(offer.type));
            h.AddInt(offer.amount);
            h.Add(offer.item);
            h.Add(offer.champion != nullptr ? offer.champion->id : 0);
        }
        h.Add(0xFFFFFFFDull);  // separator
        h.Add(p->Roster().NextSerial());
        const RngState shopRng = p->Shop().GetRngState();
        for (std::uint64_t word : shopRng.words) h.Add(word);
        // Trait system v2 (only hashed when it holds anything, so a match without trait data hashes as before).
        const TraitProgress& tp = p->Traits();
        const TraitChoice& choice = choices_[static_cast<std::size_t>(i)];
        if (!(tp == TraitProgress{}) || choice.Pending()) {
            h.Add(0x7EA17ull);
            for (int v : {static_cast<int>(tp.seliniPath), tp.traitGold, tp.takedownCounter, tp.starDust, tp.phaisaCombats,
                          static_cast<int>(tp.najmiSide), tp.sideStreak}) h.AddInt(v);
            for (ItemId item : tp.prototypes) h.Add(0x9707ull ^ item);
            for (std::uint32_t m : tp.modules) h.Add(m);
            for (ChampionId c : tp.unlocked) h.Add(0x0C0Cull ^ c);
            h.Add(static_cast<std::uint64_t>(choice.kind));
            h.Add(choice.trait);
            h.AddInt(choice.tier);
            h.AddInt(choice.bonusGold);
            for (std::uint32_t o : choice.options) h.Add(o);
            for (std::uint32_t o : choice.bonusItems) h.Add(o ^ 0xB0B0ull);
        }
    }
    for (const ChampionDefinition& def : database_.All()) h.AddInt(pool_.Remaining(def.id));
    for (const Matchup& m : matchups_) {
        h.Add(m.home);
        h.Add(m.away);
        h.Add(m.awayIsGhost ? 1 : 0);
        h.Add(m.awayIsMonsters ? 1 : 0);
        h.Add(m.encounter);
    }
    // The fights themselves: results and the full event stream (via its checksum).
    for (const CombatOutcome& o : outcomes_) {
        h.Add(o.matchup.home);
        h.Add(o.matchup.away);
        h.Add(o.matchup.awayIsGhost ? 1 : 0);
        h.Add(o.matchup.awayIsMonsters ? 1 : 0);
        h.Add(o.matchup.encounter);
        h.Add(static_cast<std::uint64_t>(o.winner));
        h.AddInt(o.winnerSurvivors);
        h.AddInt(o.damageToLoser);
        h.Add(static_cast<std::uint64_t>(o.drop.type));
        h.AddInt(o.drop.gold);
        h.Add(o.drop.champion);
        h.Add(o.drop.item);
        h.Add(o.log.checksum);
    }
    return h.value;
}

}  // namespace w2f
