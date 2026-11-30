# Changelog

## Unreleased
- Look and motion matched to Search's own source (MIT): neutral grey active tab instead of accent colour, 12 px medium tab titles, hover and press (scale 0.97) feedback, 14 px rounded pop-ups with a soft shadow, 10 px page card, auto-hide sidebar slides out in 110 ms and back in 90 ms.
- Privacy report page (`wisdom://privacy`): which protections are on, and third-party trackers the engine saw.
- Reduce fingerprinting (on by default): rounded CPU count, tiny canvas read-back noise, rounded timers.
- Peek at Link (context menu): opens a link in a small window with Open as tab.
- Playing now (menu): tabs making sound, with Go to tab and Mute.
- Animations: tab fade, space slide, tab rows that open and close smoothly, find bar and notification bars that slide, popovers that fade in, hover/press feedback, new-tab entrance. Only opacity/transform/revealer motion, nothing runs when idle, and a governor switches page transitions off if frames come late. Honours "Reduce animations" and the system setting.
- Fixed: shared-process mode passed a network session together with a related view (WebKit warning).

## 0.1.1 — 2026-11-29
- Single-file build (`make dist`): launcher with the browser inside; checks GTK 4 / WebKitGTK 6 and installs them with permission (apt, dnf, pacman, zypper).
- Lower glibc requirement; shared web process is now the default memory mode.
- Tests, packaging drafts, project documents.

## 0.1.0 — 2026-11-28
- First release: sidebar tabs, Spaces, split view, pinned tabs, tracker blocking, private tabs, reader mode, Hide Elements, per-site settings,
  bookmarks/history/downloads pages, password offers via the system keyring, editable shortcuts, ~70 settings.
