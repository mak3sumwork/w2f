# BACKLOG
Open items only, most important first. When an item is done, delete its line (git history keeps the record). Tags: [bug] [feature] [design] [art].

1. [design] Items UI like TFT's new item UI (user reference image): a vertical column of item icons on the LEFT of the screen, next to the traits list, with a stack count badge on stacked items. Remove the current item bag that floods the arena. The column grows (extra rows/columns) when it runs out of space, so no item is ever hidden or past the last slot. Items can be merged (component + component) directly in this UI. Build in S5.
2. [bug] Cannot merge components onto a unit (user saw this in play). Server `PlaceItem` does auto-combine with a held partner, so the fault is probably UE-client drag/drop or the server refusing mid-combat. Repro steps to be confirmed in S2.
3. [bug] Moving items around is very buggy. Code-reading suspects (UE `W2FArena.cpp`, not yet reproduced): (a) bag slot order/swaps are client-only (`SlotItems`) and `SyncItemSlots` rebuilds them on every server state, so a swap can be undone or items jump; (b) a click without movement turns the drag into a "carry" (`bItemCarry`) that needs a second click, and `bSwallowRelease` can eat that release; (c) the drop target is picked by unit body capsule, then falls back to the hex/bench slot under the cursor, so a drop near two units can hit the wrong one; (d) the board is locked in combat (`UnitInCombat`), so drops on fighters fail with only a log line; (e) unit -> bag: only the inspector's unequip button exists, no drag.
4. [feature] Combine two components in the item UI (server already has the `combine_items` command, bag-only; UE client bag code is in `work2fightgame/.../W2FArena.cpp` ~L2397-2435, 3462+).
5. [feature] Augment system does not exist yet (TFT-style, own identity).
6. [design] Mother Nature / god system rework. Must NOT be a TFT carousel.
7. [bug] UE client self-test with Retina on: "typing a line + Enter sends it" (chat box not on screen), "lobby shows the party: two seats, LEAVE PARTY", "LEAVE PARTY ends it" fail (likely clipped at 1600x900 px, or a small-window layout bug). `scripts/client_selftest.sh`.
8. [bug] Pop-ups/tooltips that stick: update 2.1 fixed it by design, the user must check with a real mouse (FEEDBACK_V11 #1).
9. [bug] Fight plates de-overlap never seen in a combat screenshot (update 2.1 #11).
10. [art] Sounds: 61 CC0 effects replaced in 2.1, only measured, not listened to (FEEDBACK_V11 #3).
11. [design] Selini still wins ~60% (3 units) / ~77% (5) in bot games; next balance pass.
12. [feature] Mac app (`~/Desktop/W2F_App/W2F.app`) not rebuilt since DEMO 2.0 (gone after the Mac format); repackage when needed.
13. [art] Splash arts: user wants drawn illustrations, not model renders (FEEDBACK_V11 #6). Parked until Phase 7.
14. [design] Display-confirm and Retina window-size migration untested in the packaged full-screen app.
