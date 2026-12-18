# Decisions log

One line per decision: date — decision — why. Newest at the bottom. Claude Code adds to this whenever something is chosen that a future
session would otherwise have to re-think.

* 2026-12-12 — Port W2F to Luau instead of connecting Roblox to the C++ server — Roblox game servers can't host our C++ binary, and
  calling an external server over HttpService for every action would be slow, rate-limited and a second thing to host and pay for.
* 2026-12-12 — Keep the C++ architecture (server-authoritative, pure-function fights, replayable combat log, data-driven content) — it's
  what made W2F testable, and it fits Roblox's server/client model.
* 2026-12-12 — Engine is pure Luau tested with Lune — so Claude Code can run and verify the rules without Studio.
* 2026-12-12 — Own RNG (xoshiro128** via bit32), not Roblox `Random` — must run in Lune too and be reproducible from a seed.
* 2026-12-12 — Fights won't match the C++ fights bit-for-bit — different RNG; we compare winners, lengths and balance instead.
* 2026-12-12 — MVP = 13 champions (1–3 cost), 4 traits, 16 items, no Mother Nature / gods / augments — finish a fun full match first.
* 2026-12-12 — Order: engine → playable vs bots → multiplayer → visuals → story mode → content — the user's choice; multiplayer is tested with debug visuals first.
* 2026-12-12 — Story mode reuses the same round loop and simulator (StoryMatch), enemies are hand-built boards in data, rewards are never PvP power.
* 2026-12-12 — Roster v2: 35 champions (8/8/7/7/5), 8 origins + Blade Brothers + Hexa, 7 classes; stats from one formula (role × cost × star) — the old roster had inconsistent stats and many copy-paste spells. Source: docs/design/ROSTER_V2.md + the W2F Roster v2 sheet.
* 2026-12-12 — Rounding: halves round UP. Health to the nearest 10, AD to the nearest whole, ability numbers >=100 to the nearest 5 and <100 to the nearest whole. Per-star values in ROSTER_V2 are stored as written; nothing recomputes them at runtime.
* 2026-12-12 — MVP traits = the 7 classes + Helios. ROSTER_V2 engine work split into: new primitives / port from C++ / trait systems.
* 2026-12-12 — Tests use `require("@self/...")` in `tests/init.luau` — in Lune an `init` file acts as the directory itself, so `./x` resolves beside `tests`.
* 2026-12-12 — Tools come from the pinned `rokit.toml` (rojo 7.7.1, wally 0.3.2, lune 0.11.2, selene 0.33.0, StyLua 2.6.0, luau-lsp 1.70.1).
* 2026-12-12 — The `w2f-roblox` repo is PUBLIC (the user wants it on their GitHub profile).
* 2026-12-12 — First batch (R1–R3) = 14 champions: Bit, Bone, Mira, Nyx, Pyra, Rot, Fern, Lunis, Baira, Cyla, Faire, Ravik, Soul, Alesk. MVP traits = the 7 classes + Helios. The other 21 champions come in later batches (ROADMAP R8).
* 2026-12-12 — Void Vanguard renamed Vyolith and given the Tank role stats (the Bruiser stat line) instead of Fighter; Faire stays range 2 and is described as a short-range Duelist, not melee.
* 2026-12-12 — String requires (`require("./X")`, `@self/X`) everywhere in `src/Shared` — Lune resolves them natively and Roblox supports them, so one source of truth for Studio and for tests. To be confirmed in the Studio Play check.
* 2026-12-12 — Data source of truth is `tools/data_src/*.json` (stats extracted from ROSTER_V2, abilities hand-written); the converter validates before writing and `Data/init` validates on every load.
* 2026-12-12 — Only abilities the engine can fully do yet are in the data (Bone, Nyx, Rot, Fern, minus their unbuilt passives); the rest are listed by the converter as "not built yet". Partial passives stay out so no ability silently does less than its text and still looks finished.
* 2026-12-12 — Rot's Wound lasts 4 s (same as the poison); ROSTER_V2 gives no duration. Change it in `tools/data_src/champions.json` if you want another.
* 2026-12-12 — Physical ability damage scales with current AD / star base AD ("scales with bonus AD" in ROSTER_V2 is read as growth from buffs); magic scales with AP / 100.
* 2026-12-12 — Deaths are processed at the end of each tick, so simultaneous kills draw and unit id never decides a trade. Statuses land after the actions declared the same tick.
* 2026-12-12 — Generated data files are `--!nocheck` (the loose literals fight the strict type checker); the typed boundary is `Data/init` + `Validate`.
* 2026-12-12 — Balance flag for R2: Nyx can blind-lock a whole board in overtime (mana gain x4 while shielded: ~120 casts in a stalled fight). The balance sim should look at overtime mana scaling and at Fern-only boards stalling to the hard limit.
* 2026-12-12 — Odd player count = ghost board (a copy of another player's board). Beating the ghost hurts nobody; losing to it costs the player normal damage; the ghost's owner takes no damage and gets no result from the copy (user's call, same as C++ `game-loop.md`).
* 2026-12-12 — R1's guessed combat constants differ from C++ `CombatConfig` (sudden death, per-tick mana-from-damage cap, 15-tick hex step, hard-limit tie-breaks). Reconciling them is R2 step 0 (see NEXTUP.md).
* 2026-12-12 — Items v2 (`docs/design/ITEMS.md`): 36 items, one per component pair (the same component twice is allowed); an item's stats = the sum of its two components and its identity is its effect, never extra stats. Emblems are fixed for the new traits (Seed + component = origin, Orb + component = class; unique traits have none). Crit rule: units start at 0% crit chance and a critical strike deals +40% damage (C++ used +21%; balance decides).
* 2026-12-12 — MVP items = 8 components + 8 items (Sayona's Casket, Fishtank, Soul's Sword, Full Kit, Final Rampart, Twin Snipers, Overcharger, Pulsing Heart); any other recipe is refused with `NoRecipe` until its R8 batch.
* 2026-12-12 — R2 step 0: combat rules now follow C++ `CombatConfig`: 15-tick hex step, 8-tick repath backoff, sudden death (+10% hits per overtime second, heals/shields -50%),
  mana from damage pooled per tick and capped at 20 (none while casting), cast pauses the attack timer, overtime shortens running attack/move timers, hard limit decided by
  survivors -> Health -> coin, presentation windups 6 / 9 ticks and 12 hexes/s projectiles. Result on 300 random fights: 0 hard-limit ends (was 10), most casts by one unit 7 (was 174).
* 2026-12-12 — Overtime multiplies mana REGENERATION only (as in C++), not mana from attacks or damage. R1 multiplied every gain by 4, which fed the Nyx blind-lock.
* 2026-12-12 — Mana stays an integer (C++ keeps thousandths): mana from damage is `min(20, tick total // 10)`, the leftover fraction of the tick is dropped.
* 2026-12-12 — Kept from R1 (differs from C++): a unit is busy for the whole 15-tick step (C++ may attack the tick after stepping into range), and a blinded unit still attacks and misses
  (C++ blinded units do not attack). Both are locked mechanics with tests; revisit only if balance asks.
* 2026-12-12 — Crit roll draws no random number at 0% (as C++). Without items or traits a fight is fully deterministic apart from the limit coin, so the golden fights are 3 different
  boards (mixed, Fern mirror, Nyx+Fern vs Bone+Rot), not 3 seeds of one board.
* 2026-12-12 — Match config = C++ `GameConfig` numbers, except: no X-7 PvE rounds in the MVP (`pveRoundInLaterStages = 0`, C++ 7: the boss boards need monsters with
  primitives we do not have yet), and no Mother Nature rounds (already out of the MVP). Like C++ today, the shop is open in every round (`shopClosedOpeningRounds = 0`); the opening deals one free 1-cost unit.
* 2026-12-12 — Item ids: components 1-8 as in C++; the 36 finished items are 10-45 along the recipe grid's upper triangle (ITEMS.md order). MVP ids: 11 Sayona's Casket,
  20 Fishtank, 25 Soul's Sword, 29 Full Kit, 35 Final Rampart, 36 Twin Snipers, 40 Overcharger, 45 Pulsing Heart.
* 2026-12-12 — The Item Remover is not in the MVP (ITEMS.md's MVP list is components + 8 items), so the C++ 1-1 guaranteed drop of three removers is left out; Unequip stays.
* 2026-12-12 — Stage-1 PvE ported as in C++: Gloop, Spitter, Boulder (3 monster types, not the 2 NEXTUP guessed) and their encounters and drop tables. Spitter's -20% Armor
  needed a percent status, so ArmorPercent / MagicResistPercent were added (the roster needs them too: Autumn, the Queen, Phaisa casters).
* 2026-12-12 — Traits and items are data (Engine/Mods keys) with one engine implementation per key; no item or trait has its own code path.
* 2026-12-12 — Trait readings where ROSTER_V2 leaves room (confirm or change in tools/data_src/traits.json): Bruisers get the team Health AND their percent; Sorcerers get
  +20/45/80 AP in all (the team's 10 included); Bastion (6) "+25 for every other ally" is not doubled in the first 10 s; Helios rallies are a team event, so the (5) smite
  hits each enemy once per Rally, not once per Helios unit; a Duelist stack is gained on every attack, misses included.
* 2026-12-12 — Item readings where ITEMS.md leaves room: Twin Snipers' second bullet copies the first bullet's crit, applies Wound and execute, but is not an attack (no mana,
  no Duelist stack, no Marksman streak, no twin of its own); Pulsing Heart's damage does not scale with AP and its 4 s does not speed up in overtime; Final Rampart's last stand
  fires only when an ally's death leaves the wearer alone (a lone wearer from the start gets neither the reduction nor the last stand); Full Kit executes on attacks, twin
  shots and ability hits, never DoTs; Overcharger's +20 max mana skips units that never cast; Soul's Sword counts enemies that died this fight, on all damage the wearer deals.
* 2026-12-12 — Mana regeneration (items) follows C++: per tick, remainders carried, x4 in overtime, gains while locked in a cast are lost.
* 2026-12-12 — The user decided: the 8 MVP items get their full effects in R2, not only stats.
* 2026-12-12 — Targeting ported from C++: an out-of-range target is dropped for an enemy that is in range. (Sticky targeting alone left melee units idle next to enemies.)
* 2026-12-12 — Bots field melee units in the front rows and ranged ones in the back (C++ put only Tanks in front; melee fighters then lost seconds walking).
* 2026-12-12 — R2 balance: mean PvP fight 30.5 s vs the 15-25 s target, because only 25% of fielded units have an ability yet. No stats were tuned to hide it;
  re-measure when the ability batches (ROSTER_V2 Engine work A/B) land.
* 2026-12-12 — String requires confirmed in Studio (Play: server and client load 14 champions, 8 traits). R0's open check is closed.
* 2026-12-12 — Session order (user): R3 (first playable in Studio), then the abilities batch, then multiplayer (superseded by the next order below).
* 2026-12-12 — Interrupt (cancel an enemy cast or channel), the OnCrit hook and the hex zone are shared engine primitives: Interrupt serves Vega's channel + Head Shot, OnCrit serves Head Shot, Shatterguard and Hunter's Grip, and the hex zone serves Thorn's traps + Sanctuary Stone.
* 2026-12-12 — New order (user): finish R3, then real board & replay, then look/sound/feel, then multiplayer. Reason: the user plays against
  bots until the game feels real. Multiplayer rules stay in force meanwhile (server state only, validated commands, no single-player shortcuts).
* 2026-12-12 — The server loop (CommandRouter + Broadcaster + MatchRunner of ARCHITECTURE) is one pure module, `Shared/Protocol/Session.luau`, tested in Lune;
  `Server/Lobby.luau` is only Roblox glue (players, remotes, Heartbeat). Ready from every living human ends Planning early (after the bots played);
  with no human alive the match runs one phase per frame to its end; a human who leaves becomes a bot seat.
* 2026-12-12 — R3 debug client is 2D (ScreenGui hexes, no 3D): tap-to-select / tap-to-place works with mouse and touch. The 3D arena comes in R4.
* 2026-12-12 — Phases renumbered to match the build order (user): R4 = real board & replay (was R5), R5 = look, sound, feel (was R6), R6 = multiplayer (was R4);
  "R3.5" is now the unscheduled "Abilities batch". ROADMAP starts with a phase table.
* 2026-12-12 — Order (user): R4, then the Abilities batch (A), then R5 onward; all champions come with R8.
* 2026-12-12 — Final order (user, replaces the two entries above): R4 real board & replay, R5 abilities for the 14, R6 look/sound/feel, R7 all champions +
  abilities + items (the full W2F game), R8 gods/augments, R9 multiplayer, R10 story mode (last), R11 launch. Reason: "the game must be W2F, with every
  champion's ability, before multiplayer and story mode." Multiplayer rules stay in force throughout.
* 2026-12-12 — New phase R9 "mobile + faster game" right before multiplayer (user): 6 players per match, a faster pace (shorter phases and fights), phone layout.
  Multiplayer is now R10, story R11, launch R12. Until R9 the game stays at 8 players and the current timings.
* 2026-12-12 — Art pipeline (user's, docs/ART_PIPELINE.md) fitted to the architecture: a unit's look is data (unit file -> replayer), not a per-ability script;
  Meshy models are saved as .rbxm in src/Assets with an AnimationController (no Humanoid); one owner (a group) for every uploaded asset — open: the user picks it.
* 2026-12-13 — R4 arena geometry is fixed in the world: side A toward +z, B toward -z, column x toward +x (`Shared/Protocol/HexLayout.luau`, pure, Lune-tested).
  The away viewer's camera turns 180 degrees instead of the arena flipping; Mirror(x, y) = (6 - x, 7 - y) lands exactly on -world, so log coordinates are used as they are.
* 2026-12-13 — Board picking uses the ground plane + `HexLayout.FromWorld`, not part raycasts: gaps between tiles never miss and no arena part needs CanQuery.
* 2026-12-13 — Drag-and-drop reads the pointer with UserInputService (it needs the position every frame; UI-style input, not a gameplay action for the
  Input Action System). One path for mouse and touch; a press that moves under 8 px is a tap. A drop only sends `move` / `sell`; the model snaps back.
* 2026-12-13 — Unit billboards (name, stars, items, HP/mana) are sized in pixels, not studs, so they stay readable at the camera distance. A green / red team
  disc under every unit tells the sides apart even without the billboard.
* 2026-12-13 — R5: champion passives are Engine/Mods keys on the champion (`passive`, a value per star allowed), the same path traits and items use. No per-champion code.
* 2026-12-13 — Untargetable = never picked by any enemy selection (attacks AND every effect, areas included). Taunt = the holder must target the source while it lives.
* 2026-12-13 — Bone's revive: the first drop to 0 is "down" (keeps the hex, counts as alive for the fight's end, no Death, no takedown mana, DoTs on it end
  without jumping); up again after 2 s. The second drop is a real death.
* 2026-12-13 — Soul's Undying Shell refills only up to its starting size (40% max Health); the design said "restores", no cap was written. Soul's noHeal also
  blocks overheal shields aimed at him.
* 2026-12-13 — Alesk's Solar Aegis bursts when the shield breaks or runs out; if Alesk dies with it up, no burst. The burst uses ability scaling (AP) on its base;
  the absorbed part is added as is.
* 2026-12-13 — Faire's stun grows with the damage she dealt to her CURRENT target in the last 5 s (the hit she just landed counts); the adjacent stun is 60% of
  that same length. Her death cast skips the mana and uses the normal cast rules (needs a target in range).
* 2026-12-13 — Lines (Pyra) and "behind the target" (Bit, Lunis) use one integer hex ray (`Hex.Ray`); cones (Lunis) widen by one hex each side per hex of length.
* 2026-12-13 — Cyla's rockets replace the bullet from attack 19 (16 at 3 stars) on; each rocket picks a random targetable enemy and rolls its own crit.
* 2026-12-13 — Asset owner (user): every uploaded asset (animations, sounds, meshes, images) goes under the user's PERSONAL Roblox account, not a group.
  Known cost: moving the game to a group later means re-uploading every animation (an animation only plays in a game with the same owner).
* 2026-12-13 — R6: the shared VFX set is Luau code (`Client/Combat/Vfx.luau`) using Roblox's built-in `rbxasset://textures/particles/*` textures,
  not .rbxm files: it is text (diffable, reviewable), needs no upload and no owner. A unit gets its own `src/Assets/Vfx/<Spell>.rbxm` only when
  the shared set cannot sell its spell (ART_PIPELINE rule 7).
* 2026-12-13 — R6: spell effects take the caster's FIRST trait colour (`Look.TRAIT_COLOR`), so a cast reads by who threw it. Monsters are neutral.
* 2026-12-13 — R6: player-facing rules texts come word for word from ROSTER_V2.md / ITEMS.md (`convert_data` -> `Generated/Texts`), never written
  again in code; a built entry without its text stops the converter. Numbers that differ between a text and the data are reported to the user, not fixed silently.
* 2026-12-13 — R6: the HUD coach hint (`Shared/Protocol/Coach`) is pure and tested, and reads only the client's own state view (same for every player).
* 2026-12-13 (R7, NEEDS USER CONFIRMATION): Grave's Skeletons have no Armor / MR / attack speed / range in ROSTER_V2: using the Fighter line (35 / 35, 0.75, range 1). Hexa's missiles have no damage type: physical (like his laser).
* 2026-12-13 (R7): Oakheart's throw: the blast is centred on the enemy group ("hurls it onto the largest group"); the thrown unit lands on the free hex nearest that centre.
* 2026-12-13 (R7): Kryx's +20 max Health is for the ROSTER unit from the next fight on (not mid-fight); a star-up keeps every copy's bonus; selling loses it; ghost fights and monsters earn nothing.
* 2026-12-13 (R7): Summons and Thralls keep their side alive but are no survivors for player damage.
* 2026-12-13 (R7 origins / items, NEEDS USER CONFIRMATION — the design gives no number or rule, so Claude chose):
  - Protector (Nature 6): "heals" on a Nature death and "shield on cast" have no amounts: only the +80% attack speed for 3 s is built.
  - Blossom: Armor / MR 25 (Support line), attack speed 0.10; plants are 1-star. Stonebark = Tank 2-cost line, Protector = Fighter 3-cost line.
  - Plants first grow like the C++ (`SyncPlants`): the tank (Stonebark) in the front row, the others in the back row, centre column first.
    Then the player moves them like any unit (board or bench); they take no board slot and are never sold.
  - Vyolith = Tank line x 4-cost (980 HP, 68 AD, 55 / 55, 0.65); its charge hits the straight line through the most enemies, then lands
    behind the farthest one. The Phaisa Queen is melee (range 1). Vyolith's 2 combats count player combats won or lost.
  - Selini Prosperity "takedowns" = the killing blow of a Selini unit. Najmi dust on a loss: 20 + 5 x the loss streak (this loss included).
    Saving a Najmi offer spends the 100 dust too; picking resets the saves.
  - Hexagon module numbers: Overload 8% max Health (true), Blast Shield 20% for 5 s, Nets 3 enemies / 2 s by total damage dealt, E.M.P. -40,
    Overclock +35% / 6 s, Oscillator +25% healing and shielding (from ROSTER_V2); the Invention stands on the side's back-right hex (shown only).
  - Mother's Hands' pull, Blue Whale's dive heal (all at once), Electroblade charges and Gravity Lens's pull follow ITEMS.md as closely as the
    engine allows; see docs/PORTING.md "R7 items".
* 2026-12-13 (R7): Les's mana is refilled by damage taken like everyone's: a walled Les in a long overtime fight casts ~34 times (fuzz limit 40).
* 2026-12-13 (user): plants are placed like units (anywhere on the board, or the bench). The Item Remover is never random: every living
  player gets 1 in each of the first 3 creep rounds, 2 in the 4th, then 1 in every creep round after (`Config.removersPerCreepRound`).
  Random drops pay only gold or champions (Validate refuses item lines there), so every player ends a creep round with the same number of
  items. Seed and Orb have no drop source until the opening encounters (user, later: may vary item counts per game, add extra drops).
* 2026-12-14 — Gods DELETED (user). R8 = work mechanics: contracts replace augments, the hiring round replaces the carousel. Workers = cosmetic avatars. Round structure: 3 opening creeps, then stages of PvP PvP Hiring PvP PvP Creep; contracts at 2-1, then x-2 (longer planning).
* 2026-12-14 — Contracts basic set (user: "just basics for now", rework later): 3 per match, Coal/Ruby/Diamond tier per contract round rolled per game and shared by the lobby, offers per player (like augments), unsigned = first one signed. Values are Claude's placeholders.
* 2026-12-14 — Launch with 6 players (user). The Train: away units ride their train to the other island at combat start; simple, short, client only, R6.5 (user).
* 2026-12-14 — Lum returns (user): 4-cost Omnilium / Bruiser Tank, Guardian's Punch (charge the top damage dealer, punch, knock back 2, stun, self shield). Bruiser 5 members, 8 four-costs (12 copies each). Omnilium has no emblem (unique trait).
* 2026-12-14 — Omnilium = The Protectors of the Core (user lore). (1) TEMPTED: the lone Protector +15% max Health, 6% damage amp, no team bonus. (2) THE OATH: team 6% damage amp + 8% Armor/MR, Les and Lum 6% more; Les's Wall Mode gives Lum a 15% max Health shield (4 s: Claude's choice, the user gave no duration) and 30 Mana.
* 2026-12-14 — Fuzz test: the endless-cast check is a rate now (casts a minute, fights of 20 s or more, max 60), not a total: a tankier Les only made fights longer.
* 2026-12-14 — No docs/design/UNIT_LOOKS.md exists yet (the Lum request mentioned it): nothing to update; Lum has no art slot (placeholder unit).
* 2026-12-14 — Pyra renamed to Syra (user). Same id 105, same kit.
* 2026-12-17 — Platform = UE5 + C++ server (Roblox stopped). Roster goal = Roster v2 + 18 new champions with new kits. Najmi = a win / lose cash-out loop: side chosen every round, cash out after 2 in a row on your side (2 wins / 2 losses), dust resets; prototypes = 3 per side, one version each, max 3 per game. Rewards and numbers OPEN.
