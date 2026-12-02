#!/usr/bin/env bash
# Builds a stripped WPE WebKit ("Wisdom engine") from the official tarball.
# Usage: engine/build-engine.sh [version]   (default 2.54.3)
# Output: engine/out/wisdom-engine-<ver>-x86_64.tar.zst + SIZE-REPORT.txt
set -euo pipefail
VER="${1:-2.54.3}"
ROOT="$(cd "$(dirname "$0")" && pwd)"
W="$ROOT/work"; OUT="$ROOT/out"; PFX="$W/prefix"
mkdir -p "$W" "$OUT"; cd "$W"
# Use Ubuntu's own CMake, not the runner's preinstalled one (newer CMake rejects header-only targets WebKit declares).
export PATH=/usr/bin:$PATH; hash -r; cmake --version | head -1
[ -f "wpewebkit-$VER.tar.xz" ] || curl -fLO "https://wpewebkit.org/releases/wpewebkit-$VER.tar.xz"
[ -d "wpewebkit-$VER" ] || tar xf "wpewebkit-$VER.tar.xz"
# Optional privacy/size patches live in engine/patches/*.patch
for p in "$ROOT"/patches/*.patch; do [ -e "$p" ] && patch -d "wpewebkit-$VER" -p1 < "$p"; done
cmake -S "wpewebkit-$VER" -B build -G Ninja \
  -DPORT=WPE -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX="$PFX" \
  -DCMAKE_C_FLAGS_RELEASE="-O2 -g0 -DNDEBUG" -DCMAKE_CXX_FLAGS_RELEASE="-O2 -g0 -DNDEBUG" \
  -DENABLE_WPE_PLATFORM=ON -DENABLE_WPE_PLATFORM_HEADLESS=ON -DENABLE_WPE_PLATFORM_DRM=OFF -DENABLE_WPE_PLATFORM_WAYLAND=OFF \
  -DENABLE_WPE_LEGACY_API=OFF -DENABLE_WPE_QT_API="${WPE_QT:-OFF}" \
  -DUSE_LIBHYPHEN=OFF -DUSE_SYSPROF_CAPTURE=OFF -DENABLE_SPELLCHECK=OFF -DUSE_ATK=OFF -DENABLE_PDFJS=OFF \
  -DENABLE_WEBGL=OFF -DENABLE_WEB_AUDIO=OFF -DENABLE_WEB_RTC=OFF -DENABLE_MEDIA_STREAM=OFF \
  -DENABLE_ENCRYPTED_MEDIA=OFF -DENABLE_SPEECH_SYNTHESIS=OFF -DENABLE_GAMEPAD=OFF \
  -DENABLE_INTROSPECTION=OFF -DENABLE_DOCUMENTATION=OFF -DENABLE_MINIBROWSER=OFF \
  -DENABLE_API_TESTS=OFF -DENABLE_JOURNALD_LOG=OFF -DUSE_SYSTEMD=OFF \
  -DUSE_LIBBACKTRACE=OFF -DENABLE_BUBBLEWRAP_SANDBOX=ON
# WebKit's header-copy steps occasionally race the first compile pass; a second pass finishes the job.
ninja -C build -k 0 -j"${JOBS:-$(nproc)}" || ninja -C build -j"${JOBS:-$(nproc)}"
ninja -C build install
find "$PFX" -type f \( -name '*.so*' -o -perm -u+x \) -exec strip --strip-unneeded {} + 2>/dev/null || true
{ echo "Wisdom engine $VER"; echo; du -sh "$PFX"; echo; find "$PFX" -name '*.so*' -type f -printf '%s %p\n' | sort -rn | head -15 | awk '{printf "%.1f MB  %s\n",$1/1048576,$2}'; } > "$OUT/SIZE-REPORT.txt"
tar -C "$PFX" -cf - . | zstd -19 -T0 -o "$OUT/wisdom-engine-$VER-x86_64.tar.zst"
cat "$OUT/SIZE-REPORT.txt"; ls -lh "$OUT"
