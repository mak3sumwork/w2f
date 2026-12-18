> **⚠️ OLD (tagged 2026-12-17).** Roblox was stopped (account banned over splash art). This file is kept for history only and is NOT the current plan. Start at `~/W2F/START_HERE.md`.

# NEXT: Session 2 — Find and list every item bug

Do only this session. Start from `main` (S1 is merged): `git switch -c s2-item-bug-list`. No code changes in this session.
Rules: plan first, wait for OK. Keep output short. `BACKLOG.md` = open items only. Commit only when `make test-quiet` (from `server/`) is green.

## Done last session (S1, branch `s1-workflow-setup`)
- CLAUDE.md trimmed to ~3 KB; the rest moved unchanged to `docs/history.md`. `BACKLOG.md` created (11 items). `/feedback` and `/handoff` updated.
- `make test-quiet` (parallel, ~58 s, warnings count as failure, full log `server/build/test.log`).
- Hooks in `.claude/settings.json`: edits under `server/` mark a dirty flag; when Claude finishes a turn `make test-quiet` runs once (blocks the stop once on failure).
- Tests green: engine 6931, net 2191 checks. Commit hash: see `git log -1` on the branch.

## Not finished / known problems
- None in S1. The hook has not yet fired in a live session (tested by hand only): if it misbehaves, check `.claude/hooks/*.sh`.

## Goal (S2)
Play and list every item bug (inventory, drag, combine on bench, combine on an equipped unit, sell a unit with items) as BACKLOG lines with repro steps.

## Tasks
1. Read the item code and tests only enough to know the rules (`server/src` items / inventory, `server/data/items.json`, the item part of `client/index.html`).
2. Ask the user to play (browser client `./build/w2f_server --bots 7 --fast` + `client/index.html`, or the UE client) and send what they see via `/feedback`; add what the code reading finds too.
3. Each bug = one BACKLOG line with exact repro steps, tagged [bug], replacing backlog item 1 ("Items: ...").

## Done when
- Every item bug is a BACKLOG line with repro steps, ordered by importance, confirmed by the user. Then `/handoff` (next: S3, a failing server test per bug).

## Files that matter
`BACKLOG.md`, `server/src/` (items/inventory), `server/data/items.json`, `server/tests/tests.cpp` (item tests), `client/index.html`.
