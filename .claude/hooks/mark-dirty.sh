#!/bin/bash
# PostToolUse (Edit|Write|MultiEdit): remember that a file under server/ changed. Costs nothing.
f=$(python3 -c 'import sys,json; print(json.load(sys.stdin).get("tool_input",{}).get("file_path",""))' 2>/dev/null)
case "$f" in */W2F/work2fight/server/*) touch "$CLAUDE_PROJECT_DIR/.claude/.server-dirty";; esac
exit 0
