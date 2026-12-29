# Building and developing Folio

## Building

The toolchain runs in a container: nothing to install besides podman.

    ./build.sh          # builds Folio.3dsx
    ./build.sh clean    # any make target works
    ./build.sh shell    # shell inside the toolchain container
    ./run.sh            # build + launch in Azahar (flatpak)
    tools/test.sh       # host unit tests (calculator and its modes, dates, journal, lists, expenses, home summary, transfer, import, beam, palm, ...)
    tools/bench.sh      # stress benchmark: a heavy user's data through the stores, encryption and Find
                        # (installs libjansson-dev and libmbedtls-dev in the container, so it needs a network)

Emulator: `flatpak install flathub org.azahar_emu.Azahar`

On hardware: copy `Folio.3dsx` to `sdmc:/3ds/` and launch from the Homebrew Launcher.
Sound needs `sdmc:/3ds/dspfirm.cdc` (dump it with DSP1).

Folio was called PocketOS until December 2026: on first launch it moves any data from
`sdmc:/3ds/PocketOS/` into `sdmc:/3ds/Folio/` (the old `.3dsx` is left behind and can be
deleted).

### Installable .cia (optional)

    ./build.sh cia      # builds Folio.3dsx and Folio.cia

This packages a HOME Menu app with the icon (`icon.png`), the banner and its chime
(`meta/banner.png`, `meta/banner.wav`) and the settings in `meta/cia.rsf`.

The packaging tools aren't in the devkitPro image. On first use `build.sh` runs
`tools/get_cia_tools.sh`, which:

- downloads pinned releases of `makerom` ([Project_CTR](https://github.com/3DSGuy/Project_CTR))
  and `bannertool` ([diasurgical/bannertool](https://github.com/diasurgical/bannertool));
- checks their SHA-256 sums;
- puts them in `tools/bin/` (gitignored; Linux x86_64; no root).

`tools/make_art.py` regenerates the icon, banner and banner chime (needs Pillow).

Installing with FBI (needs custom firmware, e.g. Luma3DS):

1. Copy `Folio.cia` anywhere on the SD card, e.g. `sdmc:/cias/`.
2. Open FBI, choose **SD**, go to the file, choose **Install CIA**
   (or **Install and delete CIA**) and confirm.
3. Back on the HOME Menu, Folio appears with its icon and banner.

The CIA keeps its data in the same `sdmc:/3ds/Folio/` folder as the `.3dsx`, so both can be
installed side by side and see the same notes, contacts and settings.

- **To update,** install a newer `Folio.cia` over the old one; your data is untouched.
- **To uninstall:** in FBI choose **Titles**, pick **Folio** (title ID `000400000F7C3A00`) and
  **Delete Title**, or use System Settings > Data Management > Nintendo 3DS > Software.
  Uninstalling leaves `sdmc:/3ds/Folio/`, so delete that folder too if you want your data
  gone.

### Screenshots and debugging

`tools/shot.sh out.png <scene>[/flags] [seconds]` builds a debug copy that opens a scene
at startup, screenshots the emulator, closes it and rebuilds the normal app.

#### Scenes

- **Apps:** app names (`calendar`, `to-do`...).
- **Screens:** `editor`, `dialog`, `pin`, `pattern`, `password` (`/setup` for the new-lock
  screen), `scribble`, `find`, `advanced`, `hand` (handwriting pad), `transfer`.
- **Self-tests:** `selftest` (crypto checks, including RFC 6238 vectors and the app-vault
  format), `backuptest`.
- **Passwords and 2FA Codes:** `passwords`, `codes` (2FA Codes), `generator` (`/phrase` for
  passphrases).
  - `/demo` opens them without a password with FAKE sample entries that are never saved.
  - `/warning`, `/setup` and `/unlock` show those screens instead.
  - `/detail` opens a login and `/reveal` shows its password.
- **Beam:** `beam` (with `/sheet`, `/udssend`, `/code`, `/wait`, `/accept`, `/ir` or `/palm`:
  Beam screens with a pretend peer).
- **QR codes:**
  - `qr` opens the QR Scanner.
  - `qr/fake/<url|vcard|mecard|event|wifi|otp|text>` gives it a made-up camera showing that
    kind of code (the emulator's camera settings are left alone); `/hold` keeps scanning and
    `/timing` shows the decode time.
  - `qrshow/<contact|event|note|list|todo|wifi|link|secret|long>` shows a code (`/shown`
    reveals the 2FA one).
- **Games:**
  - `games` opens the list.
  - `solitaire` a game (`/demo`: part way through with a run picked up, never saved;
    `/demo/won`: the end of a game).
  - `sudoku` (`/demo` a game under way with pencil marks, `/write` Write mode with ink on the
    grid).
  - `mines` (`/demo` a field with flags).
- **Voice:** `Voice/memos` (three sample memos with real audio, two compressed within seconds,
  one left "old").
  - With `/ask`: the *Compress old memos* question.
  - `/menu`: the Options sheet.
  - `/play` plays the newest once it's compressed: needs `dspfirm.cdc` in the emulator's SD.
- **Credits:** `credits/opus` (the Opus entry).

#### System checks

- `/mute` reads the volume slider as zero (with `clock`: an alarm that's on, and the notice).
- `/volumetoast` shows the silent-alarm toast (`/holdtoast` keeps a long toast up).
- `/lowbattery` acts as if the battery were low and unplugged (the backup question).
- `/dayfirst` shows dates day first.

#### Flags

- `/demo` (sample data, kept in memory).
- `/stress` (a heavy user's data: thousands of notes, entries, expenses and events, kept in
  memory with every write to the card switched off).
- `/dark`, `/week`, `/agenda`.
- **Handwriting:** `/ink` (pre-written words on the handwriting pad; also writes the
  recognition time to `hw-timing.txt`), `/hold` (keep the ink unread).
- **Editor:** `/typing` and `/typo` (editor with a half-typed word).
- **Transfer:**
  - `/connected` (a pretend browser, no network).
  - `/memo` (a 65-second test tone as a voice memo, kept out of the saved list).
  - `/testcode` (pairing code 123456, for scripted tests; in the emulator the site is at
    `https://<PC's IP>:8443/`, so `curl -k`).
  - `/tlsbench` (times the handshake math and writes it, with every handshake's time and the
    longest frame, to `tls-bench.txt` in the data folder).

### Tests and generated data

- `tools/test.sh` runs the host unit tests, including the handwriting recognizer against a
  synthetic messy writer and (with jansson and OpenSSL's libcrypto installed) a check that
  unlocking, editing, saving and locking a vault leaves no secret in freed or live heap memory.
- `tools/gen_glyphs.py --sheet out.png` regenerates the built-in letter shapes (and a proof
  sheet).
- `tools/gen_words.py` regenerates the dictionary.

## Making a release

1. Set the new version in the `Makefile` (`VERSION_MAJOR`, `VERSION_MINOR`, `VERSION_MICRO`).
   It shows in Settings → About Folio and is the `.cia`'s title version.
2. Commit and push to `main`.
3. Tag it with the same version and push the tag:

       git tag v1.2.3
       git push origin v1.2.3

The GitHub Actions build runs the tests, builds `Folio.3dsx` and `Folio.cia`, and publishes
a release for the tag with both files attached.

## Code layout

    source/core/    App (main loop, scene stack, transitions, the "please wait" popup that
                    slow work runs behind: see Busy.hpp), Input, Clock, Date, Storage,
                    Settings, Sound, Lock, Crypto, PrivateStore (encrypted files), SecureMem (wiping secrets), Backup,
                    AppVault (an app's own password: key derivation, throttling, idle/sleep lock),
                    SystemStatus (battery, Wi-Fi, lid), Volume (the slider, silent-alarm warning),
                    BatteryWatch (low-battery backup offer), ConsoleDefaults (first-run defaults from cfg:u)
    source/ui/      Gfx (drawing + stereo depth), Theme (light/dark), Widgets, Icons,
                    ListView, Wheel, BigClock, TextLayout, input methods (KeyboardIM,
                    HandwritingIM behind the InputMethod interface)
    source/scenes/  Launcher, Lock, TextEdit, Dialog, ActionSheet, DatePicker
    source/hw/      handwriting recognizer (no 3DS dependencies; unit-tested on the PC)
                    and HandwritingStore (what it learned, stored privately)
    source/apps/    one scene per app, DataStores (tasks/contacts/notes/events), Services, QuickActions, AppOrder; Journal/List/Expense stores and their host-tested *Math files
                    (alarms, timers, stopwatch in the background), AppRegistry; Transfer* (Wi-Fi transfer:
                    an HTTPS server whose TLS runs on a network worker while pages are built on the main
                    loop, the console's certificate (TransferTls), its pages, and host-tested TransferMath, TransferImport (reading .vcf/.ics uploads) and TransferImage (scribble PNGs));
                    Passwords/Codes/Generator scenes, VaultUi (warning, password screens, the gate shared
                    by the four protected apps), VaultStore, host-tested VaultMath (TOTP/HOTP, Base32,
                    otpauth, generator) and VaultFile (the inner encrypted format);
                    Voice: MemosScene, MemoAudio (mic and playback thread), MemoStore (the list, files,
                    streams), MemoFiles (PCM/Ogg payloads, plain or PKV1-encrypted), MemoCompress (the
                    background compressor and the play-while-decoding Loader) and host-tested MemoCodec
                    (10.9→12 kHz resampler, Ogg Opus writer/reader with seeking), MemoClip and MemoFormat
    source/games/   Games: SudokuScene + host-tested SudokuLogic (generator, solver, grading) and DigitInk
                    (written digits), MinesScene + host-tested MinesLogic
    source/beam/    Beam: pure, host-tested protocol layers (Frame: Folio frames and IrDA SIR
                    framing; FolioLink; Item: the item JSON and sanitizing; Irlap, Irlmp, Ias,
                    Tinytp, Obex, PalmBeam, PalmFormats for the Palm) and the 3DS parts (IrPort
                    over ir:u, Uds, Session: the worker thread)
    source/qr/      QR codes: the camera and decoder threads (QrCamera), image clean-up and the quirc wrapper
                    (QrImage), host-tested content parsers (QrContent) and formats (QrFormats), the scanner,
                    the QR Scanner app, showing codes (QrShare) and 2FA Codes' scan/export (CodesQr)
    source/games/   games: BricksScene and its host-tested rules and physics (BricksLogic)
    source/third_party/  quirc (QR decoding) and qrcodegen (QR encoding), unchanged, with licences
    source/games/   the Games app: GamesScene (the list), GameList (the games, their badges,
                    save paths), Solitaire (SolitaireScene, CardArt: cards from primitives,
                    host-tested SolitaireLogic: rules, deals, undo, auto-finish, save format)
    tests/          host-side unit tests
    meta/           .cia banner and settings
    romfs/          English word list for handwriting; the EFF large wordlist (passphrases) and its licence

[← Back to the README](../README.md)
