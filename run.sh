#!/usr/bin/env bash
# Starts Wisdom. If it fails, it saves a report you can paste to Claude.
HERE="$(cd "$(dirname "$0")" && pwd)"
export LD_LIBRARY_PATH="$HERE/engine/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
export GST_DEBUG="${GST_DEBUG:-1}"   # media errors only, so a failing video says why in last-run.log
LOG="$HERE/last-run.log"
"$HERE/wisdom-qt" "$@" 2>&1 | tee "$LOG"
RC=${PIPESTATUS[0]}
if [ "$RC" -ne 0 ]; then
  {
    echo "=== exit code $RC ==="
    echo "=== missing libraries ==="
    ldd "$HERE/wisdom-qt" 2>&1 | grep "not found"
    ldd "$HERE"/engine/lib/libWPEWebKit* 2>&1 | grep "not found"
    echo "=== system ==="; uname -srm; lsb_release -ds 2>/dev/null
  } >> "$LOG"
  echo
  echo "Wisdom did not start properly. Please send me the file: $LOG"
fi
exit "$RC"
