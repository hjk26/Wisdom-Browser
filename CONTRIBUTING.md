# Contributing to Wisdom

Thanks for helping. Wisdom is small on purpose: a GTK 4 + WebKitGTK browser in about 5,000 lines of C++17.

## Build and test
    sudo apt install g++ make pkg-config python3 libgtk-4-dev libwebkitgtk-6.0-dev libsecret-1-dev libsoup-3.0-dev
    make            # builds ./wisdom
    make check      # unit tests (no display needed)
    make dist       # one-file build in dist/

Run against a throw-away profile: `wisdom --profile dev`.

## Ground rules
1. **Privacy first.** No network requests the user did not ask for. No analytics, update pings, remote fonts or favicons fetched by Wisdom itself.
2. **Small and light.** New dependencies need a strong reason. Prefer a few lines of code over a library. Watch memory and binary size.
3. **Internal pages are a security boundary.** `wisdom://` pages run with a per-launch token and a strict CSP; nothing from a web page may reach them. Read `src/api.cpp` before changing it.
4. **Never store passwords outside the system keyring.**
5. Keep the code warning-free (`-Wall -Wextra`).

## Pull requests
- One change per PR, with a short description of what and why. Add a test in `tests/` when the code can be tested without a display.
- Run `make check` and start the browser once before opening the PR.
- By contributing you agree your work is released under the MIT licence.

## Good first issues
Translations, packaging for your distro (`packaging/`), blocklist improvements, accessibility fixes, and bug reports with the steps to reproduce.
