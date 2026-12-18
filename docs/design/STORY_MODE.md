# Story mode — design doc (the user fills this in)

Claude Code: the **systems** below are decided. Everything marked **USER** is the user's to write. If a field is empty when you need it,
ask; don't make up lore, characters or chapter plots. Placeholder text in data must say `TODO(story)` so it can be found.

## What story mode is (decided)
* Single player, the same auto-battler rules, but against **hand-built enemy boards** instead of 7 opponents.
* Chapters → missions → fights. Between fights: short dialogue (portrait + name + text), then planning, then the fight.
* It teaches the game: chapter 1 is the tutorial (buying, placing, star-ups, traits, items) one idea per mission.
* Rewards: story progress, cosmetics, lore entries. **Nothing that makes you stronger in PvP.**

## Mission format (decided, data in `src/Shared/Story/Data/`)
```lua
{
  id = "c1m3",
  chapter = 1,
  title = "TODO(story)",
  intro = { { speaker = "Alesk", text = "TODO(story)" } },     -- dialogue lines before the mission
  start = { gold = 10, level = 3, units = { {champion = 9001, star = 1} }, items = {} },
  shop = "normal" | "fixed" | "closed",                         -- fixed = a scripted shop list per round
  fixedShop = { {9002, 9005, ...}, ... },                       -- only when shop = "fixed"
  rounds = {                                                    -- fought in order; lose too many = mission failed
    { enemy = { {champion = 10001, star = 1, x = 3, y = 1, items = {}} }, after = { {speaker = ..., text = ...} } },
  },
  lives = 3,                                                    -- fights you may lose
  rules = { bannedTraits = {}, onlyTraits = nil, maxBoard = nil }, -- optional modifiers
  stars = { "win", "win_without_losing", "win_with_max_level_5" }, -- 3 optional goals
  rewards = { "lore:c1m3", "cosmetic:arena_helios" },
}
```
Enemy boards and bosses are data. A boss with a special ability = a monster unit with an ability built from the normal effect primitives
(no boss-specific code).

## USER: fill these in
* **The world and conflict** (from GDD section 1 — summarize the version you want the story to tell):
* **Main character / who the player is:**
* **Chapter list** (name + one sentence each, 3–6 chapters):
* **Chapter 1 missions** (5–8; for each: what it teaches, who you fight, one story beat):
* **Who speaks** (which champions appear in dialogue, their voice in one line each — Alesk, Baira, …):
* **Bosses** (name, what makes the fight special):
* **Rewards you want to give** (cosmetics, lore pages, unlocks):

## Open questions
* Can a player use units in story mode they haven't "unlocked"? (Default: yes, all MVP champions available; story unlocks are cosmetic.)
* Co-op story (2 players vs a boss) — later, only after solo works.
