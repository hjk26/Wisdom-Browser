# Security policy

A browser is a high-value target, so please report problems privately.

**Report:** use GitHub's private "Report a vulnerability" button (Security tab) on this repository. Please do not open public issues for security bugs.
We aim to reply within 7 days.

**Supported versions:** only the latest release.

**Important:** Wisdom uses the WebKitGTK that your distribution installs. Most security bugs in web pages are fixed by WebKitGTK updates,
not by Wisdom. Keep your system updated. Wisdom does not update itself.

**In scope:** the `wisdom://` pages and API token handling, the content-blocker rules, password handling, the launcher/installer, private tabs leaking to disk.
**Out of scope:** bugs inside WebKit itself (report to https://webkit.org/reporting-bugs/).
