WISDOM
======
Install (once):   ./install.sh        (asks for your password once)
Start:            ./run.sh            (or "Wisdom" in your app menu)

SHORTCUTS
  Ctrl+T new tab            Ctrl+W close tab          Ctrl+Shift+T reopen closed tab
  Ctrl+Shift+N private tab  Ctrl+Tab / Ctrl+Shift+Tab next / previous tab
  Ctrl+1..8 jump to tab     Ctrl+9 last tab           Ctrl+L address bar / Ctrl+K launcher
  Ctrl+R / F5 reload        Alt+Left / Alt+Right back / forward
  Ctrl+F find in page       Ctrl+D bookmark           Ctrl+Shift+R reader mode
  Ctrl+H history          Ctrl+J downloads          Ctrl+Shift+P passwords    Ctrl+, settings        Ctrl+Q quit
  Right-click a page or a tab in the sidebar for more.

GOOD TO KNOW
  - Tabs you haven't used for 15 minutes sleep (dimmed) to save RAM; click to wake.
      Turn it off in Settings (Ctrl+,).
  - Passwords are stored encrypted with your master password. It cannot be recovered if forgotten.
  - Downloads go to ~/Downloads.
  - Your tabs are restored next time you start.

UPDATING THE ENGINE (after rebuilding it on GitHub)
  ./update-engine.sh ~/Downloads/wisdom-engine.zip     then   ./install.sh
