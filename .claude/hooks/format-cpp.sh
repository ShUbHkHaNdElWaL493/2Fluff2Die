#!/usr/bin/env bash
# PostToolUse hook: clang-format the edited C/C++ file using the nearest .clang-format.
# Silent no-op if clang-format is missing.
f=$(python3 -c 'import json,sys
try: print(json.load(sys.stdin).get("tool_input",{}).get("file_path",""))
except Exception: pass' 2>/dev/null)
case "$f" in *.c|*.cc|*.cpp|*.cxx|*.h|*.hh|*.hpp|*.hxx) ;; *) exit 0 ;; esac
case "$f" in */build/*|*/install/*|*/_deps/*) exit 0 ;; esac
[ -f "$f" ] || exit 0
command -v clang-format >/dev/null 2>&1 || exit 0
clang-format -i --style=file --fallback-style=Google "$f" >/dev/null 2>&1
exit 0
