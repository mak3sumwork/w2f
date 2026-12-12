#!/bin/bash
# Stop: if server/ changed this turn, run `make test-quiet` once. Output is short (<= ~25 lines). Failures are fed back to Claude (exit 2).
cd "$CLAUDE_PROJECT_DIR" || exit 0
dirty=.claude/.server-dirty
[ -f "$dirty" ] || exit 0
active=$(python3 -c 'import sys,json; print(json.load(sys.stdin).get("stop_hook_active",False))' 2>/dev/null)
out=$(cd server && make test-quiet 2>&1 | head -25)
if echo "$out" | grep -q '^TESTS OK'; then rm -f "$dirty"; echo "$out" >&2; exit 0; fi
# failed: keep the marker so the next turn tests again; block the stop once so Claude can fix it (never loop)
echo "$out" >&2
[ "$active" = "True" ] && exit 0
exit 2
