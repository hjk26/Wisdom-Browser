# Wisdom: what you need to do by hand

Everything here needs your GitHub account or your laptop, which I can't reach.

## 1. Put the code on GitHub (once)
1. Create an empty repo on github.com (e.g. `wisdom`), no README.
2. Get `wisdom.bundle` onto your laptop (download it from the chat).
3. In a terminal:
   ```
   git clone wisdom.bundle wisdom
   cd wisdom
   git remote set-url origin https://github.com/<you>/wisdom.git
   git push -u origin --all
   ```
   (Use `gh auth login` first, or a personal access token as the password.)

## 2. Build the engine on GitHub (free runners, takes hours)
1. Repo page -> **Actions** tab -> if asked, click "I understand, enable workflows".
2. Pick the **engine** workflow -> **Run workflow** -> leave version `2.54.3` -> Run.
3. Wait. It may take 3-6 hours. A first failure is likely (a CMake flag I couldn't test). Open the failed step, copy the last ~40 lines of the log and send them to me. I'll fix the flag and you re-run. Re-runs are faster because compiled objects are cached.
4. When it's green: open the run -> **Summary** (the size report is shown there) and copy it to me.
5. Download the `wisdom-engine` artifact at the bottom of the run page (a .zip containing a .tar.zst).

## 3. Try the Qt UI on your laptop (optional, no engine needed)
```
sudo apt install qt6-declarative-dev qml6-module-qtquick qml6-module-qtquick-window cmake g++ libglib2.0-dev
cd wisdom/ui-qt && cmake -B build . && cmake --build build && ./build/wisdom-qt
```
Keys: Ctrl+K launcher, Ctrl+L address bar, Ctrl+D dark/light. Tell me what feels wrong (screenshots help).

## 4. Send me
- Engine size report and any build log errors.
- Your list of glitches/clumsy bits from the GTK version (screenshots or a few words each).
