> **Read `~/W2F/START_HERE.md` first, then `~/W2F/TODO.md` (its top section = the current job).**

# CLAUDE.md — W2F

W2F = headless, deterministic, integer-only C++17 authoritative server for an auto battler; Unreal Engine 5 is only a "dumb viewer".
Repo `github.com/mak3sumwork/w2f`, work branch `codex-2026-12-16`. **Design source: `docs/design/*`** (ROSTER_V2, ITEMS, WORK_MECHANICS, DECISIONS, ...).

**Plan, current job, bugs: `~/W2F/TODO.md`.** Full command table and "Locked Engine Mechanics": `docs/history.md`. Old docs (GDD, roadmap, updates, feedback): `docs/archive/` (history only).

## Commands (run from `server/`)
* `make test-quiet` — engine + network tests in parallel, only warnings/failures + one summary line (full log: `build/test.log`). Use this.
* `make test` — same, full output (~90 s). `make test-engine` / `make test-net` — one half. `make check-isolation` — engine has no networking.
* `make server` → `./build/w2f_server --bots 7 [--fast]`, then open `client/index.html`. `make test-v2` = the v2 engine vs the Luau engine (parity).
* CMake (CI, Windows): `cmake -S . -B build && cmake --build build && ctest --test-dir build`. More commands: `docs/history.md`.

## Layout
`server/src` + `include/w2f` = engine (no networking) · `server/net` = sockets, WebSocket, lobby, protocol · `server/tools` = server, balance sim, sample fights, data port ·
`server/tests` = CHECK-macro runner, v2 parity fixture, frozen pre-v2 data · `server/data` = production JSON · `client/index.html` = browser test client ·
UE5 client project: `~/W2F/work2fightgame/work2fightgame`.

## Architecture rules
* Engine has no networking, no sockets, no Unreal types. The server is authoritative; clients only replay the combat event log.
* Deterministic: integers only, own xoshiro `Rng`, no unordered iteration, total-order sorts. Same seed + inputs = same state hash on every OS.
* Data-driven: champions, traits, items, PvE are JSON + generic primitives. Never `if (champion == X)` or per-champion C++.
* No exceptions, no RTTI (UE-compatible). Errors are return values. No `new`/`delete`; `unique_ptr` owns.
* Every rejected action changes nothing; every accepted one emits an event. Validate at the boundary.
* MSVC: never range-`for` over a member of a temporary; copy to a named local first.
* **Zero warnings** (`-Wall -Wextra -Wpedantic -Wshadow -Wconversion`, ASan+UBSan). A change is done only when the tests are green. Add a test for every rule.
* New locked mechanic/convention: add 1-2 lines to "Locked Engine Mechanics" in `docs/history.md` in the same change.

## Working rules
* Start: read `~/W2F/START_HERE.md` + `~/W2F/TODO.md`. Work on the branch TODO names.
* Big change: plan first, wait for the user's OK. "Design" sessions: paper only, no code.
* Keep output short: failures + a summary. Tick done items in `~/W2F/TODO.md` with date + commit.
* Commit on the session branch when build + tests are green; the user merges to `main` after playing. Never push unless asked.
* Commit messages: short and descriptive ("Shop lock: keep shop between rounds"). End with the Co-Authored-By line for the current session's model.
* End of session: `/handoff` (rewrites TODO's "Next session" section). Raw feedback: `/feedback`.
