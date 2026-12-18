# Work mechanics — ideas and decisions (2026-12-14)

W2F = **Work to Fight**. "Work" is the identity of the game: the extra layer that replaces the usual carousel and augments.
This file collects every idea so far. **DECIDED** = the user said so. **IDEA** = proposed, nothing decided: ASK the user before building.

## Decided (user)
* **Gods are deleted.** R8 = work mechanics only.
* **Origins stay** as they are. Origin offers (Hexagon modules, Najmi prototypes) are trait-only picks, separate from contracts.
* **Workers** = our avatars. **Cosmetic only** (chibi style): no stats, no gameplay effect. Three to start, our own
  unique designs (no copied look). You move yours with the cursor (click / tap the ground, it walks there). Emotes later.
  The user picks the three concepts before anything is modelled. Server owns the position (multiplayer rule).
* **Round structure** (not built yet; today's stages are 7 rounds of PvP):
  ```
  Stage 1:   1-1 Creep   1-2 Creep   1-3 Creep                              (start of the game only)
  Stage 2:   2-1 PvP*    2-2 PvP     2-3 Hiring   2-4 PvP   2-5 PvP   2-6 Creep
  Stage 3+:  x-1 PvP     x-2 PvP*    x-3 Hiring   x-4 PvP   x-5 PvP   x-6 Creep
  * = contract pick, longer planning phase
  ```
  Built for 6 players (R9 mobile). The hiring round's timing is NOT tied to the creep rounds.
* **Launch with 6 players** (user, 2026-12-14). Reasons: lobbies fill faster on a new Roblox game, ~20-25 min matches,
  lighter on mobile, 3 fights a round with no ghost. `Config.playerCount` stays a config number (an 8-player mode later is
  just config). With 6: scale `poolCopies` to about 3/4 and retune player damage (200 bot matches, report first).
* **The Train** (user, 2026-12-14): every player's island has a railway (under / along the back edge, not blocking the board
  or bench in the camera view) with their own train always parked on it. When combat starts the AWAY player's units board
  their train, it rides to the other island and parks on the far side; the units step onto their hexes; after the fight it
  goes home. So in a fight you see both trains: the home one on its side, the visitor's on the other. **Keep it simple:**
  "it doesn't have to be a movie, I just want it to be there" -> a short ride that fits the start of combat (~2-3 s), low-poly
  train, no long cinematics; a setting to skip the ride. Client presentation only (fight, log and server unchanged).
  Ghost fights: a translucent ghost train. Creep rounds: TBD (no train, or a freight car). Phase R6.5 (art + animation).
  Possible reuse later: the hiring round's moving line as train cars (IDEA).
* **Contracts replace augments.** Only **3 per game**. Tiers **Coal < Ruby < Diamond**; the tier changes every game.
  Basic economy + combat contracts for now; "we will work on it hard" later.
* **The hiring round replaces the carousel.**

## Contracts — built (basic set, placeholders)
`src/Shared/Match/Contracts.luau`. 2-1, 3-2, 4-2 (on today's 7-round stages), Planning +20 s on those rounds. Each contract
round's tier is rolled from the match seed, the same for the whole lobby; each player gets 3 different contracts of that tier
(never one already signed) and signs one; an unsigned offer = the first one is signed when Planning ends.

| Contract | Kind | Coal / Ruby / Diamond |
|---|---|---|
| Signing Bonus | Economy | 8 / 14 / 22 gold now |
| Steady Wage | Economy | +1 / 2 / 3 gold every round |
| Training Course | Economy | +1 / 2 / 3 XP every round |
| Hazard Gear | Combat | +10 / 20 / 35 Armor & Magic Resist for every unit |
| Health Plan | Combat | +80 / 160 / 280 max Health for every unit |
| Performance Bonus | Combat | +6 / 12 / 20% damage for every unit |

Open: where the HUD shows the contracts you signed (idea: a strip by the trait list). Same three offers for everyone, or
per player (today: per player, like augments)?

## Contracts — rework direction (IDEA, Claude's opinion)
Today they are perks with a contract name. A **real contract** = **terms + deadline + pay + penalty**. Signing one becomes a
bet on your own game plan, which augments never are, and it fits "Work to Fight".
* "Win 3 player fights before 4-1 -> 2 item components. Fail -> lose 6 Health."
* "End 2 rounds above 50 gold -> interest cap +1."
* "Field 3 Nature units by 3-5 -> a Nature emblem."
* Tiers then mean risk, not only bigger numbers: **Coal** = small ask, small pay, no penalty; **Ruby** = medium;
  **Diamond** = hard ask, big pay, a real penalty.
* Could mix: some contracts are jobs (goal + deadline), some are standing terms (a perk with a cost, e.g. "+15% damage,
  but -1 gold every round").
* The HUD shows each open job's progress and deadline (like a quest tracker).

## Hiring round (IDEA)
* Replaces the carousel at x-3. Units on a moving line in the middle, each carrying an item; lowest Health picks first;
  your Worker walks over and grabs one (this is where the cosmetic Worker earns its place on screen).
* A fair source for Seed / Orb (they have no source today), same count for everyone (the item fairness rule).
* Open: what exactly is offered, pick order on ties, what happens if you do not pick.

## Other ideas (IDEA, not asked for yet)
* **Economy names in the work theme** (cheap, gives identity): interest -> "savings", win / loss streak -> "overtime",
  buying XP -> "training", levels -> "promotions".
* **Overtime as a choice**: spend Health for gold, or skip a shop for XP. A real decision but more balance work; after the
  creep rounds at the earliest.
* Rejected by Claude: anything where your Worker must stand somewhere to "work" (busywork on mobile with 6-8 players,
  rewards fast hands, not good thinking).

## When the round structure is built
Stages drop from 7 PvP fights to 4, so games last more stages with today's damage: retune player damage after 200 bot
matches (report the numbers to the user first, never retune their numbers alone). Contract rounds move to 2-1, 3-2, 4-2 of
the new 6-round stages (same `Config.contractRounds`, check `roundsPerStage`).
