#include "w2f/net/Protocol.h"

#include <vector>

#include "w2f/Json.h"

namespace w2f::net {

namespace {

constexpr long long kMaxId = 9007199254740991LL;   // 2^53 - 1: what a JSON number in a JavaScript / Lua client can hold exactly
constexpr int kMaxShopIndex = 63;
constexpr int kMaxGiftIndex = 3;   // Mother Nature offers 1..4 gifts

struct Reader {
    const json::Value& object;
    ParseResult& result;

    bool Fail(const char* code, const std::string& detail) {
        result.ok = false;
        result.error = {code, detail};
        return false;
    }

    const json::Value* Take(const char* key) { return object.Find(key); }
    bool Int(const char* key, long long lo, long long hi, bool required, long long& out, bool& present) {
        const json::Value* v = Take(key);
        present = v != nullptr;
        if (v == nullptr) return required ? Fail("missing_field", std::string("\"") + key + "\" is required") : true;
        if (!v->IsNumber()) return Fail("wrong_type", std::string("\"") + key + "\" must be a number");
        long long n = 0;
        if (!v->ToInt(n)) return Fail("wrong_type", std::string("\"") + key + "\" must be a whole number");
        if (n < lo || n > hi) return Fail("out_of_range", std::string("\"") + key + "\" must be between " + std::to_string(lo) + " and " + std::to_string(hi));
        out = n;
        return true;
    }
    bool Bool(const char* key, bool& out) {
        const json::Value* v = Take(key);
        if (v == nullptr) return Fail("missing_field", std::string("\"") + key + "\" is required");
        if (!v->IsBool()) return Fail("wrong_type", std::string("\"") + key + "\" must be true or false");
        out = v->AsBool();
        return true;
    }
    bool String(const char* key, std::size_t minLen, std::size_t maxLen, bool required, std::string& out) {
        const json::Value* v = Take(key);
        if (v == nullptr) return required ? Fail("missing_field", std::string("\"") + key + "\" is required") : true;
        if (!v->IsString()) return Fail("wrong_type", std::string("\"") + key + "\" must be a string");
        if (v->AsString().size() < minLen || v->AsString().size() > maxLen) return Fail("out_of_range", std::string("\"") + key + "\" must be " + std::to_string(minLen) + "-" + std::to_string(maxLen) + " characters");
        out = v->AsString();
        return true;
    }
    bool Required(const char* key, long long lo, long long hi, long long& out) {
        bool present = false;
        return Int(key, lo, hi, true, out, present);
    }
};

}  // namespace

ParseResult ParseCommand(std::string_view text) {
    ParseResult r;
    auto fail = [&r](const char* code, const std::string& detail) {
        r.ok = false;
        r.error = {code, detail};
        return r;
    };
    if (text.size() > kMaxCommandBytes) return fail("too_large", "a command is at most " + std::to_string(kMaxCommandBytes) + " bytes");
    json::Value root;
    std::string parseError;
    if (!json::Parse(text, root, &parseError)) return fail("invalid_json", parseError);
    if (!root.IsObject()) return fail("not_an_object", "a command is a JSON object");

    Reader in{root, r};

    // "id" first, so that even a bad command's error can carry it.
    if (const json::Value* id = in.Take("id")) {
        long long n = 0;
        if (!id->IsNumber() || !id->ToInt(n) || n < 0 || n > kMaxId) return fail("wrong_type", "\"id\" must be a whole number between 0 and 2^53-1");
        r.hasId = true;
        r.id = n;
        r.command.hasId = true;
        r.command.id = n;
    }

    const json::Value* action = in.Take("action");
    if (action == nullptr) return fail("missing_action", "\"action\" is required");
    if (!action->IsString()) return fail("wrong_type", "\"action\" must be a string");
    const std::string& name = action->AsString();

    Command& c = r.command;
    long long v = 0;
    bool present = false;
    struct Known { const char* name; CommandType type; };
    static const Known kKnown[] = {{"buy_unit", CommandType::BuyUnit}, {"reroll_shop", CommandType::RerollShop}, {"pick_gift", CommandType::PickGift}, {"buy_xp", CommandType::BuyXp}, {"set_shop_lock", CommandType::SetShopLock},
                                   {"sell_unit", CommandType::SellUnit}, {"move_unit", CommandType::MoveUnit}, {"equip_item", CommandType::EquipItem},
                                   {"unequip_item", CommandType::UnequipItem}, {"combine_items", CommandType::CombineItems}, {"get_state", CommandType::GetState}, {"get_fight", CommandType::GetFight},
                                   {"ping", CommandType::Ping}, {"get_catalog", CommandType::GetCatalog}, {"pick_trait_choice", CommandType::PickTraitChoice},
                                   {"queue", CommandType::JoinQueue}, {"leave_queue", CommandType::LeaveQueue}, {"leave_match", CommandType::LeaveMatch},
                                   {"register", CommandType::Register}, {"login", CommandType::Login}, {"resume_session", CommandType::ResumeSession}, {"logout", CommandType::Logout},
                                   {"get_profile", CommandType::GetProfile}, {"get_friends", CommandType::GetFriends}, {"friend_request", CommandType::FriendRequest},
                                   {"friend_accept", CommandType::FriendAccept}, {"friend_decline", CommandType::FriendDecline}, {"friend_remove", CommandType::FriendRemove},
                                   {"accept_match", CommandType::AcceptMatch}, {"decline_match", CommandType::DeclineMatch}, {"set_icon", CommandType::SetIcon},
                                   {"party_invite", CommandType::PartyInvite}, {"party_accept", CommandType::PartyAccept}, {"party_decline", CommandType::PartyDecline},
                                   {"party_leave", CommandType::PartyLeave}, {"party_kick", CommandType::PartyKick}, {"party_promote", CommandType::PartyPromote},
                                   {"party_mode", CommandType::PartyMode}, {"chat", CommandType::Chat}, {"get_chat", CommandType::GetChat}, {"get_match", CommandType::GetMatch},
                                   {"get_ladder", CommandType::GetLadder}, {"get_store", CommandType::GetStore}, {"buy_item", CommandType::BuyItem},
                                   {"equip_cosmetic", CommandType::EquipCosmetic}, {"get_missions", CommandType::GetMissions}, {"change_password", CommandType::ChangePassword},
                                   {"set_najmi_side", CommandType::SetNajmiSide}};
    bool found = false;
    for (const Known& k : kKnown) {
        if (name == k.name) { c.type = k.type; found = true; }
    }
    if (!found) return fail("unknown_action", "unknown action \"" + (name.size() > 40 ? name.substr(0, 40) + "..." : name) + "\"");

    // Exactly the documented fields, nothing else: a typo such as "shop_idx" is an error, not a silently missing value.
    std::vector<const char*> allowed;   // a vector, NOT an initializer_list: that would dangle after its assignment
    switch (c.type) {
        case CommandType::BuyUnit: allowed = {"id", "action", "shop_index"}; break;
        case CommandType::PickGift: allowed = {"id", "action", "gift_index"}; break;
        case CommandType::SellUnit: allowed = {"id", "action", "unit_id"}; break;
        case CommandType::MoveUnit: allowed = {"id", "action", "unit_id", "location", "x", "y"}; break;
        case CommandType::EquipItem: allowed = {"id", "action", "unit_id", "item_id"}; break;
        case CommandType::UnequipItem: allowed = {"id", "action", "unit_id", "slot"}; break;
        case CommandType::CombineItems: allowed = {"id", "action", "first", "second"}; break;
        case CommandType::SetShopLock: allowed = {"id", "action", "locked"}; break;
        case CommandType::SetNajmiSide: allowed = {"id", "action", "side"}; break;
        case CommandType::GetFight: allowed = {"id", "action", "fight_index"}; break;
        case CommandType::PickTraitChoice: allowed = {"id", "action", "index"}; break;
        case CommandType::JoinQueue: allowed = {"id", "action", "mode", "ready_check"}; break;
        case CommandType::SetIcon: allowed = {"id", "action", "icon"}; break;
        case CommandType::Register:
        case CommandType::Login: allowed = {"id", "action", "username", "password"}; break;
        case CommandType::ResumeSession: allowed = {"id", "action", "session"}; break;
        case CommandType::GetProfile:
        case CommandType::FriendRequest:
        case CommandType::FriendAccept:
        case CommandType::FriendDecline:
        case CommandType::FriendRemove:
        case CommandType::PartyInvite:
        case CommandType::PartyAccept:
        case CommandType::PartyDecline:
        case CommandType::PartyKick:
        case CommandType::PartyPromote:
        case CommandType::GetChat: allowed = {"id", "action", "username"}; break;
        case CommandType::PartyMode: allowed = {"id", "action", "mode"}; break;
        case CommandType::Chat: allowed = {"id", "action", "to", "text"}; break;
        case CommandType::GetMatch: allowed = {"id", "action", "match_id"}; break;
        case CommandType::BuyItem:
        case CommandType::EquipCosmetic: allowed = {"id", "action", "item"}; break;
        case CommandType::ChangePassword: allowed = {"id", "action", "password", "new_password"}; break;
        case CommandType::PartyLeave:
        case CommandType::GetLadder:
        case CommandType::GetStore:
        case CommandType::GetMissions:
        case CommandType::Logout:
        case CommandType::GetFriends:
        case CommandType::LeaveQueue:
        case CommandType::LeaveMatch:
        case CommandType::AcceptMatch:
        case CommandType::DeclineMatch:
        case CommandType::RerollShop:
        case CommandType::BuyXp:
        case CommandType::GetState:
        case CommandType::GetCatalog:
        case CommandType::Ping: allowed = {"id", "action"}; break;
    }
    for (std::size_t i = 0; i < root.MemberCount(); ++i) {
        const std::string& key = root.MemberKey(i);
        bool ok = false;
        for (const char* a : allowed) ok = ok || key == a;
        if (!ok) return fail("unknown_field", "\"" + (key.size() > 40 ? key.substr(0, 40) + "..." : key) + "\" is not a field of " + ToString(c.type));
    }

    bool ok = true;
    switch (c.type) {
        case CommandType::BuyUnit:
            ok = in.Required("shop_index", 0, kMaxShopIndex, v);
            c.shopIndex = static_cast<int>(v);
            break;
        case CommandType::PickGift:
            ok = in.Required("gift_index", 0, kMaxGiftIndex, v);
            c.giftIndex = static_cast<int>(v);
            break;
        case CommandType::SellUnit:
            ok = in.Required("unit_id", 1, 4294967295LL, v);
            c.unit = static_cast<UnitId>(v);
            break;
        case CommandType::MoveUnit: {
            ok = in.Required("unit_id", 1, 4294967295LL, v);
            c.unit = static_cast<UnitId>(v);
            if (!ok) break;
            const json::Value* loc = in.Take("location");
            if (loc == nullptr) { ok = in.Fail("missing_field", "\"location\" is required"); break; }
            if (!loc->IsString()) { ok = in.Fail("wrong_type", "\"location\" must be \"bench\" or \"board\""); break; }
            if (loc->AsString() == "bench") c.location = LocationType::Bench;
            else if (loc->AsString() == "board") c.location = LocationType::Board;
            else { ok = in.Fail("out_of_range", "\"location\" must be \"bench\" or \"board\""); break; }
            const bool bench = c.location == LocationType::Bench;
            ok = in.Required("x", 0, bench ? kBenchSlots - 1 : kBoardColumns - 1, v);
            c.x = static_cast<int>(v);
            if (!ok) break;
            if (bench) {
                // The bench has a single row; "y" may be given (as 0) for symmetry with the board.
                ok = in.Int("y", 0, 0, false, v, present);
                c.y = 0;
            } else {
                ok = in.Required("y", 0, kBoardRows - 1, v);
                c.y = static_cast<int>(v);
            }
            break;
        }
        case CommandType::EquipItem:
            ok = in.Required("unit_id", 1, 4294967295LL, v);
            c.unit = static_cast<UnitId>(v);
            if (!ok) break;
            ok = in.Required("item_id", 1, 4294967295LL, v);
            c.item = static_cast<ItemId>(v);
            break;
        case CommandType::UnequipItem:
            ok = in.Required("unit_id", 1, 4294967295LL, v);
            c.unit = static_cast<UnitId>(v);
            if (!ok) break;
            ok = in.Required("slot", 0, kMaxItemsPerUnit - 1, v);
            c.slot = static_cast<int>(v);
            break;
        case CommandType::SetShopLock:
            ok = in.Bool("locked", c.locked);
            break;
        case CommandType::SetNajmiSide: {
            const json::Value* side = in.Take("side");
            if (side == nullptr) { ok = in.Fail("missing_field", "\"side\" is required"); break; }
            if (!side->IsString()) { ok = in.Fail("wrong_type", "\"side\" must be \"win\" or \"lose\""); break; }
            if (side->AsString() == "win") c.najmiWin = true;
            else if (side->AsString() == "lose") c.najmiWin = false;
            else ok = in.Fail("out_of_range", "\"side\" must be \"win\" or \"lose\"");
            break;
        }
        case CommandType::CombineItems:
            ok = in.Required("first", 1, 4294967295LL, v);
            c.item = static_cast<ItemId>(v);
            if (!ok) break;
            ok = in.Required("second", 1, 4294967295LL, v);
            c.item2 = static_cast<ItemId>(v);
            break;
        case CommandType::GetFight:
            ok = in.Required("fight_index", 0, kMaxPlayers - 1, v);
            c.fightIndex = static_cast<int>(v);
            break;
        case CommandType::PickTraitChoice:
            ok = in.Required("index", -1, 7, v);
            c.choiceIndex = static_cast<int>(v);
            break;
        case CommandType::PartyMode:
        case CommandType::JoinQueue: {
            const json::Value* mode = in.Take("mode");
            if (mode == nullptr) { ok = in.Fail("missing_field", "\"mode\" is required"); break; }
            if (!mode->IsString()) { ok = in.Fail("wrong_type", "\"mode\" must be \"bots\", \"normal\" or \"ranked\""); break; }
            if (mode->AsString() == "bots") c.queueMode = QueueMode::Bots;
            else if (mode->AsString() == "normal") c.queueMode = QueueMode::Normal;
            else if (mode->AsString() == "ranked") c.queueMode = QueueMode::Ranked;
            else ok = in.Fail("out_of_range", "\"mode\" must be \"bots\", \"normal\" or \"ranked\"");
            if (ok && c.type == CommandType::JoinQueue && in.Take("ready_check") != nullptr) ok = in.Bool("ready_check", c.readyCheck);
            break;
        }
        case CommandType::SetIcon:
            ok = in.Required("icon", 1, 99999, v);
            c.icon = static_cast<int>(v);
            break;
        case CommandType::Register:
        case CommandType::Login:
            ok = in.String("username", 1, 32, true, c.username) && in.String("password", 1, 128, true, c.password);
            break;
        case CommandType::ResumeSession:
            ok = in.String("session", 1, 64, true, c.session);
            break;
        case CommandType::GetProfile:
            ok = in.String("username", 1, 32, false, c.username);
            break;
        case CommandType::FriendRequest:
        case CommandType::FriendAccept:
        case CommandType::FriendDecline:
        case CommandType::FriendRemove:
        case CommandType::PartyInvite:
        case CommandType::PartyAccept:
        case CommandType::PartyDecline:
        case CommandType::PartyKick:
        case CommandType::PartyPromote:
        case CommandType::GetChat:
            ok = in.String("username", 1, 32, true, c.username);
            break;
        case CommandType::Chat:
            ok = in.String("to", 1, 32, true, c.to) && in.String("text", 1, kMaxChatBytes, true, c.text);
            break;
        case CommandType::GetMatch:
            ok = in.Required("match_id", 1, 9007199254740991LL, v);
            c.matchId = static_cast<std::uint64_t>(v);
            break;
        case CommandType::BuyItem:
        case CommandType::EquipCosmetic:
            ok = in.String("item", 1, 40, true, c.storeItem);
            break;
        case CommandType::ChangePassword:
            ok = in.String("password", 1, 128, true, c.password) && in.String("new_password", 1, 128, true, c.newPassword);
            break;
        case CommandType::PartyLeave:
        case CommandType::GetLadder:
        case CommandType::GetStore:
        case CommandType::GetMissions:
        case CommandType::Logout:
        case CommandType::GetFriends:
        case CommandType::LeaveQueue:
        case CommandType::LeaveMatch:
        case CommandType::AcceptMatch:
        case CommandType::DeclineMatch:
        case CommandType::RerollShop:
        case CommandType::BuyXp:
        case CommandType::GetState:
        case CommandType::GetCatalog:
        case CommandType::Ping:
            break;
    }
    if (!ok) return r;   // the reader already recorded why

    r.ok = true;
    return r;
}

}  // namespace w2f::net
