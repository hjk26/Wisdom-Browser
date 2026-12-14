#!/usr/bin/env bash
# Wisdom installer: run once.  ./install.sh
set -e
HERE="$(cd "$(dirname "$0")" && pwd)"
SUDO=""; [ "$(id -u)" != 0 ] && SUDO="sudo"

if [ -z "$SKIP_APT" ]; then
  echo "==> Installing the system libraries Wisdom needs (asks for your password)"
  PK="libqt6quick6 libqt6qml6 libqt6gui6 qml6-module-qtquick qml6-module-qtquick-window qml6-module-qtqml-workerscript
  libsoup-3.0-0 libgstreamer1.0-0 libgstreamer-plugins-base1.0-0 libgstreamer-gl1.0-0 gstreamer1.0-plugins-base gstreamer1.0-plugins-good gstreamer1.0-plugins-bad gstreamer1.0-plugins-ugly gstreamer1.0-libav
  libavif16 libjxl0.7 libwebp7 libwebpdemux2 libwebpmux3 libharfbuzz-icu0 libxslt1.1 libgudev-1.0-0 libseccomp2 libepoxy0 libwayland-egl1 libwayland-cursor0
  libxkbcommon0 libgbm1 libegl1 libgl1 libopengl0 libsqlite3-0 libssl3t64 libgnutls30t64 libhwy1t64 libyuv0 libdav1d7 libaom3 libb2-1 libunwind8 libdw1t64
  bubblewrap xdg-dbus-proxy zstd unzip fonts-inter fonts-dejavu-core"
  $SUDO apt-get update -qq || true
  AV=""; for p in $PK; do apt-cache show "$p" >/dev/null 2>&1 && AV="$AV $p"; done
  $SUDO apt-get install -y --no-install-recommends $AV
fi

echo "==> Linking the engine to the browser"
# The engine was built with a fixed internal path; this link makes it find itself.
# (old engine builds use the first path, newer ones use /opt/wisdom/engine; both links are harmless)
for LINK in /home/runner/work/Wisdom-Browser/Wisdom-Browser/engine/work/prefix /opt/wisdom/engine; do
  $SUDO mkdir -p "$(dirname "$LINK")"
  $SUDO ln -sfn "$HERE/engine" "$LINK"
done

mkdir -p "$HOME/.local/share/applications"
cat > "$HOME/.local/share/applications/wisdom.desktop" <<D
[Desktop Entry]
Type=Application
Name=Wisdom
Exec=$HERE/run.sh
Terminal=false
Categories=Network;WebBrowser;
D
echo
echo "Done. Start Wisdom with:  $HERE/run.sh   (or find 'Wisdom' in your app menu)"
