---
description: Write NEXT.md so the next session can start fresh after /clear
---

The current session is ending. Rewrite `NEXT.md` so a brand-new session can continue without this conversation:

1. **Done this session:** 2-5 short lines, plus the commit hash if there is one.
2. **Not finished / known problems:** exact details (file, function, failing test), or "none".
3. **Next session:** look up the next session in `docs/ROADMAP.md` (or take the unfinished task) and copy its goal, tasks, rules and "done when" into NEXT.md, so the next session never needs to open the roadmap.
4. **Files that matter next:** only the few paths needed to start.

Keep NEXT.md under about 60 lines. In `BACKLOG.md`, delete the lines of finished items and add new ones found. Do not tell the next session to read the roadmap. Then tell the user: "Ready. Run /clear and start the next session with: Read NEXT.md."
