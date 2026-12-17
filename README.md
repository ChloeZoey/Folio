# PocketOS

A Palm-Pilot-style PDA for the Nintendo 3DS (homebrew), styled after the 3DS system UI.
The touch screen is for doing (keyboard, lists, drawing); the top screen shows the details.

## Apps

| App | What it does |
|---|---|
| Clock | Big LCD clock, alarms with repeat days and snooze, world clocks, nightstand mode |
| Timer | Several countdown timers at once, presets, keep running in the background |
| Stopwatch | Laps with best/worst highlighted |
| Calculator | Scientific functions, degrees/radians, a scrolling tape |
| Contacts | A–Z rail, phones, email, address, birthday; vCard import/export (`contacts.vcf`) |
| Notes | Text notes with categories and pins, plus stylus **scribble** notes |
| Calendar | Month, week and agenda views; repeating events; shows to-dos and birthdays |
| To-Do | Today / Upcoming / Someday / Done, priorities 1–5, due dates |
| Settings | 24-hour clock, sounds, Light/Dark/Auto theme, time zone, lock, backups |

**Find** (launcher, or Y) searches tasks, contacts, notes and events at once.

## Privacy and security

- **Password lock** (Settings): a PIN or a 3×3 pattern, stored only as a salted
  PBKDF2-SHA256 hash. Locks at start, from the launcher (Lock or SELECT), and after
  sleep or the HOME menu (delay is configurable). Wrong guesses are throttled.
- **Data encryption** is optional and lives in Settings → Advanced. It encrypts tasks,
  contacts, notes, scribbles and events with AES-256-GCM, using a key derived from your
  lock. **If you forget your PIN or pattern, that data cannot be recovered.** A short PIN
  can be brute-forced by someone who copies the SD card, so use a long one if it matters.
  Settings, alarms, timers and exported `.vcf` files are never encrypted.
- **Backups** (Settings → Backup & restore) copy everything to
  `sdmc:/3ds/PocketOS/backups/<date_time>/`. Encrypted files stay encrypted. Restoring
  makes a safety backup first, then closes PocketOS so it reloads cleanly.

All data lives in `sdmc:/3ds/PocketOS/` as JSON (scribbles as small binary files).
Writes are atomic, so a crash or dead battery can't leave a half-written file.

## Building

The toolchain runs in a container: nothing to install besides podman.

    ./build.sh          # builds PocketOS.3dsx
    ./build.sh clean    # any make target works
    ./build.sh shell    # shell inside the toolchain container
    ./run.sh            # build + launch in Azahar (flatpak)
    tools/test.sh       # host unit tests (calculator, dates)

Emulator: `flatpak install flathub org.azahar_emu.Azahar`

On hardware: copy `PocketOS.3dsx` to `sdmc:/3ds/` and launch from the Homebrew Launcher.
Sound needs `sdmc:/3ds/dspfirm.cdc` (dump it with DSP1).

### Installable .cia (optional)

`./build.sh cia` packages a home-menu app with the icon and banner in `icon.png` and
`meta/`. It needs `makerom` ([Project_CTR](https://github.com/3DSGuy/Project_CTR)) and
`bannertool`, which aren't in the devkitPro image; the target says so if they're missing.
`tools/make_art.py` regenerates the icon, banner and banner chime (needs Pillow).

### Screenshots and debugging

`tools/shot.sh out.png <scene>[/flags] [seconds]` builds a debug copy that opens a scene
at startup, screenshots the emulator, closes it and rebuilds the normal app. Scenes are
app names (`calendar`, `to-do`...) or `editor`, `dialog`, `pin`, `pattern`, `scribble`,
`find`, `advanced`, `selftest` (crypto checks), `backuptest`. Flags: `/demo` (sample
data, kept in memory), `/dark`, `/week`, `/agenda`.

## Controls

| Input | Action |
|---|---|
| Stylus | Tap to open, drag lists to scroll, draw in scribbles |
| D-Pad / Circle Pad | Move the selection |
| A / B | Open or confirm / back |
| X | New item (task, contact, note, event, alarm) |
| Y | Secondary action (Find on the launcher, complete a task, options) |
| L / R | Switch tabs or pages |
| SELECT | Lock (on the launcher) |
| START | Back to the launcher; exits from the launcher |

In the keyboard: B backspace, Y space, L shift, R symbols, START done.

## Code layout

    source/core/    App (main loop, scene stack, transitions), Input, Clock, Date, Storage,
                    Settings, Sound, Lock, Crypto, PrivateStore (encrypted files), Backup
    source/ui/      Gfx (drawing + stereo depth), Theme (light/dark), Widgets, Icons,
                    ListView, Wheel, BigClock, KeyboardIM (pluggable InputMethod), TextLayout
    source/scenes/  Launcher, Lock, TextEdit, Dialog, ActionSheet, DatePicker
    source/apps/    one scene per app, DataStores (tasks/contacts/notes/events), Services
                    (alarms, timers, stopwatch in the background), AppRegistry
    tests/          host-side unit tests
    meta/           .cia banner and settings

Text input goes through the `InputMethod` interface, so a Graffiti-style handwriting
recognizer can be added next to the keyboard later.
