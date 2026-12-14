#!/usr/bin/env bash
# Swap in a newly built engine.   ./update-engine.sh ~/Downloads/wisdom-engine.zip     (the GitHub artifact)
#                            or   ./update-engine.sh ~/Downloads/wisdom-engine-2.54.3-x86_64.tar.zst
set -e
HERE="$(cd "$(dirname "$0")" && pwd)"; SRC="$1"
[ -f "$SRC" ] || { echo "Usage: $0 <wisdom-engine.zip or .tar.zst>"; exit 1; }
TMP="$(mktemp -d)"; trap 'rm -rf "$TMP"' EXIT
case "$SRC" in
  *.zip) unzip -q "$SRC" -d "$TMP/z"; ARCH="$(find "$TMP/z" -name '*.tar.zst' | head -1)";;
  *.tar.zst) ARCH="$SRC";;
  *) echo "Expected a .zip or .tar.zst"; exit 1;;
esac
[ -n "$ARCH" ] || { echo "No engine archive found inside"; exit 1; }
mkdir "$TMP/engine"; zstd -dc "$ARCH" | tar -x -C "$TMP/engine"
[ -d "$TMP/engine/lib" ] || { echo "That doesn't look like an engine build"; exit 1; }
rm -rf "$HERE/engine.old"; mv "$HERE/engine" "$HERE/engine.old"; mv "$TMP/engine" "$HERE/engine"
echo "Engine updated. The old one is kept in $HERE/engine.old (delete it when happy)."
echo "If this is the first engine built with the /opt/wisdom/engine path, run ./install.sh once more to refresh the links."
