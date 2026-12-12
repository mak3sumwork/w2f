# BACKLOG
Open items only, most important first. When an item is done, delete its line (git history keeps the record). Tags: [bug] [feature] [design] [art].

1. [bug] Items: inventory slots (misaligned/inconsistent, items past the 10th), combining components, combining onto a unit that already holds an item. Repro steps in Session 2.
2. [feature] Augment system does not exist yet (TFT-style, own identity).
3. [design] Mother Nature / god system rework. Must NOT be a TFT carousel.
4. [bug] UE client self-test with Retina on: "typing a line + Enter sends it" (chat box not on screen), "lobby shows the party: two seats, LEAVE PARTY", "LEAVE PARTY ends it" fail (likely clipped at 1600x900 px, or a small-window layout bug). `scripts/client_selftest.sh`.
5. [bug] Pop-ups/tooltips that stick: update 2.1 fixed it by design, the user must check with a real mouse (FEEDBACK_V11 #1).
6. [bug] Fight plates de-overlap never seen in a combat screenshot (update 2.1 #11).
7. [art] Sounds: 61 CC0 effects replaced in 2.1, only measured, not listened to (FEEDBACK_V11 #3).
8. [design] Selini still wins ~60% (3 units) / ~77% (5) in bot games; next balance pass.
9. [feature] Mac app (`~/Desktop/W2F_App/W2F.app`) not rebuilt since DEMO 2.0 (gone after the Mac format); repackage when needed.
10. [art] Splash arts: user wants drawn illustrations, not model renders (FEEDBACK_V11 #6). Parked until Phase 7.
11. [design] Display-confirm and Retina window-size migration untested in the packaged full-screen app.
