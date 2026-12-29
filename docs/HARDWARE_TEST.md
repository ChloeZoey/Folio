# Hardware test checklist

For the build after aebbd03 (everything since the last upload). Back up `sdmc:/3ds/Folio` first.
Tick what works; note anything odd (and the console: Old 3DS or New 3DS).

## 0. Install and first run
- [ ] The .3dsx runs from the Homebrew Launcher; the .cia installs from FBI and shows the Folio
      banner, icon and name on the HOME Menu, and opens.
- [ ] Old data from `3ds/PocketOS` (if any is left) appears; nothing is missing.
- [ ] HOME Menu and back, sleep and wake, a few times: no freeze.
- [ ] Main menu: the selection box fits the icon and its name on both pages.

## 1. Wi-Fi Transfer (HTTPS)
- [ ] Opening Transfer does **not** start sharing; "Start sharing" (or A) does; leaving stops it.
- [ ] Phone: scan the QR code on the top screen. Expect a certificate warning once (the
      fingerprint on the top screen should match the browser's), then Folio's site, already
      paired, with no code left in the address bar.
- [ ] Laptop: type the address and the 6-digit code instead. Pairs fine.
- [ ] Download a backup; add a note and a list item from the browser; they appear on the 3DS.
- [ ] A wrong code shows an error; several wrong codes slow you down.
- [ ] "New certificate" (X) works; the browser warns again with the new fingerprint.
- [ ] Import: on a phone, export the whole address book as a .vcf (with photos, if it has
      them) and pick it on *Import contacts or a calendar*. Note:
      - how long the upload and the preview take (Old 3DS especially);
      - that the count is right, that names with accents read well, and that contacts
        already in Folio are unticked.

      Add; they appear in Contacts. Import the same file again: everything shows as
      *Already in Folio*.
- [ ] Import a calendar export (.ics from Google Calendar or a phone): times are right for
      the console's time zone (set in Clock), all-day and yearly events look right, to-dos
      land in To-Do. A file over 4 MB is refused with a message, not a crash.
- [ ] Voice memos: download a long memo (several minutes; a 10-minute one if you have it)
      with data encryption on: it plays on the computer and is as long as on the 3DS; the
      3DS screen stays smooth while it downloads. Note the time it takes.
- [ ] Notes: under a scribble, PNG and SVG download and look like the 3DS's drawing.
- [ ] Search (box in the page header): finds a note, a contact, an event, a to-do, a list
      item; nothing from a Journal or Expenses that has its own password.

## 2. Screen lock with a password
- [ ] Settings: "Use a password": the full keyboard appears; set one (4+ characters).
- [ ] Lock and unlock (Show toggles the dots); a wrong password is refused.
- [ ] Switch back to a PIN or pattern; still unlocks; data still there.

## 3. Passwords, 2FA Codes and the generator
- [ ] With Folio encryption off, Passwords and 2FA explain they need it; the warnings read well.
- [ ] Passwords: set its own password, add a login, lock it (leave the app, HOME, sleep, or wait
      2 minutes with a menu open); it asks again and the entry is intact.
- [ ] The generator works without setting up Passwords: random and passphrase modes.
- [ ] 2FA Codes: the clock warning shows. Add an account by typing a secret; codes match a phone
      app (check the console's clock is right).
- [ ] 2FA → Add → Scan QR code: scan a test otpauth code (e.g. from a test site); confirm; codes
      match. Optional: a Google Authenticator export code.
- [ ] 2FA → an account → Export to phone (QR): warning, hidden until Show, hides after 60 s;
      a phone authenticator can import it.

## 4. Journal and Expenses protection
- [ ] Give Journal its own password; leave and come back: asks for it; entries intact.
- [ ] Same for Expenses. Remove the password again: data intact.

## 5. QR Scanner
- [ ] Preview is upright and smooth; note how long a steady code takes to read (Old 3DS).
- [ ] Scan from a phone: a link (shown, not opened), a contact (Add to Contacts), an event
      (Add to Calendar), a Wi-Fi code (password hidden until Show).
- [ ] HOME and back, and lid closed and open, while scanning: preview restarts; the camera
      light goes off while away.
- [ ] Make a code (text, link, Wi-Fi, contact card); a phone reads it.

## 6. Show as QR code (item menus: Share… → Show as QR code)
- [ ] A scribble's Share… sheet has no Show as QR code (it has no text); the three beam ways are there.
- [ ] Show a contact, an event, a note, a list and a to-do as a QR code; scan with an iPhone
      and/or Android camera at 15–30 cm. The contact and event open as a contact and event.
- [ ] Brightness goes to maximum and comes back; 3D turns off while a code is shown.
- [ ] A very long note offers to leave things out or explains it's too long.

## 7. Beam (needs two consoles, or the Palm)
- [ ] Nearby 3DS: one Receives, the other picks an item → Share… → Nearby 3DS; type the code
      shown on the sender; the receiver previews and Accepts; the item appears. Decline works.
- [ ] Infrared (3DS): hold the backs of the consoles close together; same as above.
- [ ] Palm m105 (experimental): Folio Receive → Infrared (Palm); on the Palm, beam a memo, then
      a business card / address, then a Date Book event. Each previews on the 3DS.
- [ ] Palm the other way: send a note and a contact from Folio to the Palm (Palm asks to accept).
- [ ] Several at once (3DS to 3DS): Beam → Send… → Contacts → All contacts → Nearby 3DS. The
      receiver sees "Accept all N contacts from …?" with their names; Accept adds them all,
      and the sender says "… accepted them". Repeat with Notes in a category that holds a
      scribble, over Infrared (3DS).
- [ ] Several at once to an older Folio (if one is around): the sender says it needs updating.
- [ ] **Palm m105, several at once (needs the Palm):** send All contacts, then a notes
      category, then All to-dos, then All events.
      - Each should arrive as ONE beam, the way the Palm's own Beam Category does (one
        "Accept?" on the Palm, all records added).
      - Note what each Palm app does: Address and Memo Pad get MIME multipart, To Do and
        Date Book one vCalendar with several VTODOs / VEVENTs.
      - If one app takes only the first record or refuses it, note which.
- [ ] My card: in Contacts, hold yourself → This is me; "My card" shows under your name.
      Launcher → Contacts → X → Share my card opens the Share sheet. Delete that contact:
      Share my card then asks you to choose one.
- [ ] Note any failure message as written; it says which step failed.

## 8. Wiping and general
- [ ] Nothing feels slower than before (opening apps, saving, scrolling a long journal).
- [ ] Settings → About → Open-source credits: every entry opens; license text scrolls.
- [ ] Dark mode: look over the new screens (Beam, QR, Transfer, Passwords, 2FA, Credits).

## 9. System
- [ ] **Volume warning:** slide the volume all the way down.
      - Clock → switch an alarm on: a toast says *The volume is at zero: this alarm will be
        silent...*; the Clock's top screen shows the notice instead of the date.
      - Start a timer, and a focus session: the same toast.
      - Turn the slider up a notch: switching another alarm on says nothing; within a second
        the date is back.
      - (If the toast shows with the slider up, note it: the reading from
        `HIDUSER_GetSoundVolume` is off on this console.)
- [ ] **Lock when lid closes:** set a PIN, turn on Settings → *Lock when lid closes*, set
      *Lock after sleep* to 15 min. Close the lid for 2 seconds and open it: the lock screen is up.
      Turn the option off and repeat: no lock (the 15 minutes apply).
- [ ] Same with the nightstand (sleep is held off there): option on, Clock → Nightstand, close
      the lid for 3 seconds, open it: locked; unlocking goes back to the nightstand. With no lock
      set, the row says *Needs a lock* and tapping it says so.
- [ ] HOME button still works normally after the above (the HOME-freeze fix).
- [ ] **Low battery:** run on battery until the light turns red (or about 15 %).
      - Within a minute Folio asks *Battery low* / *Back up your data now?*.
      - *Back up* shows the popup and *Backed up N files*; a new folder is in
        sdmc:/3ds/Folio/backups.
      - It doesn't ask again on that battery. Plug in, unplug: it asks again (if still low).
      - With the lock screen up, an alarm ringing or the nightstand on, it waits until
        they're gone.
      - Settings → *Low battery reminder* off: never asks.
- [ ] **First-start defaults:** back up sdmc:/3ds/Folio, then move the whole folder away and
      start Folio (it starts empty).
      - Check trace.txt in sdmc:/3ds/Folio: a *first run: language ..., region ...,
        country ...* line. Note the three numbers (a US console should read language 1,
        region 1, country 49).
      - Settings shows the matching 24-hour clock and Date order, and Expenses' currency
        matches.
      - Then put the old folder back (delete the new one first): your settings are as they
        were.
- [ ] Settings → Date order → *16 Dec 2026*: the home screen, Clock, calendar week, notes list and
      backups list show day-first dates. Switch back.

## 10. Editing text: select, copy and paste, shake to undo
- [ ] In a note: Edit → Select word, then drag on the panel: the highlight on the top screen
      follows smoothly (not too fast or slow); L + D-Pad grows it by words. Copy, then paste it
      somewhere else (another note, a to-do). Cut and Delete work; Undo brings it back.
- [ ] L + D-Pad while typing starts selecting; L alone still works as Shift.
- [ ] Passwords → a login → Copy (or X): the toast says 60 seconds. Paste it into the Passwords
      unlock screen (lock and reopen the app) and into Settings → Password lock → password:
      Paste appears and fills the field. After about a minute, Paste is gone.
- [ ] Generator → Copy (Y): same. Close Folio and reopen: nothing to paste.
- [ ] Shake to undo: type a sentence, shake the console firmly 2–3 times back and forth: "Undo
      typing?" appears once; Undo takes back the sentence. Note how hard you had to shake.
- [ ] No false alarms: type while walking around, tilt the console, put it down on a table,
      tap hard on the screen: no "Undo typing?". Settings → Shake to undo off: shaking does nothing.
- [ ] The Level still works after using the editor (the accelerometer is shared).

## 11. Tuner and metronome (new app)
- [ ] Tuner: play (or sing, or use a phone tone generator at 440 Hz) A4: reads A 4, within a
      couple of cents, needle steady. Try a guitar's six open strings (E2 is the hardest): the
      right string lights up; the needle doesn't jump about. Note the console (Old/New 3DS).
- [ ] A4 – / +: 432 Hz makes a 432 Hz tone read "In tune". SELECT goes back to 440.
- [ ] Silence or talking: no note (or a brief one), "Play a note".
- [ ] The screen stays smooth while listening (no stutter) on an Old 3DS.
- [ ] HOME and back, sleep and wake: the tuner listens again; Voice still records afterwards.
- [ ] Metronome: Start at 60 BPM next to a phone metronome/clock for a minute: no drift, even
      clicks, the first beat higher. Change tempo while running: it follows within a beat.
      Tap tempo (X or Tap) four times at a steady pace gives that tempo. 250 BPM still clean.
- [ ] The beat dots light with the click (not visibly early or late).
- [ ] Leaving the app, HOME or sleep stops the clicks.

## 12. Voice memo compression (Old 3DS first)
Note the console (Old/New 3DS) for each result. Try with data encryption on and off.
- [ ] Record a long memo (5-10 minutes) while talking, with pauses: the level meter and
      waveform keep moving; no gaps or clicks when it plays back (listen around minute marks).
      Stop: "Memo saved" straight away.
- [ ] Right after saving, the top screen shows "Compressing NN%". Time how long it takes
      to finish for the long memo (it should be a few minutes at most for 10 minutes; it
      only runs while the screen is idle). The menu, list and scrolling stay smooth meanwhile.
      When done, the line shows the size (about 100 KB a minute).
- [ ] Record a second memo while the first is still compressing: recording is unaffected.
- [ ] Leave Voice or close Folio mid-compression, reopen Voice: the memo still plays (from
      its .wav) and compression starts over and finishes. No .part files remain in
      sdmc:/3ds/Folio/memos/ afterwards.
- [ ] Play the compressed long memo: it starts at once, no stutter or dropouts to the end.
      Push the Circle Pad right to scrub near the end straight after opening it: it may say
      "Loading..." briefly, then plays from there. Scrub back and forth, drag the bar, skip
      with L/R: lands where expected, sounds right, the time shown matches.
- [ ] Speech sounds clear (a little "phone-like" is expected); compare with an old memo.
- [ ] Old memos: with memos from an earlier build, Options (Y) > "Compress old memos...":
      the sizes look right; Compress; they keep playing meanwhile; the toast reports the
      space saved. The option is gone afterwards.
- [ ] Delete a memo while it is being compressed: it goes, no error, nothing left on the card.
- [ ] Transfer > Voice memos: for a compressed memo, "Opus" downloads a small .opus that
      plays on a phone and a PC (VLC/browser), as long as on the 3DS; "WAV" downloads a
      .wav that plays anywhere, same length. An old memo downloads as WAV only. The 3DS
      screen stays smooth while downloading.
- [ ] Transfer full backup (.tar) and Settings > Backup & restore while a memo is
      compressing: both finish; the backup has the memo (.wav or .opus); restoring it plays.
- [ ] Settings: turn data encryption on (or off) with compressed memos: they still play
      afterwards, and download from Transfer.

## 13. Games
Note the console (Old/New 3DS) for each result.
- [ ] Launcher page 2: the Games tile (a controller) sits before Settings. Hold it: *Play
      Solitaire* (or *Continue Solitaire* once a game is under way) opens the game.
- [ ] Games list: five games; each opens. The top screen follows the selection; after
      playing, Solitaire's row shows "In progress" or "Won N of M" and the top screen its
      statistics. Light and dark themes both look right.
- [ ] Solitaire, Old 3DS: dragging a long run across the screen and the deal animation stay
      smooth (no stutter at 60 fps), also with a full table late in a game.
- [ ] Card faces are readable at arm's length: ranks 10, J, Q, K and the four suits, red vs
      black, in light and dark mode; a tall column (6 face down + a long run) still fits above
      the buttons and its ranks can be told apart.
- [ ] Touch: drag a card and a run (the target lights up), drop somewhere illegal (slides
      back), tap a card (goes to a foundation first), hold a card (goes up), tap the stock,
      tap the empty stock (waste turns over). Draw 3 from the menu: a new deal, fan of three.
- [ ] Buttons only: D-Pad cursor, up/down in a column picks how many, A pick/place, B cancel,
      X send, Y turn, L undo, R finish, SELECT menu. B with nothing picked leaves.
- [ ] Undo many steps back to the deal; close the lid mid-game (sleep), press HOME and close
      Folio, power off from HOME: reopening Solitaire shows the same game, time and undo.
- [ ] Win a game (or get to all-face-up): it finishes itself; "Solved!" with sparks; the
      statistics update (won/played, best time, best score, streak). Settings > Backup
      includes games/solitaire.json and restoring brings it back.
- [ ] Sounds follow the Sounds setting (off: silent).

### Bricks (Old 3DS first)
- [ ] A full level with two balls (Multi), sparks and a capsule falling: smooth, no dropped
      frames or stutter, with the 3D slider off and fully up.
- [ ] The paddle with the Circle Pad: small nudges move it a little, holding it speeds up;
      the D-Pad the same. No drift with the stick at rest.
- [ ] The stylus: put it down anywhere below the top buttons and slide: the paddle follows
      without lag or jitter and reaches both walls before the screen's edges. A quick tap
      launches the ball; dragging doesn't.
- [ ] A late-level fast ball (level 10+, or a long rally) never passes through a brick or
      the paddle; it never gets stuck going flat across the field.
- [ ] Each capsule does what it says (Wide, Multi, Slow, Catch then A to let go, Life).
- [ ] Sounds: blips on the paddle and bricks, a chime on clearing a level; none with
      Settings > Sounds off.
- [ ] Mid-level, press HOME, then come back: the game is paused. Close the lid and open it:
      paused. Leave with B from the pause menu, reopen Bricks: same level, bricks, score and
      lives, ball on the paddle. Power off from the HOME Menu mid-game: the same.
- [ ] Lose every life: Game over with the score's place; High scores lists it with today's
      date. Both themes look right (Settings > Appearance).
- [ ] Settings > Backup: the backup includes games/bricks.json; restoring brings back the
      high scores.

### Word guess
- [ ] Games > Word guess opens on the Daily word; the board and keyboard draw at 60 fps
      (no stutter while typing or while a row turns over).
- [ ] Type with the stylus and with the D-Pad + A; Y deletes, X and START enter. A word
      not in the list shakes, says so and uses no try; Enter with fewer than five letters
      asks for five.
- [ ] Repeated letters: guess a word with a doubled letter (e.g. "geese"): only as many are
      marked as the answer has.
- [ ] Keys take the marks of the letters guessed (bar / notch / greyed).
- [ ] Write: letters written one at a time land in the row; a whole word written at once
      too. Y / Undo removes a stroke, then letters. Recognition feels quick (no long pause).
- [ ] Finish the daily word: the stats come up on the top screen with that game's bar
      highlighted, and the countdown to the next word ticks. L/R or the tabs switch to
      Practice; New word starts another.
- [ ] Press HOME mid-row (and close the lid mid-row), then quit from HOME and reopen
      Folio: the game, the half-typed row and the stats are all there.
- [ ] Change the console date to the next day: a new daily word; the streak continues if
      yesterday's was solved. Skip a day: the streak shows 0.
- [ ] ... > High-contrast colours: tiles turn orange / blue, the setting is kept.
- [ ] Light and dark theme both look right.

### Sudoku
- [ ] New Hard puzzle (SELECT > New Hard puzzle) on an Old 3DS: the "Making a puzzle" popup, if it
      shows at all, goes within about two seconds. Easy and Medium: no noticeable wait.
- [ ] Tap cells and numbers; pencil marks (Y) are readable; placing a number removes it from the marks
      in its row, column and box; Undo (L) brings them back. Conflicts and mistakes show in red.
- [ ] Write mode: write 1 to 9 on the grid with the stylus, each goes into the selected cell; a tap
      still selects. The reading pause feels short.
- [ ] D-Pad + A picker, X erase, R hint all work without touching the screen.
- [ ] Press HOME mid-game and close Folio from there, or close the lid and power off: reopening
      Sudoku brings back the same grid, marks and time.
- [ ] Steady 60 fps with many pencil marks on the grid.

### Mines
- [ ] Intermediate and Large: drag to scroll is smooth; the outline on the top screen follows. Cells are
      easy to hit with the stylus.
- [ ] Tap digs, hold flags (no dig on release), L + tap flags, tapping a satisfied number digs around it.
- [ ] Win and lose: the message, the sounds, the best time and "Won n of m" update.
- [ ] HOME / sleep mid-game: the field comes back as it was.

