# Roadmap

## Now (0.x): make it solid
- Run on real desktops (GNOME, KDE, XFCE; Wayland and X11) and fix what breaks.
- Real-world memory measurements with heavy sites; tune sleeping tabs.
- Translations (gettext) and accessibility pass (screen reader labels, keyboard-only use).
- Packages: Flatpak (Flathub), AUR, .deb, .rpm.

## Next: features
- **Extensions.** Planned design: a small WebExtensions subset (content scripts, `storage`, `tabs`, `webRequest`-free blocking via declarative rules).
  WebKitGTK has no extension API, so this is a large piece of work.
- Sync that is end-to-end encrypted and self-hostable (opt-in).
- Sized pop-up windows, picture-in-picture, translation (local).

## Becoming a distro default
Distributions choose a default browser based on trust and upkeep, not features. Realistic requirements:
1. **Security updates.** Wisdom relies on the distro's WebKitGTK; document and test the minimum supported version, and release quickly when WebKitGTK fixes land.
2. **Stability.** Reach 1.0 with a long bug-free period, crash reporting that stays local, and an automated test suite (UI tests under Xvfb).
3. **Packaging.** Clean `make install`, AppStream metadata, man page, no network at build time, reproducible builds, signed releases.
4. **Maintainers.** More than one active maintainer, a code of conduct, a security contact, a clear release process.
5. **Quality bar.** Accessibility, internationalisation, Wayland-native, HiDPI, printing, media codecs, and web compatibility (WebKit's strengths and gaps documented honestly).
6. **Track record.** Distros adopt software that others already use. First goal: being packaged in Debian, Fedora and Arch repositories and on Flathub.
