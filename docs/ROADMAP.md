> **⚠️ OLD (tagged 2026-12-17).** Roblox was stopped (account banned over splash art). This file is kept for history only and is NOT the current plan. Start at `~/W2F/START_HERE.md`.

# W2F Roadmap (decided 2026-12-12)

The plan from DEMO 2.1 to the full rework: 8 phases, about 40 sessions.
Game logic first, champions and art last. This file is the source of truth for the plan; NEXT.md says what to do right now.

## Working rules (every session)

- One session = one goal = one branch (`git switch -c sN-short-name`). When it's done: run `/handoff`, then the user runs `/clear`.
- Start of session: read `NEXT.md` and `BACKLOG.md` only. Don't read this roadmap or the whole repo; `/handoff` copies what the next session needs into NEXT.md.
- Big changes: plan first (plan mode), wait for the user's OK, then build.
- Commit = it builds with zero warnings and `make test` is green. Claude commits on the session branch then.
- Merge to `main` = the user played or tried it. Sessions don't wait on the playtest to be committed.
- "Design" sessions happen on paper (in the design doc). No code in those sessions.
- Keep command output short: show failures and a summary, not full logs.
- BACKLOG.md holds only open items. When an item is done, delete its line (git history keeps the record). It is not a changelog.
- Small, clear commit messages ("Shop lock: keep shop between rounds"), not "DEMO 2.2".
- Do not start the next phase until the current one is finished and played.

## Decisions already made

- The user designs the game; Claude builds it. The champions and traits the user made himself (Alesk, Baira, ...) are the quality bar.
- Remove the copies of TFT/League mechanics over time (Rift Herald, Baron Nashor, the Hextech-style Hexagon inventions) and replace them with W2F's own ideas, tied to the lore (The Seed, Omnilium).
- Items are buggy now (inventory, combining components, combining on a unit that already holds an item). Fix them before redesigning them.
- Augments don't exist yet. W2F needs a TFT-style augment system with its own identity.
- Mother Nature (the "god" system) gets a real rework. It must NOT become a TFT carousel.
- 25+ champions will be reworked, in batches of 5, after the systems are done.
- Art pipeline (last): lore → splash art (image generator) → A-pose turnaround sheet (front / side / back, neutral pose) → 3D model (image-to-3D tool) → Blender cleanup (bl_kit) → rig → animations.

## Phase 0: Workflow setup
- **S1** Trim CLAUDE.md (~3 KB), move history to `docs/history.md`, create BACKLOG.md + NEXT.md, `/feedback` + `/handoff` commands, a build+test hook, quiet test output. (Details in NEXT.md.)

## Phase 1: Fix item bugs
- **S2** Play and list every item bug (inventory, drag, combine on bench, combine on an equipped unit, sell a unit with items) as BACKLOG lines with repro steps.
- **S3** Write a failing server test for each bug.
- **S4** Fix the server item logic until all item tests pass.
- **S5** Fix the item UI in the UE5 client (aligned slots, drag and drop, tooltips that close).

## Phase 2: New item system
- **S6** Design (on paper): components, recipe grid, emblems, drop rates (compare with TFT).
- **S7** Rewrite `items.json` to the new design, update tests.
- **S8** Item effects in code, a test per item.
- **S9** Placeholder icons + a 3-match playtest of items.

## Phase 3: Augments
- **S10** Design the rules (on paper): which rounds, how many choices, rerolls, tiers with W2F names. Keep augments and gods clearly different.
- **S11** Write the first 20-30 augments (on paper): name + exact effect.
- **S12** Augment engine on the server: offer, pick, store, hooks (round start, combat start, on kill, ...). Tests.
- **S13** Implement the augment list (split in two sessions if long), a test each.
- **S14** Augment pick screen + showing chosen augments (client).
- **S15** Playtest 5 matches, cut or fix bad augments.

## Phase 4: God system rework
- **S16** Design (on paper): the core idea (path you commit to / rival gods / gods that offer bets / the user's own idea), every god's offer, cost and timing.
- **S17** Server: replace or extend `MotherNature.cpp`, with tests.
- **S18** Client: the god screen and how its effect shows in a match.
- **S19** Playtest gods + augments together (5 matches).

## Phase 5: Combat logic and ability animations
- **S20** Combat bug and speed pass with simulated matches.
- **S21** Ability event timeline on the server (cast start, projectile, hit, end + timings).
- **S22** Ability playback system in the client with placeholder effects. Rule: the server decides when damage lands; the client only plays animations to match the server's timings. Animation length must never change combat results (determinism).
- **S23** Base hero animation sets (idle, walk, attack, cast, death), Mixamo for now.

## Checkpoint
- **S24** 10 full matches (friends too if possible). Is it fun? If not, fix the systems before any champion or art work.

## Phase 6: Champions and traits rework
- **S25** The user writes the lore and each champion's story.
- **S26** New trait list (on paper): keep / change / new; remove the TFT copies.
- **S27-S31** Champion batches, 5 per session: design on paper, then `champions.json` / `traits.json` + tests.
- **S32** Full balance pass (balance + ladder tools), then 5 matches.

## Phase 7: Art
- **S33** Art style guide + one prompt template for all splash arts.
- **S34-S35** Splash arts from the lore, in batches, plus an A-pose turnaround sheet (front / side / back) for each champion. Splash arts are for the look; turnarounds are what the 3D tool uses.
- **S36-S37** 3D models from the turnaround sheets, then Blender cleanup.
- **S38** Rigging + per-hero ability animations synced to the S21 events.
- **S39** Final item, augment and god icons / UI art.
- **S40** Final playtest with all art.
