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

## Handwriting

Every text field can take handwriting instead of the keyboard: tap the pen button next to
the ✕ (Cancel) at the top left to switch, and the keyboard button to switch back
(PocketOS remembers your choice). There is no special alphabet
to learn. Write words the way you normally print them, capitals or lowercase, in any
stroke order, dotting i's and crossing t's whenever you like.

- Pause briefly after a word and it becomes text (with a space before it when needed).
  Space and Enter do it right away.
- Other readings of the last word appear in the bar at the top; tap one to fix it (or
  pick it with the Circle Pad and A). PocketOS then
  remembers how you write the misread letters, and the word itself.
- Del (or B) removes the last stroke while there is ink, otherwise a character. Space and
  Enter are Y and X.
- Letters should be separate: joined-up cursive isn't recognized.

Recognition runs on the console: letter shapes are matched as point clouds, then whole
words are read with an English dictionary (SCOWL, see `romfs/words-LICENSE.txt`) plus
the words you use. What it learns is kept in `handwriting.json`, encrypted along with the
rest of your data when encryption is on. Words can be any size and needn't sit on the
guide lines: the writing size and baseline are found from the ink.

**Handwriting samples** (Settings > Advanced) collects real handwriting from several people
to tune the recognizer. Each writer picks their name or adds a new one (with handedness,
optional), then writes a 93-prompt session, most valuable first: the commonest words
(covering every lowercase letter in the first 26), then capitals, digits, punctuation
(`. , ' ! ? - : @ & ( ) / + =`) and short phrases, with extra words after. Progress is shown
and anyone can stop with B and resume later. Each writer's ink goes to
`hw-samples/<name>.txt` in the PocketOS folder (not encrypted): a header line
`# hw-samples writer=Sam hand=left next=12`, then one line per sample,
`word<TAB>x,y x,y|x,y ...<TAB>t t|t ...` (pad pixels, strokes split by `|`; the optional
last field is each point's time in ms since the first touch). Score the recognizer on a PC
with `HWSAMPLES=path` (a file, a folder of them, or several joined by `:`) and the
handwriting test binary built by `tools/test.sh`; older one-file `hw-samples.txt` recordings
still score the same way.

## Privacy and security

- **Password lock** (Settings): a PIN or a 3×3 pattern, stored only as a salted
  PBKDF2-SHA256 hash. Locks at start, from the launcher (Lock or SELECT), and after
  sleep or the HOME menu (delay is configurable). Wrong guesses are throttled.
- **Data encryption** is optional and lives in Settings → Advanced. It encrypts tasks,
  contacts, notes, scribbles, events and learned handwriting with AES-256-GCM, using a key derived from your
  lock. **If you forget your PIN or pattern, that data cannot be recovered.** A short PIN
  can be brute-forced by someone who copies the SD card, so use a long one if it matters.
  Settings, alarms, timers and exported `.vcf` files are never encrypted.
- **Backups** (Settings → Backup & restore) copy everything to
  `sdmc:/3ds/PocketOS/backups/<date_time>/`. Encrypted files stay encrypted. Restoring
  makes a safety backup first, then closes PocketOS so it reloads cleanly.

All data lives in `sdmc:/3ds/PocketOS/` as JSON (scribbles as small binary files).
Writes are atomic, so a crash or dead battery can't leave a half-written file.

## Text

PocketOS draws text with its own copy of Noto Sans (in `romfs/font/`, three sizes so text
stays sharp at any size; SIL Open Font License, see `romfs/font/LICENSE.txt`). The 3DS
system font is only used for the button icons, so text looks the same on a console and in
emulators that lack the system font. `tools/make_fonts.sh` rebuilds the fonts.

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
`find`, `advanced`, `selftest` (crypto checks), `backuptest`, `hand` (handwriting pad).
Flags: `/demo` (sample data, kept in memory), `/dark`, `/week`, `/agenda`, `/ink`
(pre-written words on the handwriting pad; also writes the recognition time to
`hw-timing.txt`), `/hold` (keep the ink unread), `/typing` and `/typo` (editor with a half-typed word).

`tools/test.sh` runs the host unit tests, including the handwriting recognizer against a
synthetic messy writer. `tools/gen_glyphs.py --sheet out.png` regenerates the built-in
letter shapes (and a proof sheet); `tools/gen_words.py` regenerates the dictionary.

## Controls

| Input | Action |
|---|---|
| Stylus | In lists of tasks, contacts, notes, alarms, cities and agenda items: tap to select (details on the top screen), double-tap to open, hold for the item's menu. Elsewhere tap to open. Drag lists to scroll, draw in scribbles |
| D-Pad / Circle Pad | Move the selection |
| A / B | Open or confirm / back |
| X | New item (task, contact, note, event, alarm) |
| Y | Secondary action: the selected item's menu in lists (same as holding it), Find on the launcher |
| L / R | Switch tabs or pages |
| SELECT | Lock (on the launcher) |
| START | Back to the launcher; exits from the launcher |

### Text editor

The bar at the top of the touch screen has ✕ (Cancel), the input method switch (it shows
the one you'd switch to: a pen for handwriting, a keyboard for the keyboard) and ✓ (Done)
at the right. Between them are word suggestions: how to finish the word you're typing, or
a fix for a typo; tap one to use it. It learns the words you save. Turn it off in
Settings → Word suggestions.

Everything can be typed with the buttons alone:

| Input | Action |
|---|---|
| Circle Pad | Show a highlight and move it over the keys, the suggestions and the bar buttons |
| A | Press the highlighted key, suggestion or button (no highlight: Done, in one-line fields) |
| D-Pad | Move the text cursor |
| B | Backspace (hold to repeat); in handwriting, undoes the last stroke first |
| Y / X | Space / Enter (a new line, or Done in one-line fields) |
| L / R | Shift (twice quickly: caps lock) / symbols |
| START / SELECT | Done / Cancel |

Touching the screen hides the highlight; the Circle Pad brings it back where it was.

## Code layout

    source/core/    App (main loop, scene stack, transitions, the "please wait" popup that
                    slow work runs behind: see Busy.hpp), Input, Clock, Date, Storage,
                    Settings, Sound, Lock, Crypto, PrivateStore (encrypted files), Backup
    source/ui/      Gfx (drawing + stereo depth), Theme (light/dark), Widgets, Icons,
                    ListView, Wheel, BigClock, TextLayout, input methods (KeyboardIM,
                    HandwritingIM behind the InputMethod interface)
    source/scenes/  Launcher, Lock, TextEdit, Dialog, ActionSheet, DatePicker
    source/hw/      handwriting recognizer (no 3DS dependencies; unit-tested on the PC)
                    and HandwritingStore (what it learned, stored privately)
    source/apps/    one scene per app, DataStores (tasks/contacts/notes/events), Services
                    (alarms, timers, stopwatch in the background), AppRegistry
    tests/          host-side unit tests
    meta/           .cia banner and settings
    romfs/          English word list for handwriting
