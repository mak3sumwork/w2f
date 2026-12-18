# Network protocol and server

> **Protocol 1 is frozen** (Phase C). The machine-readable contract is `docs/schemas/server-message.schema.json` and `client-command.schema.json`, checked against real traffic by the test suite; the integration guide for a
> Unreal Engine client, with the combat log and its animation timings explained, is `docs/UE5-Integration.md`. This file is the prose reference. Within protocol 1 the server only adds (fields, messages, appended enum values);
> `welcome.protocol` is the major version (1) and `welcome.protocol_revision` counts the additive revisions.

`build/w2f_server` hosts one lobby and one match at a time. Clients (Unreal Engine 5, a web page, a test script) connect over a
**WebSocket** and exchange **JSON text messages**: one JSON object per WebSocket text frame, in both directions. There is no
binary format, no floating point anywhere, and nothing a client sends can change the game except the commands below, each of which
the engine validates again by itself.

```
w2f_server [--port 7777] [--bind 0.0.0.0] [--players 8] [--bots N] [--data DIR] [--seed N] [--autosave FILE] [--resume FILE] [--join-code CODE] [--fast]
```
`--players 2..8` seats per match (default 8). `--bots 0..players-1` makes that many seats AI players (see "Bot seats"): `--bots 7` lets one person play a whole match alone. `--seed` fixes every match's seed (default: random per match). `--data` is the folder with
`v2/` (champions, traits, items, PvE), `mother_nature.json`, `progression.json`, `text_en.json`. `--autosave FILE` writes the restart point (the engine's start-of-Planning snapshot plus the seats) there
(atomically; deleted when the match ends), `--resume FILE` restores a match from it after a crash, `--join-code CODE` makes the server private (`?code=CODE` on every connection; HTTP 403 otherwise). See `docs/deploy.md`. `--fast` shortens every phase for client development. Ctrl-C / SIGTERM stop it cleanly (clients get close code 1001).

## Architecture: the engine does not know the network exists
```
 client ──ws──▶ TcpServer ──▶ WebSocket codec ──▶ GameServer ──▶ MatchManager (engine)
 client ◀──ws── TcpServer ◀── (frames) ◀──────── GameServer ◀── IMatchListener events
   net/ (sockets, RFC 6455, JSON protocol, lobby)                    src/ + include/w2f/ (rules)
```
* **`src/` and `include/w2f/`** (the engine) contain no socket header and no reference to the network layer; `make check-isolation`
  greps for it, and the engine's own tests (`make test-engine`) link *without* the network objects.
* **`net/`** uses only the engine's public interface: `MatchManager::Try*` to act, `IMatchListener` to observe, const getters to read.
* **`GameServer`** is the only code that talks to the engine and it never touches a socket: it is fed `OnConnect / OnMessage /
  OnDisconnect` and answers through a two-method `IServerTransport`. So the entire protocol is tested without a network, and
  `TestNetworkedMatchEqualsBareEngine` records every command a networked match executes, replays them on a bare `MatchManager`, and
  requires the identical final state hash.
* **`TcpServer`** is one thread and one `poll()` loop with non-blocking sockets. The game tick (30 Hz) runs on the same thread between
  network reads, so a message is always handled entirely before or entirely after a tick. Wall-clock time is read only by the loop
  that paces ticks (`RunServerLoop`); the engine never reads a clock.

## Bot seats
With `--bots N` the **last N seats are AI players**; the humans are seats `0 .. players-N-1`, the lobby waits for `players - N` connections and the match starts when the last human arrives.
A bot is an `AIBotController` driven by `GameServer` once per tick *after* the engine's tick; it plays only through the same `MatchManager::Try*` calls a client uses, so it cannot break a rule. Each round, in Planning, it
banks gold for interest ((stage - 1) x 10, at most 50; it spends it when its health is 50 or less), buys XP with everything above 50 and up to the level it wants for the stage, buys units (star-ups and champions that advance its synergies first; when its roster is full it sells its weakest single 1-star unit to make room for something better), rerolls the shop with the gold above its savings from stage 2 on, fields the best `level` units (strength plus synergy; tanks in front),
and puts every item in its bag on a fielded unit (defence on tanks, damage on damage dealers, two components that combine first). In Mother Nature's phase it takes a unit it has room for, then an item, gold, XP (a heal when it is hurt).
Nothing about a bot is private information the server hands out: it has no connection, so its gold, shop and bench are never sent to anyone, and its board is public like any player's. `match_started.bot_seats` says which seats are AI.
The bots' commands are not reported to `SetCommandObserver` (that hook is for client commands). After a match the lobby reopens with the same bot seats.

## Connecting
`ws://host:7777/` (any path; plain `ws`, no TLS: put a TLS-terminating proxy in front for `wss`).
* The server assigns the **lowest free human seat** (`player_id`) the moment a client connects and answers with `welcome`.
* When all human seats are taken the **match starts by itself**.
* A client that leaves the lobby frees its seat. A client that leaves during a match keeps its seat reserved.
* Every new player gets a random **reconnect token** in `welcome`. Reconnect with `ws://host:7777/?token=<token>`: the client gets its
  seat back plus a full resync (see below). A token is 32 lowercase hex characters; anything else is treated as "no token".
  If the same token connects twice, the newer connection wins and the older one receives error `replaced` and close code 4001.
* Once the match is running, connections without a valid token are refused (error `match_in_progress`, close code 1013).
* After the match ends the server waits 20 s (players read the result), disconnects everyone with 1000, and opens a fresh lobby.

## Client -> server
Every command is an object with `"action"` and that action's fields, and optionally `"id"` (integer 0..2^53-1) which is copied into the
answer. **Unknown actions, unknown fields, missing fields, wrong types, non-integers and out-of-range numbers are all refused** (see errors).
A message is at most 4096 bytes.

| action | fields | notes |
|---|---|---|
| `buy_unit` | `shop_index` 0..63 | Planning, **Combat and Resolution** (else `WrongPhase`); `ShopClosed` in round 1 and Mother Nature's rounds. Outside Planning the champion goes to the **bench** and may only merge with bench units (`RosterFull` if the bench is full, `UnitInCombat` if it would merge into a fighter) |
| `reroll_shop` | | Planning, Combat, Resolution; `ShopClosed` in round 1 and Mother Nature's rounds |
| `pick_gift` | `gift_index` 0..3 | Mother Nature's phase only (else `WrongPhase`): take one of the offered gifts, free. `AlreadyPicked` / `InvalidSlot` when refused |
| `buy_xp` | | Planning, Combat, Resolution |
| `sell_unit` | `unit_id` | Planning; in Combat / Resolution bench units only (`UnitInCombat` for a unit on the board) |
| `move_unit` | `unit_id`, `location` `"bench"`\|`"board"`, `x`, `y` | bench: `x` 0..8 (`y` optional, must be 0); board: `x` 0..6, `y` 0..3 (3 = front row). Swaps with whatever is there. In Combat / Resolution only bench <-> bench (`UnitInCombat` otherwise). The board holds as many units as the player's level (`BoardFull`) |
| `equip_item` | `unit_id`, `item_id` | the item comes from the player's item bag. Planning; in Combat / Resolution onto bench units only. An **Item Remover** (consumable) takes all items off the unit instead (`NoItemsToRemove` if it has none) |
| `unequip_item` | `unit_id`, `slot` 0..2 | back to the bag. Same phase rule as `equip_item` |
| `set_shop_lock` | `locked` (true / false) | (revision 3) lock or unlock the shop: a locked shop keeps its offer through the next round's automatic refresh (buying and rerolling still work; it stays locked until you unlock). `state.shop_locked` says which |
| `combine_items` | `first`, `second` (item ids) | (revision 2) combine two base components that are both **in the item bag** into the finished item (recipes in data/v2/items.json, either order; the same id twice needs two copies). `InvalidItem` (nothing changes) if either is not in the bag or there is no recipe. Answered with `result`, a `bag_event` (`event` `combined`, `first`, `second`, `result`) and the new `state`. Same phase rules as `equip_item` |
| `pick_trait_choice` | `index` -1..7 | (revision 5) answer the pending trait choice in `state.trait_choice`: an option index; `-1` declines a **prototype** (Najmi: the star dust stays banked; a Hexagon **module** must be picked: `InvalidSlot`). `AlreadyPicked` when nothing is pending. Planning, Combat, Resolution; whatever is still open when the next Combat begins is settled for the player (a module: the first option). (revision 6) A Najmi cash-out is NOT settled: it stays open until picked or replaced by a bigger one |
| `get_state` | | re-send `state` and `public_state` |
| `get_fight` | `fight_index` 0..7 | this round's combat log of any fight (they are public) |
| `get_catalog` | | answered with `catalog`: what every champion / item / trait id means. Works in the lobby too (costs 5 rate-limit tokens) |
| `ping` | | answered with `pong`, works in the lobby too |

Every command that reaches the engine is answered with a `result` (below). Commands are only ever executed for the connection's own
seat: a player cannot name another player, and another player's unit id is simply `InvalidUnit` for them.

### Example
```json
{"action": "buy_unit", "shop_index": 2, "id": 17}
{"type": "result", "id": 17, "action": "buy_unit", "result": "Ok", "ok": true}
```

## Server -> client
Each message has a `"type"`.

### Sent to one player only (private)
| type | when | fields |
|---|---|---|
| `welcome` | on connect | `protocol` (1), `protocol_revision`, `player_id`, `token`, `reconnected`, `seats` (all seats), `bots` (how many of them are AI), `connected` (humans), `match_running` |
| `result` | answer to a command | `id` (if given), `action`, `result`, `ok`. `result` is the engine's `ActionResult`: `Ok`, `WrongPhase`, `InvalidPlayer`, `PlayerEliminated`, `NotEnoughGold`, `InvalidSlot`, `EmptySlot`, `RosterFull`, `BoardFull`, `MaxLevel`, `InvalidUnit`, `ItemsFull`, `InvalidItem`, `ShopClosed`, `AlreadyPicked`, `NoItemsToRemove` (an Item Remover on a unit with no items: refused, kept) |
| `error` | a bad message | `code`, `detail`, `id` (if readable) |
| `pong` | answer to `ping` | `id` |
| `state` | whenever anything private changed | `player_id`, `alive`, `health`, `gold`, `level`, `xp`, `xp_to_next`, `streak`, `shop` (champion ids, 0 = empty), `bench` (9 entries: a unit or `null`), `board` (units), `item_bag` (item ids), `gifts` (Mother Nature: the offers still open, each `{index, gift, name, kind: gold\|xp\|heal\|item\|unit, amount \| item \| champion + cost}`; empty once picked and outside her phase), `gift_settled`, (revision 5) `traits` (`star_dust`, `trait_gold`, `takedown_counter`, `unit_granted`, `modules`: chosen Hexagon module ids; revision 6: `unlocked`: unlockable champions this player's shop may offer), `trait_choice` (as in `trait_choice`; kind `none` when nothing is pending) |
| `trait_choice` | (revision 5) a trait asks / the choice was made | `event` `offered` (`choice`) or `resolved` (`choice`, `index`: -1 = declined, `automatic`: the phase ran out). A `choice` is `{kind: none\|module\|prototype, trait, tier, options: [module ids \| item ids], bonus_gold, bonus_items (revision 6: a Najmi cash-out's extra items), can_decline}`; a prototype's `tier` is the cash-out = hundreds of star dust (1..6) |
| `champion_unlocked` | (revision 6) the player unlocked an unlockable champion (Hexa: 7 Hexagon star levels at level 8) | `champion`: it can now appear in their shop |
| `trait_rewards` | (revision 5) after a combat, when the player's traits paid anything | `xp` (Selini Enlightenment), `gold` (Selini Prosperity takedowns, Hexagon's Mining Drill), `star_dust` (gained), `star_dust_total` (the Najmi bank), `unit` (a champion given to the bench: Vyolith; 0 = none) |
| `income` | start of every round | `player_id`, `round`, `base_gold`, `interest_gold`, `streak_gold`, `passive_xp`, `total_gold` |
| `pve_drop` | won a PvE round | `drop` (`gold`\|`champion`\|`item`) and `gold` / `champion` / `item` |
| `gift_event` | Mother Nature | `event` `offered` (`gifts`: as in `state`) when her phase opens, `picked` (`gift`, `automatic`: the time ran out and the first offer was taken, `gold_converted`: > 0 when a unit gift had no room and was paid as gold) |
| `unit_event` | the player's own units changed | `event`: `bought`, `sold`, `moved`, `merged`, `item_equipped`, `item_unequipped`, `items_combined` (`first`, `second`, `result`: two items on the unit became one), `consumable_used` (an Item Remover was used on the `unit`: `item`, `returned`: the items that came off, in slot order; each also came as an `item_unequipped`), plus the `unit` (as `{id, champion, star, location, x, y, items}`) and event-specific fields |

A **unit** is `{"id", "champion", "star", "location": "bench"|"board", "x", "y", "items": [item ids]}`.

### Sent to everyone (public: visible to every player anyway)
| type | when | fields |
|---|---|---|
| `lobby` | someone joined / left before the match | `seats`, `bots`, `connected` (humans), `players` (the human seats taken) |
| `catalog` | answer to `get_catalog` | `champions` (`id`, `name`, `cost`, `role` `tank`\|`damage`, `monster`, `summon`, `traits`, `hp[3]`, `attack_damage[3]`, `attack_speed_milli`, `range`, `max_mana`, `ability`, `passive` names; the PvE monsters are included, flagged `monster`), `items` (`id`, `name`, `components` (two ids for a finished item), `stats`, `traits` granted, `has_effect`, `consumable`: the Item Remover, used up by `equip_item`), `traits` (`id`, `name`, `breakpoints`), `text` (`language`, `entries`: the display text, a flat key -> string map from `data/text_en.json`; keys in `docs/UE5-Integration.md` section 5) |
| `match_started` | the match begins (and on reconnect) | `player_id`, `seats`, `bot_seats` (the AI seats), `tick_rate` (30), `phase_ticks` (`mother_nature`, `planning`, `combat`, `resolution`), `mother_nature_every` (every N rounds; 0 = no Mother Nature data), `board` dimensions, `combat_event_types` (names, index = event type number) |
| `phase` | every phase change (and on reconnect) | `phase` (`MotherNature`\|`Planning`\|`Combat`\|`Resolution`\|`MatchOver`), `round`, `stage`, `round_in_stage`, `pve`, `mother_nature` (this is one of her rounds: a gift phase first, and no shop until the round is over), `shop_closed` (no shop this round: Mother Nature's, or the opening round 1 where everyone is dealt a free unit), `duration_ticks` (the phase's REAL length: a Combat phase lasts as long as the round's longest fight plus a 2 s linger, at least 3 s and at most 35 s, and this is known from its first tick), `ticks_remaining`, `server_tick`. Clients count the phase down themselves at 30 ticks/s |
| `public_state` | whenever it changed | `round` and `players`: `player_id`, `alive`, `health`, `level`, `streak`, `placement`, **`board`** and (revision 2) **`bench`** (units, with their items: public, so a client can show a scouted arena). Gold, XP, shop and item bag are **not** in it |
| `combat_summary` | a Combat phase begins | `round`, `fights`: `index`, `home`, `away` (`null` for monsters), `away_is_ghost`, `away_is_monsters`, `encounter`, `events` |
| `player_damaged` | a PvP round resolved | `player_id`, `damage`, `health` |
| `player_eliminated` | | `player_id`, `placement` |
| `match_over` | the match ended | `winner`, `placements` (per seat) |

### Combat logs
The `combat` message carries a whole fight, ready to play back: the client just replays the events at their ticks (tick 0 = start of
the Combat phase) and simulates nothing. It is sent to the players *in* that fight (both sides of a PvP fight; the home player of a PvE
or ghost fight); anyone can fetch any fight with `get_fight`, and a reconnecting player gets theirs again.

```
{"type": "combat", "round": 5, "fight_index": 1, "home": 3, "away": 6, "away_is_ghost": false, "away_is_monsters": false, "encounter": 0,
 "unit_items": {"16777217": [4]}, "winner": "home"|"away"|"draw", "winner_survivors": 4, "end_tick": 812, "survivors": [4, 0], "checksum": "1f2e...16 hex digits",
 "columns": ["tick", "type", "team", "unit", "other", "from_x", "from_y", "to_x", "to_y", "amount", "hp_after", "champion", "star",
             "absorbed", "subtype", "flags", "ability", "duration", "mana_max", "mana_regen", "reduced", "trait_id", "windup", "flight", "kind", "shape", "size"],
 "events": [[0, 0, 0, 16777217, 0, 0, 0, 3, 5, 500, 500, 9008, 1, 0, 0, 0, 0, 0, 60000, 0, 0, 0, 0, 0, 0, 0, 0], ...]}
```
Each event is an array in the order of `columns`; `type` indexes `combat_event_types` in `match_started` (`Spawn, Move, Attack, Damage, Death,
SpellCast, ShieldApplied, ShieldEnded, StatusApplied, StatusEnded, ManaChanged, Heal, TraitActivated, Teleport, SpellInterrupted, Overtime`), and which
columns each type uses is documented in `include/w2f/Combat.h`. `checksum` is the engine's 64-bit FNV-1a over the events (hex, because 64
bits do not fit a JSON number): a client can recompute it to verify the stream arrived intact. Damage and eliminations are *not* in the log:
they arrive as `player_damaged` / `player_eliminated` when the round resolves.

The last five columns are the **presentation contract**: `windup`, `flight`, `kind`, `shape`, `size` (an Attack's swing and projectile timings, a SpellCast's area, a typed damage-over-time's visual). **A row's tick is the moment its effect
lands**; an animation may start earlier by `windup` (+ `flight`). A fight goes into **overtime** at tick 900 (an `Overtime` row: everything acts 4x faster) and continues until one team is wiped out: there is no time-out and no draw by time
(only a same-tick mutual wipe-out; a 120 s safety limit decides a fight that could never end). Everything, with the animation rules and a playback design, is in `docs/UE5-Integration.md`.

### Who gets what (privacy)
| | owner | other players |
|---|---|---|
| gold, XP, shop offer, item bag, income, PvE drops, Mother Nature offers and picks, own unit events | yes | **never** |
| board and bench (units, positions, items; the bench is public since revision 2), health, level, streak, alive / placement | yes | yes |
| phase, damage, eliminations, combat summary, combat logs, results | yes | yes |

This is enforced where the messages are built: private messages are queued *for a seat* and cannot reach another connection, and `public_state`
is generated without the private fields. `TestPrivacyAndDelivery` audits every message every client receives across a whole match.

### Errors
`error` messages carry a stable `code`:

| code | meaning |
|---|---|
| `invalid_json`, `not_an_object`, `missing_action`, `unknown_action`, `missing_field`, `unknown_field`, `wrong_type`, `out_of_range`, `too_large` | the message failed validation; nothing reached the game |
| `not_in_match` | a game command before the match started |
| `no_such_fight` | `get_fight` for a fight that does not exist this round |
| `rate_limited` | too many messages (a bucket of 30, refilling 15/s; `get_state` costs 3, `get_fight` 5) |
| `too_many_violations` | 50 errors on one connection: it is disconnected (close 1008) |
| `match_in_progress`, `match_finished` | connection refused (close 1013) |
| `replaced` | a newer connection took this seat (close 4001) |

An error never closes the connection by itself (except `too_many_violations`).

### Reconnecting
Connect with `?token=...`. The server sends, in this order: `welcome` (`reconnected: true`), `match_started`, `phase` (with the real `ticks_remaining`),
`state`, `public_state`, and during Combat / Resolution `combat_summary` and the player's own `combat`. That is everything needed to redraw the game as it is now.

## WebSocket details and limits
RFC 6455, server side, no extensions or subprotocols. Client frames must be masked, text only (binary is refused), messages at most 8 KiB, fragmentation allowed.
The handshake must arrive within 5 s, at most 8 KiB. The server pings every 15 s; a connection silent for 60 s is dropped; a client that stops reading (more than 16 MiB queued for it) is dropped;
at most 64 sockets are open at once. Protocol violations are answered with the RFC's close code: 1002 protocol error, 1003 binary, 1007 bad UTF-8, 1009 too large, 1008 policy.

| close code | why |
|---|---|
| 1000 | normal: match over, lobby reset |
| 1001 | server shutting down |
| 1002 / 1003 / 1007 / 1009 | malformed WebSocket traffic |
| 1008 | policy: too many violations, idle timeout, too slow to read |
| 1013 | try again later: match in progress |
| 4001 | replaced by a newer connection with the same token |

## Matchmaking: the queue server (revision 7, demo 1.2)
`w2f_server --queue [--fill-seconds N] [--players 8] [--fast]` runs MANY matches in one process and puts players into them from a queue
(`net/include/w2f/net/QueueServer.h`). A connection starts **idle** (the client's home screen) and gets `queue_status`:

    {"type":"queue_status","state":"idle","seats":8,"online":3,"matches":1}

| Command | Fields | Meaning |
|---|---|---|
| `queue` | `mode` `"bots"` \| `"normal"` | look for a match. `bots`: starts at once, you + (seats - 1) AI players. `normal`: waits for other players; the match starts when `seats` players search, or once the longest waiter has waited `--fill-seconds` (default 30), with AI players in the empty seats |
| `leave_queue` | | stop searching (`queue_status` idle, `reason` `cancelled`; `error` `not_searching` if you were not) |
| `leave_match` | | back to the home screen from a match (e.g. once you are eliminated). Your seat stays reserved for your token and the match goes on without you |

While searching the server sends `queue_status` every second (`state` `searching`, `mode`, `in_queue`, `waited_ms`, `fill_ms`). When a match is made you get
`match_found` (`mode`, `humans`, `bots`) and then exactly what a single-lobby server sends (`welcome`, `lobby`, `match_started`, ...): each match is an unchanged
`GameServer`. When the match ends (after the post-match wait) or you `leave_match`, the socket is **not** closed: you get `queue_status` idle with `reason`
`match_over` / `left_match` and can queue again. A reconnect with a match's token (`?token=...`) goes straight back into that match. In a match, `queue` /
`leave_queue` are answered with `error` `in_match`; idle, a match command is answered with `error` `not_in_match`. A single-lobby server answers all three with
`error` `no_queue`. A match nobody is connected to is closed after 2 minutes; at most 64 matches run at once (more players wait in the queue).

## Accounts, profiles, friends and Ranked (revision 8, demo 1.5)
`w2f_server --queue --accounts FILE` keeps player accounts in FILE (one JSON file, rewritten after every change: `net/include/w2f/net/Accounts.h`).
With accounts a connection must log in before it can `queue`; profiles and friends work from the home screen AND from inside a match.

| Command | Fields | Meaning |
|---|---|---|
| `register` | `username`, `password` | create an account (username 3-16 letters / digits / `_`, unique ignoring case; password 6-64 characters) and log in |
| `login` | `username`, `password` | log in (`error` `bad_credentials`) |
| `resume_session` | `session` | log in with the token from an earlier `auth` ("remember me"; `bad_session`) |
| `logout` | | forget this session |
| `get_profile` | [`username`] | anyone's profile; yours without a name |
| `get_friends` | | your friend list |
| `friend_request` / `friend_accept` / `friend_decline` / `friend_remove` | `username` | a request (asking back someone who asked you = friends), accept, refuse or cancel, remove |
| `queue` | `mode` `"ranked"` | like `normal`, and the placement moves your rank |

Messages: `auth` (`username`, `session`, `rank`) after a login, followed by `profile` and `friends`; `profile` (`username`, `online`, `created_ms`, `rank`,
`peak_points`, `stats`, `history`: the last 20 matches, newest first, each with `mode`, `placement`, `level`, `round`, `lp_change`, `points_after`, the `board`
the player last fought with, the lobby's `players` in placement order); `friends` (`friends`: `username`, `status` offline / online / searching / in_match,
`rank`; `incoming`; `outgoing`) after a login, every change and whenever a friend's status changes; `logged_out` (`reason` logout / elsewhere: one
connection per account, a newer login logs the older one out). A finished match sends each logged-in player their new `profile`.
`rank` = `tier` (Iron, Bronze, Silver, Gold, Platinum, Emerald, Diamond, Master, Grandmaster, Challenger), `division` (4 = IV .. 1 = I; 0 from Master),
`lp`, `points` (LP from Iron IV 0; 100 per division, Master at 2800, Grandmaster 3000, Challenger 3300). Ranked LP by placement: +40 +30 +20 +10 -10 -20 -30 -40,
never below Iron IV 0. `match_started.player_names` (every server) names every seat: the players' usernames, the AI players' generated usernames.
Errors: `no_accounts` (a server without `--accounts`), `not_logged_in`, `invalid_name`, `invalid_password`, `name_taken`, `bad_credentials`, `bad_session`,
`unknown_user`, `self`, `already_friends`, `already_requested`, `no_request`, `not_friends`, `too_many_friends`.
Passwords: PBKDF2-HMAC-SHA-256 with a random 16-byte salt per account (20 000 rounds; demo 2.1: `w2f_server` checks at most 2 passwords per tick -- `register`, `login` and `change_password` beyond that are answered a few ticks later, in arrival order); they travel in the clear over `ws://`, so an online server must sit
behind TLS (`wss://`, docs/deploy.md).

## Ready check and profile icons (revision 9, demo 1.9)
**Ready check.** `queue` takes an optional `ready_check: true`. When such a player's match is made, the server does not start it at once: everyone who asked
gets `match_found` with `ready_check: true` and `accept_ms` (10 000 by default) and answers with `accept_match` or `decline_match` (no fields). Each answer
sends everyone in the check a `ready_check` (`accepted`, `humans`, `you_accepted`, `remaining_ms`). When all have accepted, a last `ready_check` (`remaining_ms` 0)
is followed by the usual `welcome`, `lobby`, `match_started`, ... (no second `match_found`). A `decline_match`, `leave_queue`, logout, a new login elsewhere,
a disconnect or the timeout fails the check: whoever declined (or did not accept in time) gets `queue_status` idle with `reason` `declined`; everyone else is
searching again in their old place (`queue_status` searching, `reason` `requeued`). Players who queued without `ready_check` accept by queueing (older clients
behave exactly as before; `match_found` always carries `ready_check` / `accept_ms` now, false / 0 for them). A player in a check is `searching` for their friends;
`queue` during a check is answered with `error` `in_ready_check`, `accept_match` / `decline_match` outside one with `no_ready_check`.

**Profile icons.** `set_icon` (`icon`: the id of any champion in the pool; `error` `unknown_icon` otherwise) needs an account and answers with your new `profile`;
your friends get a fresh `friends`. `auth`, `profile` and every `friends` entry carry `icon` (0 = never chosen: the client shows a default), and
`match_started.player_icons` (queue server only) gives every seat's icon (0 for the AI players).

## Parties, chat, match records, the leaderboard and progression (revision 10, demo 2.0)
The client (FEEDBACK V10). Everything here needs `--queue --accounts FILE`; the progression part also needs `data/progression.json` (loaded by
`w2f_server` when it is in the data folder; without it the store / missions commands answer `error` `no_progression`). All of it works from the home screen and
from inside a match.

**Parties** (`QueueServer`, keyed by account; a party lives as long as its members are logged in):

| Command | Fields | Meaning |
|---|---|---|
| `party_invite` | `username` | invite a friend who is online (`not_friends`, `not_online`, `already_in_party`, `party_full`). Without a party you lead a new one. The invite is open for 60 s |
| `party_accept` / `party_decline` | `username` (who invited you) | join their party (you leave your old one; a party that was searching stops) or refuse (`no_invite`, `in_match`, `in_ready_check`, `party_full`) |
| `party_leave` | | leave (the next member leads; a party of one with no open invite is gone) |
| `party_kick` / `party_promote` | `username` | leader only (`not_leader`, `not_in_party`): remove a member (they get `error` `kicked`) / make them the leader |
| `party_mode` | `mode` | leader only: the queue the party's lobby shows (members' clients follow it) |

`party` (to every member on every change, and after login): `id` (0 = no party), `leader`, `mode`, `members` (leader first: `username`, `icon`, `level`, `border`,
`title`, `status`, `rank`), `invited` (open invites). `party_invite` to the invitee: `from`, `icon`, `size`, `mode`. **Queueing**: only the leader sends `queue`
(`not_leader`); every member must be idle (`party_busy`); Ranked takes parties of at most 2 (`party_too_big`). All members get `queue_status` searching; one
`leave_queue` stops the whole party. The matchmaker never splits a party (a party that does not fit waits for the next match). A ready check that a member declines
takes the whole party out of the queue: the decliner gets `reason` `declined`, the others `party_declined`; the rest of the lobby is `requeued`.

**Chat**: `chat` (`to`: a friend's username, or `"party"`; `text`: 1-300 bytes, control characters become spaces) answers with the line itself, sent to both ends:
`chat` (`channel` whisper / party, `from`, `to`, `text`, `time_ms`). Whispers go to friends only (`not_friends`); to an offline friend they are kept (30 per
friend, in memory) and delivered when they log in (`offline: true`). `get_chat` (`username`) answers `chat_history` (`with`, `lines`: `from`, `text`, `time_ms`; the
last 50 per pair, in memory: a server restart forgets them). `empty_text` for a blank line, `not_in_party` for party chat without a party.

**Match records**: every finished match is kept (all seats, 1st first; the newest 400 in the accounts file). `profile.history[]` carries `match_id`, `coins`, `xp`;
`get_match` (`match_id`) answers `match_detail` (`match_id`, `time_ms`, `mode`, `rounds`, `seats`: `username`, `bot`, `icon`, `border`, `title`, `placement`,
`level`, `round`, `board`) or `unknown_match`. **When a match ends** every logged-in player gets `profile`, `wallet`, `missions` and `post_game`: `match_id`, `mode`,
`rounds`, `placement`, `lp_change`, `rank` (after), `coins` (what this match paid in all: placement, level-ups, missions), `xp`, `coins_total`, `level_before`,
`level`, `level_xp`, `level_xp_next`, `daily_ends_ms`, `missions` (each with its new progress; `just_done` when this match finished it) and `seats` (as in
`match_detail`). **Leaderboard**: `get_ladder` answers `ladder` (`you`: your place, 0 = not ranked; `total`; `players`: the top 50 by LP, each `position`,
`username`, `icon`, `level`, `border`, `title`, `rank`).

**Progression** (`net/include/w2f/net/Progression.h`, data `data/progression.json`): coins and account XP per finished match by placement, scaled by mode
(Solo vs AI 50%, Normal 100%, Ranked 125%); account levels (level L needs min(1500, 500 + 50 (L - 1)) XP; each level up pays 150 coins); 3 daily + 3 weekly
missions drawn from a pool per UTC day / Monday-week (the same for everyone; kinds `play`, `top4`, `win`, `level`, `three_star`, `items`, `cost`, `champions`,
optionally limited to a mode), paid at once when done; a new account starts with 500 coins. `wallet` (after login, every purchase / equip and every match):
`coins`, `level`, `xp`, `xp_next`, `total_xp`, `border`, `title`, `arena` (the equipped store ids; a kind's default when none), `owned`. `missions`: `daily_ends_ms`,
`weekly_ends_ms`, `missions` (`id`, `period`, `text`, `progress`, `count`, `coins`, `xp`, `done`). The store: `get_store` -> `store` (`coins`, `items`: `id`,
`kind` border / title / arena, `name`, `desc`, `price`, `owned`, `equipped`, `default`); `buy_item` (`item`) -> `wallet` + `store` (`unknown_item`,
`already_owned`, `not_enough_coins`); `equip_cosmetic` (`item`) -> `wallet`, `profile`, `store` (`not_owned`; equipping a kind's default takes the other one off).
Coins are earned only; nothing is for sale for money. `profile` gains `level`, `border`, `title`; every `friends` entry `level`, `border`, `title` and
`party_size`; `match_started.player_borders` gives every human seat's border.

**Account**: `change_password` (`password`, `new_password`) answers `done` (`action`); it signs every other session out (`bad_credentials`, `invalid_password`).

## Crash recovery and private servers
`--autosave FILE` writes ONE file at the start of every Planning phase: the engine snapshot plus a small JSON "seats" record (each human seat's reconnect token, which seats are bots, the bots' state). `--resume FILE` restores
a match from it; the players reconnect with their tokens and are resynced exactly as after a dropped connection. A finished match deletes the file. `--join-code CODE` makes every connection bring `?code=CODE`.
Details, Docker and TLS: `docs/deploy.md`.

## Not built yet (deliberately)
* **TLS.** Terminate it in a proxy (`docs/deploy.md` has a Caddy setup).
* **Windows.** The socket layer has a Winsock branch that has never been compiled or run; Linux and macOS are tested.
* `--queue` has no `--autosave` / `--resume` yet; chat history lives in memory only (a restart forgets it).

## Testing
`make test-net` (`net/tests/net_tests.cpp`): the encoders against RFC vectors; the handshake and frame parser against the RFC's own examples and ~30 malformed cases each, plus fuzzing;
command validation with ~90 cases and 20,000 mutated messages; the lobby, reconnect, routing, privacy and rate limiting over a fake transport; a whole 3-player match audited message by message;
the networked-match-equals-bare-engine replay; every message kind checked against the JSON Schemas (and every command the parser accepts against the command schema); crash recovery (a resumed server plays on identically); the join code; the queue server (bots / normal queues, fill with bots, several matches, back home after a match, reconnect into a match, leave_match, abandoned matches); parties (invite / accept / lead / queue together / declines / kick / expiry), chat (whispers, offline delivery, history, party chat) and progression (coins, levels, missions, the store, post_game, match_detail, the ladder, password changes, the file); an eight-client soak test over real sockets with reconnects; and real loopback sockets for handshakes, close codes, fragmentation, abrupt disconnects, timeouts, the connection cap, slow readers and the production loop on a thread.
