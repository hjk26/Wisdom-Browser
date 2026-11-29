# Notes for distribution packagers

- **Build dependencies:** a C++17 compiler, make, pkg-config, python3 (only for `make dist`), `gtk4`, `webkitgtk-6.0` (>= 2.44), `libsecret-1`, `libsoup-3.0`.
- **Runtime dependencies:** the same libraries, plus GStreamer plugins (good) for video. A Secret Service provider (GNOME Keyring or KWallet) is needed for saved passwords.
- **Build:** `make && make check && make install PREFIX=/usr DESTDIR=...`. No network access is used at build time.
- **Do not ship** the `dist/` single-file build in distro packages; it is for people installing by hand.
- **Updates:** Wisdom has no auto-update and no telemetry. Please keep it rebuilt against current WebKitGTK.
- Installed files: `bin/wisdom`, the desktop file, the AppStream metainfo, an SVG icon, a man page.
