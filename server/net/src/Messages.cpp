#include "w2f/net/Messages.h"

#include "w2f/net/Encoding.h"
#include "w2f/net/JsonWriter.h"
#include "w2f/Pve.h"

namespace w2f::net::msg {

namespace {

const char* kEventTypeNames[] = {"Spawn", "Move", "Attack", "Damage", "Death", "SpellCast", "ShieldApplied", "ShieldEnded", "StatusApplied",
                                 "StatusEnded", "ManaChanged", "Heal", "TraitActivated", "Teleport", "SpellInterrupted", "Overtime",
                                 "UnitOut", "UnitReturn", "Revive", "MaxHpChanged", "AreaEffect", "ZoneMarked", "TrapPlaced", "PassiveTriggered",
                                 "Rally", "StatSteal", "Grow"};
static_assert(sizeof(kEventTypeNames) / sizeof(kEventTypeNames[0]) == static_cast<std::size_t>(kLastCombatEventType) + 1, "a name for every combat event type");

const char* LocationName(LocationType l) {
    switch (l) {
        case LocationType::Bench: return "bench";
        case LocationType::Board: return "board";
        case LocationType::None: break;
    }
    return "none";
}

void WriteUnit(JsonWriter& w, const UnitInstance& u) {
    w.BeginObject();
    w.Field("id", u.id);
    w.Field("champion", u.champion != nullptr ? u.champion->id : 0u);
    w.Field("star", u.starLevel);
    w.Field("location", LocationName(u.location));
    w.Field("x", u.x);
    w.Field("y", u.y);
    w.Key("items").BeginArray();
    for (ItemId item : u.items) {
        if (item != 0) w.UInt(item);
    }
    w.EndArray();
    w.EndObject();
}

// One gift as a client draws it: which one, its name, and the concrete reward.
void WriteGift(JsonWriter& w, int index, const GiftOffer& offer, const MotherNatureDatabase* data) {
    w.BeginObject();
    w.Field("index", index);
    w.Field("gift", offer.gift);
    const GiftDefinition* def = data != nullptr ? data->FindGift(offer.gift) : nullptr;
    w.Field("name", def != nullptr ? std::string_view(def->name) : std::string_view());
    w.Field("kind", ToString(offer.type));
    if (offer.type == GiftType::Gold || offer.type == GiftType::Xp || offer.type == GiftType::Heal) w.Field("amount", offer.amount);
    if (offer.type == GiftType::Item) w.Field("item", offer.item);
    if (offer.type == GiftType::Unit && offer.champion != nullptr) {
        w.Field("champion", offer.champion->id);
        w.Field("cost", offer.champion->cost);
    }
    w.EndObject();
}

JsonWriter Start(std::string_view type) {
    JsonWriter w;
    w.BeginObject();
    w.Field("type", type);
    return w;
}
std::string Finish(JsonWriter& w) {
    w.EndObject();
    return w.Take();
}
void Seat(JsonWriter& w, const char* key, PlayerId p) {
    if (p == kInvalidPlayerId) w.Key(key).Null();
    else w.Key(key).Int(p);
}

}  // namespace

std::string Welcome(PlayerId seat, std::string_view token, bool reconnected, int connected, int seats, int bots, bool matchRunning) {
    JsonWriter w = Start("welcome");
    w.Field("protocol", kProtocolVersion);
    w.Field("protocol_revision", kProtocolRevision);
    w.Field("player_id", static_cast<int>(seat));
    w.Field("token", token);
    w.Field("reconnected", reconnected);
    w.Field("seats", seats);
    w.Field("bots", bots);
    w.Field("connected", connected);
    w.Field("match_running", matchRunning);
    return Finish(w);
}

std::string Lobby(const std::vector<PlayerId>& seatsTaken, int seats, int bots) {
    JsonWriter w = Start("lobby");
    w.Field("seats", seats);
    w.Field("bots", bots);
    w.Field("connected", static_cast<int>(seatsTaken.size()));
    w.Key("players").BeginArray();
    for (PlayerId p : seatsTaken) w.Int(p);
    w.EndArray();
    return Finish(w);
}

namespace {
void WriteStarValues(JsonWriter& w, const char* key, const StarValue& v) {
    w.Key(key).BeginArray();
    for (int x : v) w.Int(x);
    w.EndArray();
}
void WriteStats(JsonWriter& w, const ItemStats& s) {
    w.Key("stats").BeginObject();
    if (s.maxHp != 0) w.Field("hp", s.maxHp);
    if (s.armor != 0) w.Field("armor", s.armor);
    if (s.magicResist != 0) w.Field("magic_resist", s.magicResist);
    if (s.attackDamage != 0) w.Field("attack_damage", s.attackDamage);
    if (s.abilityDamage != 0) w.Field("ability_damage", s.abilityDamage);
    if (s.attackSpeedPercent != 0) w.Field("attack_speed_percent", s.attackSpeedPercent);
    if (s.critChance != 0) w.Field("crit_chance", s.critChance);
    if (s.startMana != 0) w.Field("start_mana", s.startMana);
    if (s.manaRegenMilli != 0) w.Field("mana_regen_milli", s.manaRegenMilli);
    w.EndObject();
}
}  // namespace

namespace {
const char* kStatusNames[] = {"Stun", "Burn", "AttackDamage", "AttackSpeed", "Armor", "MagicResist", "MaxHp", "Wound", "InflictsWound", "DamageAmp", "Root", "Knockup",
                              "CcImmunity", "DamageTakenRegen", "BonusAttackDamage", "Tether", "Untargetable", "AggroDrop", "BonusArmor", "BonusMagicResist", "BonusMaxHp",
                              "BonusAbilityDamage", "BonusCritChance", "AbilityCrit", "CritDamage", "CritDamageTakenReduction", "BonusManaRegen", "AbilityPower", "SpellShield",
                              "Blind", "DamageTaken", "BonusMaxMana", "ExecuteBelow", "HpPerSecond", "EmpoweredAttack", "Poison", "Bleed", "Drain",
                              "ManaCost", "HealingAmp", "Omnivamp", "Awakened", "Piloting"};   // (revision 5: trait system v2)
static_assert(sizeof(kStatusNames) / sizeof(kStatusNames[0]) == static_cast<std::size_t>(StatusType::Piloting) + 1, "a StatusType has no name");
const char* kAreaNames[] = {"None", "Single", "Circle", "CircleSelf", "Line", "Cone", "Row", "All"};

// A trait's pending choice (revision 5): kind "none" when there is none.
void WriteTraitChoice(JsonWriter& w, const TraitChoice& c) {
    w.BeginObject();
    w.Field("kind", c.kind == TraitChoiceKind::Module ? "module" : c.kind == TraitChoiceKind::Prototype ? "prototype" : "none");
    w.Field("trait", c.trait);
    w.Field("tier", c.tier);
    w.Key("options").BeginArray();
    for (std::uint32_t o : c.options) w.UInt(o);
    w.EndArray();
    w.Field("bonus_gold", c.bonusGold);
    w.Key("bonus_items").BeginArray();   // revision 6: the items a Najmi cash-out gives along with the picked one
    for (std::uint32_t o : c.bonusItems) w.UInt(o);
    w.EndArray();
    w.Field("can_decline", c.kind == TraitChoiceKind::Prototype);   // a Najmi cash-out may be put off (-1) until the next Planning
    w.EndObject();
}

// The path the match picked for each trait with paths (public: the same for everyone).
void WriteTraitPaths(JsonWriter& w, const MatchManager& match) {
    w.Key("trait_paths").BeginArray();
    (void)match;   // (since revision 12 always empty: Selini's path is per player, traits.selini_path)
    w.EndArray();
}

void WriteNameList(JsonWriter& w, const char* key, const char* const* names, std::size_t count) {
    w.Key(key).BeginArray();
    for (std::size_t i = 0; i < count; ++i) w.String(names[i]);
    w.EndArray();
}
}  // namespace

std::string Catalog(const ChampionDatabase& champions, const ItemDatabase* items, const TraitDatabase* traits, const EncounterDatabase* encounters, const CombatConfig& combat,
                    const TextTable* text) {
    JsonWriter w = Start("catalog");
    // The vocabularies of the combat log: an index into each list is the number a log row carries.
    w.Key("enums").BeginObject();
    WriteNameList(w, "status_types", kStatusNames, sizeof(kStatusNames) / sizeof(kStatusNames[0]));   // Status* events' `subtype`; a DoT Damage's `kind`
    {
        const char* damageTypes[] = {"Physical", "Magic", "True"};
        WriteNameList(w, "damage_types", damageTypes, 3);                                               // Damage's `subtype`
        const char* attackStyles[] = {"melee", "projectile"};
        WriteNameList(w, "attack_styles", attackStyles, 2);                                             // Attack's `kind`
        const char* dotVisuals[] = {"Burn", "Poison", "Bleed", "Drain"};
        WriteNameList(w, "dot_visuals", dotVisuals, 4);                                                 // the StatusType names a typed DoT can have
    }
    WriteNameList(w, "area_shapes", kAreaNames, sizeof(kAreaNames) / sizeof(kAreaNames[0]));            // SpellCast's `shape`
    w.Key("damage_flags").BeginObject();                                                                // Damage's `flags` bits
    w.Field("crit", static_cast<int>(kFlagCrit)).Field("dot", static_cast<int>(kFlagDot)).Field("ability", static_cast<int>(kFlagAbility)).Field("basic", static_cast<int>(kFlagBasic));
    w.Field("on_death", static_cast<int>(kFlagOnDeath)).Field("redirected", static_cast<int>(kFlagRedirected)).Field("triggered", static_cast<int>(kFlagTriggered)).Field("summon", static_cast<int>(kFlagSummon));
    w.EndObject();
    w.EndObject();
    w.Key("champions").BeginArray();
    const auto writeChampions = [&w, &combat](const ChampionDatabase& db, bool monster) {
        for (const ChampionDefinition& c : db.All()) {
            w.BeginObject();
            w.Field("monster", monster);
            w.Field("id", c.id);
            w.Field("name", c.name);
            w.Field("cost", c.cost);
            w.Field("role", c.role == ChampionRole::Tank ? "tank" : "damage");
            w.Field("summon", c.summon);
            // (revision 5, trait system v2) plants never go to the bench and take no board slot; special units are given / offered by a trait and never in
            // the pool; `price` is what the shop charges; `team_slots` the board slots it takes; a stationary unit never walks or attacks; `pilot` = Hexa.
            w.Field("plant", c.plant);
            w.Field("special", c.special);
            w.Field("price", c.Price());
            w.Field("team_slots", c.teamSlots);
            w.Field("stationary", c.stationary);
            w.Field("pilot", c.pilot.enabled);
            w.Key("traits").BeginArray();
            for (const std::string& t : c.traits) w.String(t);
            w.EndArray();
            WriteStarValues(w, "hp", c.stats.maxHp);
            WriteStarValues(w, "attack_damage", c.stats.attackDamage);
            WriteStarValues(w, "armor", c.stats.armor);                    // (revision 4) the rest of the stat sheet, for a unit info panel
            WriteStarValues(w, "magic_resist", c.stats.magicResist);
            WriteStarValues(w, "ability_damage", c.stats.abilityDamage);
            w.Field("start_mana", c.stats.startMana);
            w.Field("mana_regen_milli", c.stats.manaRegenMilli);
            w.Field("attack_speed_milli", c.stats.attackSpeedMilli);
            w.Field("range", c.stats.attackRange);
            w.Field("max_mana", c.stats.maxMana);
            w.Field("ability", c.ability.name);
            w.Field("passive", c.passive.name);
            // The presentation contract: EFFECTIVE timings (the champion's own numbers, else the CombatConfig defaults), in ticks. See docs/UE5-Integration.md.
            w.Key("presentation").BeginObject();
            const int speed = c.stats.projectileSpeedMilli >= 0 ? c.stats.projectileSpeedMilli : (c.stats.attackRange >= 2 ? combat.defaultRangedProjectileSpeedMilli : 0);
            w.Key("attack").BeginObject();
            w.Field("style", speed > 0 ? "projectile" : "melee");
            w.Field("windup_ticks", c.stats.attackWindupTicks >= 0 ? c.stats.attackWindupTicks : combat.defaultAttackWindupTicks);
            w.Field("projectile_speed_milli", speed);
            w.EndObject();
            w.Key("ability");
            if (c.ability.HasAbility()) {
                const AreaDescription area = DescribeArea(c.ability);
                w.BeginObject();
                w.Field("id", c.ability.id);
                w.Field("windup_ticks", c.ability.windupTicks >= 0 ? c.ability.windupTicks : combat.defaultCastWindupTicks);
                w.Field("cast_lock_ticks", c.ability.castLockTicks);
                w.Field("channel_ticks", c.ability.channelTicks);
                w.Key("area").BeginObject();
                w.Field("shape", kAreaNames[static_cast<std::size_t>(area.shape)]);
                w.Field("size", area.size);
                w.EndObject();
                w.Key("dot_visuals").BeginArray();   // the typed damage-over-time this spell applies (none for most)
                for (const AbilityEffect& effect : c.ability.effects) {
                    if (const auto* dot = std::get_if<DotEffect>(&effect.payload)) w.String(kStatusNames[static_cast<std::size_t>(dot->visual)]);
                }
                w.EndArray();
                w.EndObject();
            } else {
                w.Null();
            }
            w.EndObject();
            w.EndObject();
        }
    };
    writeChampions(champions, false);
    if (encounters != nullptr) writeChampions(encounters->Monsters(), true);
    w.EndArray();
    w.Key("items").BeginArray();
    if (items != nullptr) {
        for (const ItemDefinition& item : items->All()) {
            w.BeginObject();
            w.Field("id", item.id);
            w.Field("name", item.name);
            w.Key("components").BeginArray();
            if (item.IsCombined()) w.UInt(item.components[0]).UInt(item.components[1]);
            w.EndArray();
            WriteStats(w, item.stats);
            w.Key("traits").BeginArray();
            for (const std::string& t : item.grantsTraits) w.String(t);
            w.EndArray();
            w.Field("has_effect", !item.abilities.empty() || !item.auras.empty() || !item.mods.IsEmpty());
            w.Field("consumable", item.IsConsumable());   // used up when "equipped" (the Item Remover): it takes every item off the unit
            w.EndObject();
        }
    }
    w.EndArray();
    w.Key("traits").BeginArray();
    if (traits != nullptr) {
        for (const TraitDefinition& t : traits->All()) {
            w.BeginObject();
            w.Field("id", t.id);
            w.Field("name", t.name);
            w.Key("breakpoints").BeginArray();
            for (const TraitBreakpoint& b : t.Breakpoints(0)) w.Int(b.count);   // (a trait with paths: every path has the same counts)
            w.EndArray();
            // (revision 5) the match picks one path per trait with paths (the `trait_paths` of match_started / public_state); modules; mutations.
            w.Key("paths").BeginArray();
            for (const TraitPath& path : t.paths) w.String(path.name);
            w.EndArray();
            w.Key("modules").BeginArray();
            for (const TraitModule& m : t.modules) {
                w.BeginObject();
                w.Field("id", m.id);
                w.Field("name", m.name);
                w.Field("tier", m.tier);
                w.EndObject();
            }
            w.EndArray();
            w.Key("mutations").BeginArray();
            for (const TraitMutation& m : t.mutations) {
                w.BeginObject();
                w.Field("name", m.name);
                w.Key("classes").BeginArray();
                for (const std::string& c : m.classes) w.String(c);
                w.EndArray();
                w.EndObject();
            }
            w.EndArray();
            w.EndObject();
        }
    }
    w.EndArray();
    // Display text (data/text_en.json): a flat key -> string map, keys documented in that file. Absent when the server has no text file.
    if (text != nullptr) {
        w.Key("text").BeginObject();
        w.Field("language", text->Language());
        w.Key("entries").BeginObject();
        for (const auto& entry : text->Entries()) w.Field(entry.first, entry.second);
        w.EndObject();
        w.EndObject();
    }
    return Finish(w);
}

std::string Error(std::string_view code, std::string_view detail, bool hasId, long long id) {
    JsonWriter w = Start("error");
    w.Field("code", code);
    w.Field("detail", detail);
    if (hasId) w.Field("id", id);
    return Finish(w);
}

std::string Result(const Command& command, ActionResult result) {
    JsonWriter w = Start("result");
    if (command.hasId) w.Field("id", command.id);
    w.Field("action", ToString(command.type));
    w.Field("result", ToString(result));
    w.Field("ok", result == ActionResult::Ok);
    return Finish(w);
}

std::string Pong(bool hasId, long long id) {
    JsonWriter w = Start("pong");
    if (hasId) w.Field("id", id);
    return Finish(w);
}

std::string QueueStatus(const QueueInfo& info) {
    JsonWriter w = Start("queue_status");
    w.Field("state", info.searching ? "searching" : "idle");
    if (info.searching) {
        w.Field("mode", ToString(info.mode));
        w.Field("in_queue", info.inQueue);
        w.Field("waited_ms", info.waitedMs);
        w.Field("fill_ms", info.fillMs);
    }
    if (!info.reason.empty()) w.Field("reason", info.reason);   // (revision 9: "requeued" comes with a searching state)
    w.Field("seats", info.seats);
    w.Field("online", info.online);
    w.Field("matches", info.matches);
    return Finish(w);
}

std::string MatchFound(QueueMode mode, int humans, int bots, bool readyCheck, int acceptMs) {
    JsonWriter w = Start("match_found");
    w.Field("mode", ToString(mode));
    w.Field("humans", humans);
    w.Field("bots", bots);
    w.Field("ready_check", readyCheck);   // revision 9: true = answer with accept_match / decline_match within accept_ms
    w.Field("accept_ms", acceptMs);
    return Finish(w);
}

std::string ReadyCheck(int accepted, int humans, bool youAccepted, int remainingMs) {
    JsonWriter w = Start("ready_check");
    w.Field("accepted", accepted);
    w.Field("humans", humans);
    w.Field("you_accepted", youAccepted);
    w.Field("remaining_ms", remainingMs);
    return Finish(w);
}

std::string MatchStarted(const GameConfig& config, int seats, PlayerId you, int motherNatureEvery, const std::vector<PlayerId>& botSeats, const std::vector<std::string>& names,
                         const std::vector<int>& icons, const std::vector<std::string>& borders) {
    JsonWriter w = Start("match_started");
    w.Field("player_id", static_cast<int>(you));
    w.Field("seats", seats);
    w.Key("bot_seats").BeginArray();
    for (PlayerId bot : botSeats) w.Int(bot);
    w.EndArray();
    if (!names.empty()) {   // revision 8: every seat's name (usernames; the AI players have usernames too)
        w.Key("player_names").BeginArray();
        for (const std::string& n : names) w.String(n);
        w.EndArray();
    }
    if (!icons.empty()) {   // revision 9: every seat's profile icon (a champion id; 0 = none: the client picks one)
        w.Key("player_icons").BeginArray();
        for (int i : icons) w.Int(i);
        w.EndArray();
    }
    if (!borders.empty()) {   // revision 10: every seat's profile border (a store item id; "" = the default)
        w.Key("player_borders").BeginArray();
        for (const std::string& b : borders) w.String(b);
        w.EndArray();
    }
    w.Field("tick_rate", kTicksPerSecond);
    w.Key("phase_ticks").BeginObject();
    w.Field("mother_nature", config.match.motherNatureTicks);
    w.Field("planning", config.match.planningTicks);
    w.Field("combat", config.match.combatTicks);
    w.Field("resolution", config.match.resolutionTicks);
    w.EndObject();
    w.Key("board").BeginObject();
    w.Field("columns", kBoardColumns);
    w.Field("rows", kBoardRows);
    w.Field("bench_slots", kBenchSlots);
    w.Field("max_items_per_unit", kMaxItemsPerUnit);
    w.Field("shop_slots", config.shop.slotCount);
    w.EndObject();
    w.Field("mother_nature_every", motherNatureEvery);
    w.Key("combat_event_types").BeginArray();
    for (const char* name : kEventTypeNames) w.String(name);
    w.EndArray();
    return Finish(w);
}

std::string Phase(const GameConfig& config, MatchPhase phase, int round, int ticksElapsed, int durationTicks, std::uint64_t serverTick, bool motherNatureRound, bool shopClosed) {
    JsonWriter w = Start("phase");
    w.Field("phase", ToString(phase));
    w.Field("round", round);
    const StageRound sr = config.match.StageOf(round);
    w.Field("stage", sr.stage);
    w.Field("round_in_stage", sr.roundInStage);
    w.Field("pve", config.match.IsPveRound(round));
    w.Field("mother_nature", motherNatureRound);   // a gift phase this round, and no shop until it is over
    w.Field("shop_closed", shopClosed);            // no shop in this phase: Mother Nature's gift phase (or a configured opening round)
    const int duration = durationTicks;   // (Combat lasts as long as the round's fights: the engine knows, the config only gives the maximum)
    w.Field("duration_ticks", duration);
    w.Field("ticks_remaining", duration > ticksElapsed ? duration - ticksElapsed : 0);
    w.Field("server_tick", serverTick);
    return Finish(w);
}

std::string PrivateState(const MatchManager& match, PlayerId player) {
    const PlayerState& p = *match.Players().Get(player);
    JsonWriter w = Start("state");
    w.Field("player_id", static_cast<int>(player));
    w.Field("alive", p.IsAlive());
    w.Field("health", p.Health());
    w.Field("gold", p.Gold());
    w.Field("level", p.Level());
    w.Field("xp", p.Xp());
    w.Field("xp_to_next", p.XpToNextLevel());
    w.Field("streak", p.Streak());
    w.Field("shop_locked", p.ShopLocked());
    w.Key("shop").BeginArray();
    for (const ChampionDefinition* slot : p.Shop().Slots()) w.UInt(slot != nullptr ? slot->id : 0);
    w.EndArray();
    w.Key("bench").BeginArray();
    for (int i = 0; i < kBenchSlots; ++i) {
        if (const UnitInstance* u = p.Roster().BenchAt(i)) WriteUnit(w, *u);
        else w.Null();
    }
    w.EndArray();
    w.Key("board").BeginArray();
    for (const UnitInstance& u : p.Roster().Units()) {
        if (u.location == LocationType::Board) WriteUnit(w, u);
    }
    w.EndArray();
    w.Key("item_bag").BeginArray();
    for (ItemId item : p.ItemBag()) w.UInt(item);
    w.EndArray();
    // Mother Nature: the offers still open (empty once picked, and outside her phase), and whether the choice is settled.
    w.Key("gifts").BeginArray();
    const auto& offers = match.GiftOffers(player);
    for (std::size_t i = 0; i < offers.size(); ++i) WriteGift(w, static_cast<int>(i), offers[i], match.MotherNature());
    w.EndArray();
    w.Field("gift_settled", match.Phase() == MatchPhase::MotherNature ? match.GiftSettled(player) : true);
    // (revision 5) trait system v2: what the traits remember for this player, and the decision waiting for them.
    const TraitProgress& tp = p.Traits();
    w.Key("traits").BeginObject();
    w.Field("star_dust", tp.starDust);
    w.Field("najmi_side", tp.najmiSide == NajmiSide::Win ? "win" : "lose");   // revision 11: Najmi's win/lose loop
    w.Field("side_streak", tp.sideStreak);
    w.Field("cash_out_ready", tp.sideStreak >= 2);
    w.Field("trait_gold", tp.traitGold);
    w.Field("takedown_counter", tp.takedownCounter);
    w.Field("unit_granted", tp.phaisaCombats >= 2);
    w.Field("selini_path", tp.seliniPath == SeliniPath::Prosperity ? "prosperity" : "enlightenment");   // revision 12: the origins port
    w.Field("phaisa_combats", tp.phaisaCombats);
    w.Key("prototypes").BeginArray();
    for (ItemId item : tp.prototypes) w.UInt(item);
    w.EndArray();
    w.Key("modules").BeginArray();
    for (std::uint32_t m : tp.modules) w.UInt(m);
    w.EndArray();
    w.Key("unlocked").BeginArray();   // revision 6: unlockable champions (Hexa) this player's shop may now offer
    for (ChampionId c : tp.unlocked) w.UInt(c);
    w.EndArray();
    w.EndObject();
    w.Key("trait_choice");
    WriteTraitChoice(w, match.PendingTraitChoice(player));
    return Finish(w);
}

std::string PublicState(const MatchManager& match) {
    JsonWriter w = Start("public_state");
    w.Field("round", match.Round());
    WriteTraitPaths(w, match);
    w.Key("players").BeginArray();
    for (int i = 0; i < match.Players().PlayerCount(); ++i) {
        const PlayerState& p = *match.Players().Get(static_cast<PlayerId>(i));
        w.BeginObject();
        w.Field("player_id", i);
        w.Field("alive", p.IsAlive());
        w.Field("health", p.Health());
        w.Field("level", p.Level());
        w.Field("streak", p.Streak());
        w.Field("placement", p.Placement());
        w.Key("board").BeginArray();
        for (const UnitInstance& u : p.Roster().Units()) {
            if (u.location == LocationType::Board) WriteUnit(w, u);
        }
        w.EndArray();
        // The bench is public too (as in TFT, where you can scout it): it shows in the scouted player's arena. Gold, XP, shop, item bag stay private.
        w.Key("bench").BeginArray();
        for (const UnitInstance& u : p.Roster().Units()) {
            if (u.location == LocationType::Bench) WriteUnit(w, u);
        }
        w.EndArray();
        w.EndObject();
    }
    w.EndArray();
    return Finish(w);
}

FightSummary Summarize(int index, const CombatOutcome& o) {
    FightSummary s;
    s.index = index;
    s.home = o.matchup.home;
    s.away = o.matchup.away;
    s.ghost = o.matchup.awayIsGhost;
    s.monsters = o.matchup.awayIsMonsters;
    s.encounter = o.matchup.encounter;
    s.events = static_cast<int>(o.log.events.size());
    return s;
}

std::string CombatSummary(int round, const std::vector<FightSummary>& fights) {
    JsonWriter w = Start("combat_summary");
    w.Field("round", round);
    w.Key("fights").BeginArray();
    for (const FightSummary& f : fights) {
        w.BeginObject();
        w.Field("index", f.index);
        Seat(w, "home", f.home);
        Seat(w, "away", f.away);
        w.Field("away_is_ghost", f.ghost);
        w.Field("away_is_monsters", f.monsters);
        w.Field("encounter", f.encounter);
        w.Field("events", f.events);
        w.EndObject();
    }
    w.EndArray();
    return Finish(w);
}

std::string Combat(int round, int index, const CombatOutcome& o, const MatchManager* match) {
    JsonWriter w = Start("combat");
    w.Field("round", round);
    w.Field("fight_index", index);
    Seat(w, "home", o.matchup.home);
    Seat(w, "away", o.matchup.away);
    w.Field("away_is_ghost", o.matchup.awayIsGhost);
    w.Field("away_is_monsters", o.matchup.awayIsMonsters);
    w.Field("encounter", o.matchup.encounter);
    // The items the fighters carry (the boards are locked during a fight, so the rosters still say what stood there at its start). Monsters carry none.
    w.Key("unit_items").BeginObject();
    if (match != nullptr) {
        for (const PlayerId seat : {o.matchup.home, o.matchup.away}) {
            if (seat == kInvalidPlayerId || seat >= match->Players().PlayerCount()) continue;
            for (const UnitInstance& u : match->Players().Get(seat)->Roster().Units()) {
                if (u.location != LocationType::Board || u.ItemCount() == 0) continue;
                w.Key(std::to_string(u.id)).BeginArray();
                for (ItemId item : u.items) {
                    if (item != 0) w.UInt(item);
                }
                w.EndArray();
            }
        }
    }
    w.EndObject();
    w.Field("winner", o.winner == CombatWinner::Home ? "home" : o.winner == CombatWinner::Away ? "away" : "draw");
    w.Field("winner_survivors", o.winnerSurvivors);
    w.Field("end_tick", o.log.endTick);
    w.Key("survivors").BeginArray().Int(o.log.survivors[0]).Int(o.log.survivors[1]).EndArray();
    const std::uint64_t checksum = o.log.checksum;
    std::uint8_t bytes[8];
    for (int i = 0; i < 8; ++i) bytes[i] = static_cast<std::uint8_t>(checksum >> (56 - 8 * i));
    w.Field("checksum", HexEncode(bytes, 8));   // 64 bits do not fit a JSON number safely: sent as 16 hex digits
    w.Key("columns").BeginArray();
    for (const char* c : {"tick", "type", "team", "unit", "other", "from_x", "from_y", "to_x", "to_y", "amount", "hp_after", "champion", "star",
                          "absorbed", "subtype", "flags", "ability", "duration", "mana_max", "mana_regen", "reduced", "trait_id", "windup", "flight", "kind", "shape", "size"}) {
        w.String(c);
    }
    w.EndArray();
    w.Key("events").BeginArray();
    for (const CombatEvent& e : o.log.events) {
        w.BeginArray();
        w.Int(e.tick).Int(static_cast<int>(e.type)).Int(e.team).UInt(e.unit).UInt(e.other);
        w.Int(e.from.x).Int(e.from.y).Int(e.to.x).Int(e.to.y);
        w.Int(e.amount).Int(e.hpAfter).UInt(e.champion).Int(e.star).Int(e.absorbed).Int(e.subtype).Int(e.flags);
        w.UInt(e.ability).Int(e.duration).Int(e.manaMax).Int(e.manaRegen).Int(e.reduced).UInt(e.traitId);
        w.Int(e.windup).Int(e.flight).Int(e.kind).Int(e.shape).Int(e.size);
        w.EndArray();
    }
    w.EndArray();
    return Finish(w);
}

std::string PlayerDamaged(PlayerId player, int damage, int healthAfter) {
    JsonWriter w = Start("player_damaged");
    w.Field("player_id", static_cast<int>(player));
    w.Field("damage", damage);
    w.Field("health", healthAfter);
    return Finish(w);
}

namespace {
void WriteHistoryBoard(JsonWriter& w, const std::vector<HistoryUnit>& board) {
    w.Key("board").BeginArray();
    for (const HistoryUnit& u : board) {
        w.BeginObject();
        w.Field("champion", u.champion).Field("star", u.star);
        w.Key("items").BeginArray();
        for (int i : u.items) w.Int(i);
        w.EndArray();
        w.EndObject();
    }
    w.EndArray();
}

void WriteRank(JsonWriter& w, int points) {
    const RankInfo r = RankOf(points);
    w.Key("rank").BeginObject();
    w.Field("tier", r.tier);
    w.Field("division", r.division);
    w.Field("lp", r.lp);
    w.Field("points", r.points);
    w.EndObject();
}
}  // namespace

std::string Auth(const Account& account, std::string_view session) {
    JsonWriter w = Start("auth");
    w.Field("username", account.name);
    w.Field("session", session);
    w.Field("icon", account.icon);   // revision 9
    WriteRank(w, account.points);
    return Finish(w);
}

std::string Profile(const Account& account, bool online, const AccountStore* store) {
    JsonWriter w = Start("profile");
    w.Field("username", account.name);
    w.Field("online", online);
    w.Field("created_ms", account.createdMs);
    w.Field("icon", account.icon);   // revision 9
    if (store != nullptr && store->progression() != nullptr) {   // revision 10
        w.Field("level", store->LevelOf(account));
        w.Field("border", store->Equipped(account, "border"));
        w.Field("title", store->Equipped(account, "title"));
    }
    WriteRank(w, account.points);
    w.Field("peak_points", account.peakPoints);
    const AccountStats& s = account.stats;
    w.Key("stats").BeginObject();
    w.Field("games", s.games).Field("wins", s.wins).Field("top4", s.top4).Field("placement_sum", s.placementSum);
    w.Field("ranked_games", s.rankedGames).Field("ranked_wins", s.rankedWins).Field("ranked_top4", s.rankedTop4).Field("ranked_placement_sum", s.rankedPlacementSum);
    w.EndObject();
    w.Key("history").BeginArray();
    for (const HistoryEntry& h : account.history) {
        w.BeginObject();
        w.Field("time_ms", h.timeMs).Field("mode", h.mode).Field("placement", h.placement).Field("level", h.level).Field("round", h.round);
        w.Field("lp_change", h.lpChange).Field("points_after", h.pointsAfter);
        if (h.matchId != 0) w.Field("match_id", h.matchId);   // revision 10
        w.Field("coins", h.coins).Field("xp", h.xp);
        WriteHistoryBoard(w, h.board);
        w.Key("players").BeginArray();
        for (const std::string& n : h.players) w.String(n);
        w.EndArray();
        w.EndObject();
    }
    w.EndArray();
    return Finish(w);
}

std::string Friends(const std::vector<FriendInfo>& friends, const std::vector<std::string>& incoming, const std::vector<std::string>& outgoing) {
    JsonWriter w = Start("friends");
    w.Key("friends").BeginArray();
    for (const FriendInfo& f : friends) {
        w.BeginObject();
        w.Field("username", f.name);
        w.Field("status", f.status);
        w.Field("icon", f.icon);   // revision 9
        WriteRank(w, f.points);
        if (f.level > 0) {   // revision 10
            w.Field("level", f.level);
            w.Field("border", f.border);
            w.Field("title", f.title);
        }
        if (f.partySize > 0) w.Field("party_size", f.partySize);
        w.EndObject();
    }
    w.EndArray();
    w.Key("incoming").BeginArray();
    for (const std::string& n : incoming) w.String(n);
    w.EndArray();
    w.Key("outgoing").BeginArray();
    for (const std::string& n : outgoing) w.String(n);
    w.EndArray();
    return Finish(w);
}

// ---- revision 10 ----

namespace {
void WriteLevel(JsonWriter& w, const Progression& p, int totalXp) {
    int level = 1, into = 0, need = 1;
    p.LevelOf(totalXp, level, into, need);
    w.Field("level", level).Field("xp", into).Field("xp_next", need);
}
void WriteMission(JsonWriter& w, const AccountStore::MissionUpdate& u) {
    w.BeginObject();
    w.Field("id", u.mission->id).Field("period", u.mission->period).Field("text", u.mission->text);
    w.Field("progress", u.progress).Field("count", u.mission->count).Field("coins", u.mission->coins).Field("xp", u.mission->xp);
    w.Field("done", u.done);
    if (u.justDone) w.Field("just_done", true);
    w.EndObject();
}
void WriteSeats(JsonWriter& w, const MatchRecord& r) {
    w.Key("seats").BeginArray();
    for (const MatchRecordSeat& s : r.seats) {
        w.BeginObject();
        w.Field("username", s.name).Field("bot", s.bot).Field("icon", s.icon).Field("border", s.border).Field("title", s.title);
        w.Field("placement", s.placement).Field("level", s.level).Field("round", s.round);
        WriteHistoryBoard(w, s.board);
        w.EndObject();
    }
    w.EndArray();
}
}  // namespace

std::string Wallet(const Account& account, const AccountStore& store) {
    JsonWriter w = Start("wallet");
    w.Field("coins", account.coins);
    if (const Progression* p = store.progression()) WriteLevel(w, *p, account.xp);
    w.Field("total_xp", account.xp);
    w.Field("border", store.Equipped(account, "border"));
    w.Field("title", store.Equipped(account, "title"));
    w.Field("arena", store.Equipped(account, "arena"));
    w.Key("owned").BeginArray();
    if (const Progression* p = store.progression()) {
        for (const StoreItem& item : p->store) {
            if (store.Owns(account, item)) w.String(item.id);
        }
    }
    w.EndArray();
    return Finish(w);
}

std::string Store(const Account& account, const AccountStore& store) {
    JsonWriter w = Start("store");
    w.Field("coins", account.coins);
    w.Key("items").BeginArray();
    if (const Progression* p = store.progression()) {
        for (const StoreItem& item : p->store) {
            w.BeginObject();
            w.Field("id", item.id).Field("kind", item.kind).Field("name", item.name).Field("desc", item.desc).Field("price", item.price);
            w.Field("owned", store.Owns(account, item));
            w.Field("equipped", store.Equipped(account, item.kind) == item.id);
            if (item.isDefault) w.Field("default", true);
            w.EndObject();
        }
    }
    w.EndArray();
    return Finish(w);
}

std::string Missions(const std::vector<AccountStore::MissionUpdate>& missions, std::uint64_t nowMs) {
    JsonWriter w = Start("missions");
    w.Field("daily_ends_ms", NextDayMs(nowMs));
    w.Field("weekly_ends_ms", NextWeekMs(nowMs));
    w.Key("missions").BeginArray();
    for (const AccountStore::MissionUpdate& u : missions) WriteMission(w, u);
    w.EndArray();
    return Finish(w);
}

std::string Party(const PartyInfo& party) {
    JsonWriter w = Start("party");
    w.Field("id", party.id);
    w.Field("leader", party.leader);
    w.Field("mode", party.id != 0 ? ToString(party.mode) : "");
    w.Key("members").BeginArray();
    for (const PartyMember& m : party.members) {
        w.BeginObject();
        w.Field("username", m.name).Field("icon", m.icon).Field("level", m.level).Field("border", m.border).Field("title", m.title).Field("status", m.status);
        WriteRank(w, m.points);
        w.EndObject();
    }
    w.EndArray();
    w.Key("invited").BeginArray();
    for (const std::string& n : party.invited) w.String(n);
    w.EndArray();
    return Finish(w);
}

std::string PartyInviteMsg(std::string_view from, int icon, int partySize, QueueMode mode) {
    JsonWriter w = Start("party_invite");
    w.Field("from", from);
    w.Field("icon", icon);
    w.Field("size", partySize);
    w.Field("mode", ToString(mode));
    return Finish(w);
}

std::string ChatMsg(std::string_view channel, std::string_view from, std::string_view to, std::string_view text, std::uint64_t timeMs, bool offline) {
    JsonWriter w = Start("chat");
    w.Field("channel", channel);
    w.Field("from", from);
    w.Field("to", to);
    w.Field("text", text);
    w.Field("time_ms", timeMs);
    if (offline) w.Field("offline", true);
    return Finish(w);
}

std::string ChatHistory(std::string_view with, const std::vector<ChatLine>& lines) {
    JsonWriter w = Start("chat_history");
    w.Field("with", with);
    w.Key("lines").BeginArray();
    for (const ChatLine& l : lines) {
        w.BeginObject();
        w.Field("from", l.from).Field("text", l.text).Field("time_ms", l.timeMs);
        w.EndObject();
    }
    w.EndArray();
    return Finish(w);
}

std::string MatchDetail(const MatchRecord& r) {
    JsonWriter w = Start("match_detail");
    w.Field("match_id", r.id).Field("time_ms", r.timeMs).Field("mode", r.mode).Field("rounds", r.rounds);
    WriteSeats(w, r);
    return Finish(w);
}

std::string PostGame(const PostGameInfo& info, std::uint64_t nowMs) {
    JsonWriter w = Start("post_game");
    const MatchRecord& r = *info.record;
    w.Field("match_id", r.id).Field("mode", r.mode).Field("rounds", r.rounds);
    w.Field("placement", info.placement).Field("lp_change", info.lpChange);
    WriteRank(w, info.points);
    w.Field("coins", info.coins).Field("xp", info.xp).Field("coins_total", info.coinsTotal);
    w.Field("level_before", info.levelBefore).Field("level", info.level).Field("level_xp", info.xpInto).Field("level_xp_next", info.xpNext);
    w.Field("daily_ends_ms", NextDayMs(nowMs));
    w.Key("missions").BeginArray();
    for (const AccountStore::MissionUpdate& u : info.missions) WriteMission(w, u);
    w.EndArray();
    WriteSeats(w, r);
    return Finish(w);
}

std::string Ladder(const std::vector<LadderEntry>& top, int yourPosition, int total) {
    JsonWriter w = Start("ladder");
    w.Field("you", yourPosition);
    w.Field("total", total);
    w.Key("players").BeginArray();
    int position = 0;
    for (const LadderEntry& e : top) {
        w.BeginObject();
        w.Field("position", ++position).Field("username", e.name).Field("icon", e.icon).Field("level", e.level).Field("border", e.border).Field("title", e.title);
        WriteRank(w, e.points);
        w.EndObject();
    }
    w.EndArray();
    return Finish(w);
}

std::string Done(std::string_view action, bool hasId, long long id) {
    JsonWriter w = Start("done");
    w.Field("action", action);
    if (hasId) w.Field("id", id);
    return Finish(w);
}

std::string LoggedOut(std::string_view reason) {
    JsonWriter w = Start("logged_out");
    w.Field("reason", reason);
    return Finish(w);
}

std::string PlayerEliminated(PlayerId player, int placement) {
    JsonWriter w = Start("player_eliminated");
    w.Field("player_id", static_cast<int>(player));
    w.Field("placement", placement);
    return Finish(w);
}

std::string MatchOver(const MatchManager& match) {
    JsonWriter w = Start("match_over");
    Seat(w, "winner", match.Winner());
    w.Key("placements").BeginArray();
    for (int i = 0; i < match.Players().PlayerCount(); ++i) w.Int(match.Players().Get(static_cast<PlayerId>(i))->Placement());
    w.EndArray();
    return Finish(w);
}

std::string Income(PlayerId player, int round, const IncomeBreakdown& income) {
    JsonWriter w = Start("income");
    w.Field("player_id", static_cast<int>(player));
    w.Field("round", round);
    w.Field("base_gold", income.baseGold);
    w.Field("interest_gold", income.interestGold);
    w.Field("streak_gold", income.streakGold);
    w.Field("passive_xp", income.passiveXp);
    w.Field("total_gold", income.TotalGold());
    return Finish(w);
}

std::string GiftsOffered(const std::vector<GiftOffer>& offers, const MotherNatureDatabase* data) {
    JsonWriter w = Start("gift_event");
    w.Field("event", "offered");
    w.Key("gifts").BeginArray();
    for (std::size_t i = 0; i < offers.size(); ++i) WriteGift(w, static_cast<int>(i), offers[i], data);
    w.EndArray();
    return Finish(w);
}

std::string GiftPicked(int index, const GiftOffer& gift, const MotherNatureDatabase* data, bool automatic, int goldConverted) {
    JsonWriter w = Start("gift_event");
    w.Field("event", "picked");
    w.Key("gift");
    WriteGift(w, index, gift, data);
    w.Field("automatic", automatic);
    w.Field("gold_converted", goldConverted);   // > 0: a unit gift with no room for it was paid as gold instead
    return Finish(w);
}

std::string PveDropMsg(const PveDrop& drop) {
    JsonWriter w = Start("pve_drop");
    w.Field("drop", drop.type == PveDropType::Gold ? "gold" : drop.type == PveDropType::Champion ? "champion" : drop.type == PveDropType::Item ? "item" : "none");
    if (drop.type == PveDropType::Gold) w.Field("gold", drop.gold);
    if (drop.type == PveDropType::Champion) w.Field("champion", drop.champion);
    if (drop.type == PveDropType::Item) w.Field("item", drop.item);
    return Finish(w);
}

namespace {
JsonWriter UnitEvent(const char* name) {
    JsonWriter w = Start("unit_event");
    w.Field("event", name);
    return w;
}
}  // namespace

std::string UnitBought(const UnitInstance& unit, int goldSpent) {
    JsonWriter w = UnitEvent("bought");
    w.Key("unit");
    WriteUnit(w, unit);
    w.Field("gold_spent", goldSpent);
    return Finish(w);
}

std::string UnitSold(const UnitInstance& unit, int goldGained) {
    JsonWriter w = UnitEvent("sold");
    w.Key("unit");
    WriteUnit(w, unit);
    w.Field("gold_gained", goldGained);
    return Finish(w);
}

std::string UnitMoved(const UnitMove& move) {
    JsonWriter w = UnitEvent("moved");
    w.Key("unit");
    WriteUnit(w, move.unit);
    w.Key("from").BeginObject();
    w.Field("location", LocationName(move.fromLocation));
    w.Field("x", move.fromX);
    w.Field("y", move.fromY);
    w.EndObject();
    return Finish(w);
}

std::string UnitMerged(const UnitMerge& merge) {
    JsonWriter w = UnitEvent("merged");
    w.Key("unit");
    WriteUnit(w, merge.upgraded);
    w.Key("consumed").BeginArray().UInt(merge.consumed[0]).UInt(merge.consumed[1]).EndArray();
    w.Field("previous_star", merge.previousStarLevel);
    w.Key("overflow_items").BeginArray();
    for (ItemId item : merge.overflowItems) w.UInt(item);
    w.EndArray();
    return Finish(w);
}

std::string ItemEquipped(const UnitInstance& unit, ItemId item) {
    JsonWriter w = UnitEvent("item_equipped");
    w.Key("unit");
    WriteUnit(w, unit);
    w.Field("item", item);
    return Finish(w);
}

std::string BagItemsCombined(ItemId first, ItemId second, ItemId result) {
    JsonWriter w = Start("bag_event");
    w.Field("event", "combined");
    w.Field("first", first);
    w.Field("second", second);
    w.Field("result", result);
    return Finish(w);
}

std::string ItemUnequipped(const UnitInstance& unit, ItemId item) {
    JsonWriter w = UnitEvent("item_unequipped");
    w.Key("unit");
    WriteUnit(w, unit);
    w.Field("item", item);
    return Finish(w);
}

std::string ItemsCombined(const UnitInstance& unit, const ItemCombination& combination) {
    JsonWriter w = UnitEvent("items_combined");
    w.Key("unit");
    WriteUnit(w, unit);
    w.Field("first", combination.first);
    w.Field("second", combination.second);
    w.Field("result", combination.result);
    return Finish(w);
}

std::string ItemConsumed(const UnitInstance& unit, ItemId consumable, const std::vector<ItemId>& returned) {
    JsonWriter w = UnitEvent("consumable_used");
    w.Key("unit");
    WriteUnit(w, unit);
    w.Field("item", consumable);
    w.Key("returned").BeginArray();
    for (ItemId item : returned) w.UInt(item);
    w.EndArray();
    return Finish(w);
}

// (revision 5) Trait system v2, private to the player.
std::string TraitChoiceOffered(const TraitChoice& choice) {
    JsonWriter w = Start("trait_choice");
    w.Field("event", "offered");
    w.Key("choice");
    WriteTraitChoice(w, choice);
    return Finish(w);
}

std::string TraitChoiceResolved(const TraitChoice& choice, int index, bool automatic) {
    JsonWriter w = Start("trait_choice");
    w.Field("event", "resolved");
    w.Key("choice");
    WriteTraitChoice(w, choice);
    w.Field("index", index);          // -1: declined (a prototype: the star dust stays banked)
    w.Field("automatic", automatic);  // the phase ran out
    return Finish(w);
}

std::string TraitRewardsMsg(const TraitRewards& rewards, int starDustTotal) {
    JsonWriter w = Start("trait_rewards");
    w.Field("xp", rewards.xp);
    w.Field("gold", rewards.gold);
    w.Field("star_dust", rewards.starDust);
    w.Field("star_dust_total", starDustTotal);
    w.Field("unit", rewards.unit);   // a champion id given to the bench (the Rift Herald), 0 = none
    return Finish(w);
}

std::string ChampionUnlocked(ChampionId champion) {
    JsonWriter w = Start("champion_unlocked");   // revision 6
    w.Field("champion", champion);
    return Finish(w);
}

}  // namespace w2f::net::msg
