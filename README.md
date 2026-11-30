# Wisdom

> A fast, private, memory-light web browser for Linux (GTK 4 + WebKitGTK 6). MIT licensed. Early software: please test and report.

![Wisdom new tab](docs/screenshots/newtab.png)

A fast, private, memory-light web browser for Linux, inspired by *Search* for macOS (Office Commun, MIT).
Independent C++17 rewrite on GTK 4 + WebKitGTK 6. The program itself is about 0.5 MB; it uses the WebKitGTK
that your distribution already ships, so it runs on any distro that has WebKitGTK 6.0.

## Single-file version (for sharing)
`make dist` produces `dist/wisdom-x86_64`: one file of about 0.5 MB that contains the browser and a launcher.
Give people just that file: `chmod +x wisdom-x86_64 && ./wisdom-x86_64`. On start it checks for GTK 4 and WebKitGTK 6;
if missing, it detects apt/dnf/pacman/zypper, shows the download and disk size, asks permission and installs through the
system password prompt (pkexec, or sudo in a terminal). It never sees the password. If the system has no `zenity`/`kdialog`,
it asks in a terminal instead. `./wisdom-x86_64 --install` adds it to the applications menu for the current user
(copies itself to ~/.local/bin). The file is built for x86_64; build on an ARM machine for ARM.

## Build and install

    # Debian / Ubuntu (24.04+)
    sudo apt install g++ make pkg-config libgtk-4-dev libwebkitgtk-6.0-dev libsecret-1-dev libsoup-3.0-dev
    # Fedora
    sudo dnf install gcc-c++ make pkgconf gtk4-devel webkitgtk6.0-devel libsecret-devel libsoup3-devel
    # Arch
    sudo pacman -S base-devel gtk4 webkitgtk-6.0 libsecret libsoup3

    make
    sudo make install        # PREFIX=/usr/local by default;  or just run ./wisdom

Run: `wisdom [URL...]`, `wisdom --private`, `wisdom --profile work` (separate data), `wisdom --version`.
For saved passwords, run a keyring (GNOME Keyring or KWallet).

## What is in it
- Tabs in a sidebar (left, right, top, auto-hide, icons-only), pinned tabs, colour-coded Spaces, drag to reorder/pin, split view, tab switcher (Ctrl+K), reopen closed tab.
- Address bar with inline completion, suggestions from tabs/bookmarks/history, site shortcuts (`yt cats`), optional engine suggestions.
- New-tab page (clock, colour/gradient/picture), bookmarks + bar, history, downloads, find in page, reader mode, zoom, print, save page, screenshot.
- Peek at a link in a small window, Playing-now list, Hide Elements picker, per-site CSS / dark mode / zoom / permissions, floating video window.
- Themes, accent colour, interface scale, editable keyboard shortcuts, ~70 searchable settings.
- Privacy: privacy report page (Menu > Privacy report), fingerprint reduction, built-in tracker/ad blocker (content rules, per-site off switch), cookie-banner hiding, tracking-parameter stripping, Global Privacy Control, third-party cookie blocking, HTTPS-first with fallback, optional proxy, private tabs (separate, in-memory), clear-on-exit, no telemetry, no update checks, passwords only in the system keyring and never auto-filled.
- Memory: lazy session restore, sleeping idle tabs, optional auto-close of old tabs, shared web process by default.

## Not included (yet)
- Extensions (planned for a later version), developer tools, Apple-only features (iCloud sync, Handoff, Touch ID, AppleScript).
- Pop-ups open as tabs, not small windows. The floating video cannot be forced always-on-top on Wayland; use your window manager's menu.

## Honest notes
- Tested here only under a virtual display (software rendering). Please report problems on real desktops.
- Memory with 25 small tabs measured about 250 MB in total (shared process) versus about 740 MB with one process per tab; heavy sites cost more. Switch in Settings > Memory.
- Sharing one web process trades some isolation for memory; choose "Balanced" if you prefer isolation.

## Project
- [Contributing](CONTRIBUTING.md) · [Roadmap](docs/ROADMAP.md) · [Packaging notes](docs/PACKAGING.md) · [Security](SECURITY.md) · [Changelog](CHANGELOG.md) · [Notices](NOTICE.md)
- Licence: MIT.
