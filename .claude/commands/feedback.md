---
description: Turn the user's raw feedback into small backlog items
---

The user's raw feedback (often messy, mixed Turkish/English, many things in one paragraph):

$ARGUMENTS

Do this:
1. Split it into separate, small items. One item = one thing that can be done and tested in one session.
2. Write each item as one line: what is wrong or wanted + where (screen, system or file if known). Add short repro steps for bugs.
3. Mark each item: [bug], [feature], [design] (needs a decision on paper first) or [art].
4. Show the list and ask the user to confirm or reorder it. Do not change any code.
5. Before adding, check BACKLOG.md for duplicates and merge them. After the user confirms, add the items to `BACKLOG.md` in the agreed order and save the raw text as the next `feedback/FEEDBACK_Vn.md`.
