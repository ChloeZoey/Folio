# Folio

A Palm-Pilot-style PDA for the Nintendo 3DS (homebrew), styled after the 3DS system UI.
The touch screen is for doing (keyboard, lists, drawing); the top screen shows the details.

Calendar, to-dos, notes and scribbles, lists, contacts, a journal, expenses, passwords and
2FA codes, clocks and timers, voice memos, a QR scanner, a tuner, games, handwriting
recognition, Wi-Fi transfer to a browser, and beaming to another 3DS or to a Palm Pilot by
infrared. Everything stays on the SD card; nothing goes online.

<table>
  <tr>
    <td><img src="docs/screenshots/home.png" width="260" alt="The home screen: the time, today's summary and the app grid"></td>
    <td><img src="docs/screenshots/calendar.png" width="260" alt="Calendar: today's events and to-dos, and the month"></td>
    <td><img src="docs/screenshots/notes.png" width="260" alt="Notes: a note on lined paper and the list of notes"></td>
  </tr>
  <tr>
    <td><img src="docs/screenshots/habits.png" width="260" alt="Habits in the dark theme: a 13-day streak and the month"></td>
    <td><img src="docs/screenshots/passwords.png" width="260" alt="Passwords: a saved login, hidden until you tap Show"></td>
    <td><img src="docs/screenshots/games.png" width="260" alt="The Games menu with each game's progress"></td>
  </tr>
  <tr>
    <td><img src="docs/screenshots/solitaire.png" width="260" alt="Solitaire in the dark theme"></td>
    <td><img src="docs/screenshots/wordguess.png" width="260" alt="Word guess: three guesses in"></td>
    <td><img src="docs/screenshots/tuner.png" width="260" alt="The tuner reading A2, 7 cents sharp"></td>
  </tr>
</table>

## Installing

You need a 3DS or 2DS that runs homebrew (custom firmware such as Luma3DS with the
Homebrew Launcher). Download `Folio.3dsx` or `Folio.cia` from the
[Releases](../../releases) page:

- **`.3dsx`:** copy it to `sdmc:/3ds/Folio/Folio.3dsx` on the SD card and open Folio
  from the Homebrew Launcher.
- **`.cia`:** install it with a CIA installer such as FBI; Folio then has its own icon on
  the HOME Menu.

Folio keeps its data in `sdmc:/3ds/Folio/`. Settings → Backup & restore copies it to a
dated folder there; copy that folder off the card now and then.

**Status:** a hobby project, tested on an Old 3DS. Beaming to a Palm Pilot is
experimental (tested with a Palm m105). Things that can only be checked on a real
console are listed in [docs/HARDWARE_TEST.md](docs/HARDWARE_TEST.md); ideas for later are
in [docs/IDEAS.md](docs/IDEAS.md). Bug reports and pull requests are welcome: see
[CONTRIBUTING.md](CONTRIBUTING.md), and [SECURITY.md](SECURITY.md) for security problems.

## Apps

| App | What it does |
|---|---|
| Clock | Big LCD clock, alarms with repeat days, snooze and a choice of ringtones, world clocks, nightstand mode (dims the screens to their lowest brightness; hold A, B, X or Y for 2 s to leave) |
| Timer | Several countdown timers at once, presets, a Circle Pad dial, and a Pomodoro **Focus** tab; all keep running in the background. On the Timers tab, Y (or hold or double tap a timer) opens its menu: pause, +1 min, reset, delete |
| Stopwatch | Laps with best/worst highlighted |
| Calculator | Scientific functions, degrees/radians, a scrolling tape (Circle Pad scrolls it; X reuses the highlighted result), plus everyday calculators under **Modes**: Tip (split between people, optional round-up), Discount & tax, Percent, Unit converter (length, weight, volume, temperature, speed, area), Date (days between, add days, weekdays) and Loan |
| Contacts | A–Z rail, phones, email, address, birthday; vCard import/export (`contacts.vcf`). Mark your own contact as **My card** (*This is me* in its menu; shown as "My card" in the list) and share it in one tap: *Share my card* in Contacts' menu or the launcher's quick actions |
| Notes | Text notes with categories and pins, plus stylus **scribble** notes |
| Calendar | Month, week and agenda views; repeating events; shows to-dos and birthdays |
| To-Do | Today / Upcoming / Someday / Done, priorities 1–5, due dates |
| Settings | 24-hour clock, date order (Dec 16 / 16 Dec), sounds, word suggestions, shake to undo, time zone, lock, lock when the lid closes, backups, low battery reminder. Timer sound, Appearance (Light/Dark/Auto), Date order and Lock after sleep open a list of every choice with the current one ticked |
| Level | Bubble level (lying flat), edge level for hanging pictures, and an angle finder between two surfaces; calibrate on a flat surface. No compass: the 3DS has no magnetometer |
| Countdowns | Days until (or since) anything; yearly birthdays and anniversaries roll over; big 3D card with hours and minutes near the day |
| Habits | Daily or N-times-a-week habits: check today (or yesterday), streaks, 30-day completion, month heat map. A checks today off |
| Voice | Voice memos from the microphone (up to 10 minutes each): live level meter and waveform, scrub to any point (drag the bar, or push the Circle Pad left or right), rename, delete; saved, then compressed in the background to Opus (about 100 KB a minute instead of 1.3 MB; see [Voice memos](#voice-memos)), encrypted when encryption is on |
| Journal | One entry a day with a mood (five faces, Awful to Great): entries newest first and a month view coloured by mood (L/R switch). The top screen shows the day's entry, word count, your writing streak and "On this day" (the same date in earlier months and years). A writes or edits the day, X writes today, Y has Edit, Change mood, Delete |
| Lists | Checklists for groceries, packing and shopping: named lists with a colour and icon, quantities ("2x Eggs"), checked items sink into a foldable Done section, drag the ≡ handle (or Y → Move) to reorder, Uncheck all to reuse a packing list. Start blank or from Groceries, Packing or Party; adding items keeps the editor open for the next one. Inside a list: A checks, X adds, Y item menu, SELECT list menu, L/R next list |
| Expenses | Spending by month against a budget: quick add with a keypad, seven renameable categories, income entries, entries grouped by day, a category donut, what's left per day and a 6-month chart on top. L/R change month; SELECT (Menu): budget, currency symbol, category names, CSV export |
| Passwords | Saved logins (title, username, password, website, notes) behind **their own password**: a searchable list sorted by title, a detail view with the password hidden until you tap Show (or Y; it hides again after 30 seconds or when you leave, and only then appears on the top screen, big, with digits blue, symbols orange and capitals underlined so look-alikes are told apart), **Copy** (or X: on the clipboard for 60 seconds, see *Editing text*), editing on the password keyboard (nothing learned), delete with confirmation, and the **password generator**. See *Passwords and 2FA Codes* below |
| 2FA Codes | Two-factor sign-in codes (TOTP, RFC 6238, SHA1/SHA256/SHA512, 6–8 digits, any period; counter-based HOTP too) behind **their own password**. Add an account by typing its secret key (Base32; spaces and lowercase are fine) and the website's name, or by typing its `otpauth://` link. Each row shows the code grouped ("123 456") with a countdown ring; in the last 5 seconds the next code shows too. The top screen shows the current UTC time (check it against a phone) and the clock correction, if any. Add one by **scanning its QR code** with the outer camera (a Google Authenticator export too), by typing its secret key or its `otpauth://` link; you see what will be added first. An account's menu has *Export to phone (QR)*. Menu (Y/SELECT): Clock correction, Time zone, Help |
| Transfer | Wi-Fi transfer: while this screen is open, a browser on the same network can read your notes, journal, lists, contacts, calendar, to-dos and expenses, download contacts (`.vcf`), the calendar (`.ics`), a month of expenses (`.csv`), voice memos (`.opus` as kept, or `.wav` for any player), scribbles (`.png` or `.svg`) and a full backup (`.tar`; Passwords, 2FA Codes and protected Journal/Expenses only as their encrypted files), type new notes or list items on a real keyboard, search everything (the box in the page header), and **import** a contacts (`.vcf`) or calendar (`.ics`/`.vcs`) file: it shows what's in the file first (duplicates unticked) and adds only what you tick. Open the address shown (e.g. `https://192.168.1.20/`) and type the 6-digit pairing code; the connection is encrypted (HTTPS). A stops or restarts sharing, X makes a new certificate. A phone can instead scan the QR code beside the address (**Scan to connect**): it opens the address with the code in it and pairs straight away (the phone still warns about the certificate the first time) |
| Beam | Send a note, contact, event, to-do or whole list (or a whole group: all contacts, the notes in a category…) to someone nearby, or receive them: another 3DS over local wireless (the sender shows a 6-digit code to type) or infrared (backs of the consoles together), or a Palm by infrared (**experimental: needs a real Palm to test**). Everything that arrives is shown first: Accept adds it as new items, Decline drops it. Also *Share…* in the item menus of Notes, Contacts, Calendar (events), Lists and To-Do. See [Beam](#beam) |
| QR Scanner | Reads QR codes with the outer camera and shows what they hold, with the one or two useful things to do: a **link** (shown in full; save it as a note), a **contact** (vCard or MECARD: *Add to Contacts*, always as a new contact), an **event** (iCalendar/vCalendar: *Add to Calendar*), a **Wi-Fi network** (name and security; the password hidden until you tap; save as a note), a **2FA setup code** (handed to 2FA Codes, never kept anywhere else) or **text** (scrolls; save as a note). *Make a QR code* shows text, a link, a Wi-Fi network or a contact card for a phone to scan. Nothing is kept: no scan history. See *QR codes* below |
| Tuner | A chromatic **tuner** from the microphone: the note, its octave and how many cents off it is on a needle (green within 5 cents), the frequency, and the nearest guitar string (E2 A2 D3 G3 B3 E4) lit; the reference A4 is 440 Hz, adjustable from 430 to 450 (SELECT goes back to 440). Pitch is found with YIN several times a second; the mic is on only while the Tuner tab shows (off on HOME and sleep, back on return). A **metronome** tab: 30–250 BPM (– / +, hold to go faster, or tap Tap / X on the beat), 1–12 beats per bar with the first accented (higher click, red dot), A starts and stops; clicks are synthesized and timed to the sample. L/R switch tabs |
| Games | Quick games in one app: **Solitaire** (Klondike), **Sudoku**, **Mines**, **Word guess** (a daily five-letter word) and **Bricks** (a brick breaker). The list shows how each game is going; the top screen describes the selected one with its statistics. Every game saves itself when you leave, press HOME or close the lid. See [Games](#games) |

**Today at a glance:** the launcher's top screen shows the clock, then a short summary of your day: a running focus session or timer, the next alarm (within a day, with how long until it), today's next events (or tomorrow's first), to-dos due today or overdue, what's left of this month's budget (if you set one), daily habits still to do, a countdown within a week and a nudge when today's journal entry isn't written yet. Only things with something to say get a row, and the four most important are shown (the clock grows back when there are fewer). The selected app sits in a strip below it with the usual X Actions / A Open. It refreshes when you come back from an app and every minute, and stays hidden while Folio is locked. Settings → *Today on home screen* turns it off for the big clock and app card.

**Find** (launcher, or Y) searches tasks, contacts, notes, events, countdowns and habits at once (tap a result to see it on top, double tap or A to open it).

**Quick actions:** hold an app on the launcher (or press X on it) for shortcuts into it: New alarm, Nightstand, start a 5-minute timer or a focus session, start/stop the stopwatch, new contact or *Share my card*, new note or scribble, new event, task, countdown or habit, record a memo, a level mode, Appearance or Lock now, write today's journal entry, a new list or your last one, add an expense, a tip calculator or unit converter, start sharing over Wi-Fi, a new login or *Generate a password* (no Passwords password needed: the generator stores nothing), show 2FA codes or add an account, scan a QR code, or continue Solitaire. Actions for Passwords, 2FA Codes and protected Journal/Expenses ask for that app's password first. Slide onto one and let go, or tap it; B or a tap elsewhere closes the menu.

**Calculator modes:** tap **Modes** (inside a mode, L/R also switch). Tap a field (or highlight it with the D-Pad and press A) and type with the keypad; the first digit replaces the old value, A or **Next** moves on, ± makes a number negative, **Reset** restores the mode's defaults. Results show on the top screen; the mode and values are remembered.

**Rearranging apps:** choose *Rearrange apps* in that menu. The apps wobble; drag one by its icon to a new place (hold it at a side of the screen, or press L/R, for another page), or pick it up with A, move it with the D-Pad and put it down with A (B puts it back). Y or *Reset order* restores the default order (page 1: Calendar, To-Do, Notes, Lists, Clock, Timer, Calculator, Contacts, Journal, Expenses, Passwords, 2FA Codes; page 2: Habits, Countdowns, Stopwatch, Voice, QR Scanner, Transfer, Beam, Level, Tuner, Games, Settings); B, START or Done finish. The order is kept in `launcher.json`.

## Beam

Beam moves items between devices. Open **Beam** and choose **Receive** (or the
tile's *Receive* quick action) on the receiving side; on the sending side choose
**Send…**, a kind and an item, or hold an item in Notes, Contacts, Calendar, Lists or
To-Do (or press Y) and choose **Share…**. That one sheet lists every way to share it:
the three ways to beam below, and *Show as QR code* for a phone (not for scribbles, which
have no text; see [QR codes](#qr-codes)). Then pick how:

- **Nearby 3DS (wireless)**: local wireless, no router needed. The sender's top screen
  shows a 6-digit code; the receiver types it. The code is the local network's
  passphrase (so a 3DS without it can't even join, and the link is encrypted with it)
  and is also checked both ways in a handshake (HMAC-SHA256 of fresh nonces with a key
  derived from the code), so only the intended receiver connects. The receiver sees the
  sender's console name. Networks use local-WLAN communication ID `0x0F7C3A42`
  (Folio's title unique ID `0xF7C3A` and `B`).
- **Infrared (3DS)**: point the backs of the two consoles at each other about 10 cm
  (4 in) apart (the infrared window is on the back edge). No code: the range is a
  few centimetres. The receiver still has to accept.
- **Infrared (Palm)**: **Experimental: written from the IrDA specs and Palm OS's own
  beaming code, needs a real Palm to test.** Beams with Palm OS's Exchange Manager
  (IrDA at 9600 baud: IrLAP, IrLMP with IAS, TinyTP, IrOBEX). To a Palm, a contact goes
  as a vCard 2.1 (Address), an event as a vCalendar 1.0 VEVENT (Date Book), a to-do as a
  VTODO (To Do List), a note or list as a memo (Memo Pad, cut to 4 KB). From a Palm,
  Folio takes vCards (2.1 and 3.0), VEVENTs, VTODOs, memos and "Beam Category" bundles.
  On the Palm, turn on *Prefs ▸ General ▸ Beam Receive* to receive; beam with *Menu ▸
  Record ▸ Beam …* in each app. A Palm can't wait for a person, so it hears "received"
  as soon as the item arrives; you still accept or decline on the 3DS. A group goes to
  a Palm in one beam, the way a Palm beams a category: contacts and memos as a MIME
  multipart (one record a part), events and to-dos as one vCalendar; at most 100 items
  and 64 KB. Scribbles in a group stay behind (the Note Pad takes one drawing a beam:
  share each from Notes).

**Several at once.** In Beam's **Send…**, the first rows of each kind send a whole group:
*All notes* and *Notes in* each category, *All contacts*, *All events* and *Coming up*,
*All to-dos* and *To-dos not done*, *All lists*. To another Folio they travel as one
bundle (one offer: the receiver sees them all, "Accept all 12 contacts from Ada?", and
accepts or declines them together); at most 200 items and 512 KB, so a group of large
scribbles may need splitting. A Folio from before bundles says it needs updating.

**Receiving is always explicit.** Nothing listens until you choose a way to receive,
and it stops when you leave the screen, at the HOME Menu, on sleep and when Folio
closes. Every incoming item is previewed ("Accept “Groceries” (a list, 12 items) from
Ada?"; a group lists its names) and added as a new item; nothing you have is ever
overwritten. An item may be at most 64 KB, a group at most 200 items and 512 KB, a
session at most 20 sends, and all text is checked (valid UTF-8, no control characters,
length limits per field, dates and numbers in range). Voice memos, the Journal, Expenses
and anything password-protected are never offered.

The Folio-to-Folio protocol: frames `FB`, version, type, flags, session, sequence,
length, payload, CRC-32; the payload is the item in the same JSON the stores write (a
group: kind 6, `FBN1` then each item's JSON after its 4-byte length). The
sender drives (Hello/HelloAck with version negotiation and the code check, Offer, Data
chunks each acknowledged and resent until they are, Ask until the receiver's user
answers, Bye); either side can cancel, and both time out. Over infrared each frame is
wrapped in IrDA SIR framing (BOF/EOF, escapes, CRC-16) at 96 kbps, since the 3DS's
`ir:u` service sends raw bytes. The protocol layers are in `source/beam/` with no 3DS
dependencies, tested on the PC (`tests/beam_test.cpp`, `tests/palm_test.cpp`) with lossy
loopbacks; the 3DS parts (`IrPort`, `Uds`, `Session`) run on a worker thread.

## Editing text

Every text field has an **Edit** button beside Done (✓): *Select…*, *Select word*, *Select
all*, *Paste*, *Undo* and *Redo*. Selecting swaps the keyboard for a panel: drag on it like a
touchpad (or use the D-Pad; L + D-Pad moves by word) to move the end of the selection, which
is highlighted on the top screen, then **Cut** (X), **Copy** (Y), **Paste** or **Delete**; B or
*Back to typing* returns to the keyboard. L + D-Pad while typing starts selecting from the
cursor (L on its own is still Shift). Undo takes back one burst of typing or deleting at a
time (up to 40 steps).

**Shake to undo:** shake the console a couple of times back and forth while typing and Folio
asks "Undo typing?" (Undo / Cancel). Tilting, walking or putting the console down doesn't
count. Turn it off in Settings (*Shake to undo*). The accelerometer is only on while an editor
is open.

**The clipboard** is shared by all of Folio and kept in memory only: never written to the SD
card, and emptied when Folio closes or locks. **Copy** in a login (or X) and in the password
generator (or Y) copies the password as a *secret*: it is cleared from the clipboard 60
seconds later (wiped from memory, like every other secret), and text pasted from it is never
learned into word suggestions. Text copied from a Passwords or 2FA Codes field counts as a
secret too. The password screens (Passwords and 2FA Codes, and setting or checking Folio's
lock) show **Paste** while the clipboard has something.

## Handwriting

Every text field can take handwriting instead of the keyboard: tap the pen button next to
the ✕ (Cancel) at the top left to switch, and the keyboard button to switch back
(Folio remembers your choice). There is no special alphabet
to learn. Write words the way you normally print them, capitals or lowercase, in any
stroke order, dotting i's and crossing t's whenever you like.

- Pause briefly after a word and it becomes text (with a space before it when needed).
  Space and Enter do it right away.
- Other readings of the last word appear in the bar at the top; tap one to fix it (or
  pick it with the Circle Pad and A). Folio then
  remembers how you write the misread letters, and the word itself.
- Del (or B) removes the last stroke while there is ink, otherwise a character. Space and
  Enter are Y and X.
- Letters should be separate: joined-up cursive isn't recognized.

Recognition runs on the console: letter shapes are matched as point clouds, then whole
words are read with an English dictionary (SCOWL, see `romfs/words-LICENSE.txt`) plus
the words you use. The letter shapes are hand-made ones (`tools/gen_glyphs.py`) plus the
commonest ways 40 people wrote each character in the UJI Pen Characters dataset
(`tools/gen_uji.sh`, which can also write the dataset's 20 other writers as test files). What it learns is kept in `handwriting.json`, encrypted along with the
rest of your data when encryption is on. Words can be any size and needn't sit on the
guide lines: the writing size and baseline are found from the ink.

**Handwriting samples** (Settings > Advanced) collects real handwriting from several people
to tune the recognizer. Each writer picks their name or adds a new one (with handedness,
optional), then writes a 93-prompt session, most valuable first: the commonest words
(covering every lowercase letter in the first 26), then capitals, digits, punctuation
(`. , ' ! ? - : @ & ( ) / + =`) and short phrases, with extra words after. Progress is shown
and anyone can stop with B and resume later. Each writer's ink goes to
`hw-samples/<name>.txt` in the Folio folder (not encrypted): a header line
`# hw-samples writer=Sam hand=left next=12`, then one line per sample,
`word<TAB>x,y x,y|x,y ...<TAB>t t|t ...` (pad pixels, strokes split by `|`; the optional
last field is each point's time in ms since the first touch). Score the recognizer on a PC
with `HWSAMPLES=path` (a file, a folder of them, or several joined by `:`) and the
handwriting test binary built by `tools/test.sh`; older one-file `hw-samples.txt` recordings
still score the same way.

## Passwords and 2FA Codes

**Read the warning first** (it is shown on first use and from each app's menu). This is a
hobby app on a games console, written without a security review and not tested the way a
real password manager is. The 3DS has no secure storage for secrets, its operating system has
known public exploits, and someone with the console or its SD card can copy the files and try
passwords offline as fast as their computer allows. Use it for **low-stakes accounts**, keep
another copy of anything that matters, and don't keep the only copy of an important password
or your only second factor here.

**Two layers.** Passwords and 2FA Codes each have their **own password**, separate from each
other and from the screen lock (use different ones). It is asked every time the app opens.
A key is made from it with PBKDF2-SHA256 (a random 16-byte salt and 20,000 iterations, about a
second on an Old 3DS; both are in the file's header) and the app's data is sealed with
AES-256-GCM, a fresh nonce on every save, the header bound to it, so a wrong password or a
changed byte is refused. That is the **inner layer** (`passwords.vault`, `codes.vault`). If
Folio's screen lock and data encryption are on, Folio's own encryption is added **on top**
(the outer layer), like every other private file. The protection depends mainly on the app's
password: choose a long one (a passphrase of 5+ words from the generator is good). Folio's
lock and encryption add a second layer and are recommended. Changing Folio's lock or turning
encryption on/off only adds, removes or re-wraps the outer layer: it never needs the apps'
passwords. **If you forget an app's password, what's inside can't be recovered by anyone**;
*Forgot the password?* on its unlock screen deletes everything in that app (after two
confirmations) so you can start over. Wrong passwords are throttled per app (after 5, a wait
of 30 s that doubles), and the count survives restarts.

While an app is open its key and the decrypted entries are in memory only. They are wiped
when you leave the app, when Folio closes, when the console sleeps or goes to the HOME Menu,
and after **2 minutes without a tap or button press** (whatever is on screen: menus, dialogs
and editors over the app close too), after which it asks for the password again. Each app's
menu has *Change the password* (re-encrypts with a new salt) and *Lock now*.

**What wiping covers.** Every block of memory Folio's code frees is overwritten with zeros
first: Folio replaces C++'s `new`/`delete`, and the JSON library (jansson) gets a zeroing
allocator, so the copies made while decrypting, parsing, saving (on the background writer
too), typing, sorting or growing a buffer are gone once they are freed. What is still in use
when an app locks is wiped there and then: the key, the entries (titles, usernames,
passwords, websites, notes, 2FA secrets and codes, a protected journal's entries and
expenses), the search text, the text editor's and keyboard's buffers, the password screens
(an app's password, and Folio's PIN, pattern or password on the lock screen), the
generator's password, and the text buffers a revealed password was drawn from (they hold
glyph numbers, not characters, but those map back to the characters). Secrets are kept in a
string type that also clears the few bytes short strings keep inside the object.
**What it can't promise:** short-lived copies on the stack (local variables; overwritten
soon but not zeroed), copies inside code Folio doesn't control (mbedtls wipes its own key
material, but the system, the graphics driver's buffers and the screen image itself keep
what was last drawn until it is drawn over), and anything read while an app is open by
someone or something with access to the console's memory. The 3DS has no swap file, so
nothing is written out to the SD card. Zeroing makes freeing memory a little slower
(on a PC, parsing and writing a large JSON file took about a fifth longer). Passwords, 2FA codes and secrets never
appear in Find, on the home screen (Today at a glance), on the Transfer pages or in the trace
log; backups copy the encrypted files as they are. Fields typed in these apps (and in a
protected Journal or Expenses) are never learned into word suggestions or handwriting.

**Password generator** (Passwords' menu, its unlock screen, a login's password, or the
launcher's *Generate a password* without unlocking anything): *Random* (8–64 characters; letters,
digits, symbols; optionally without look-alikes `I l 1 | O 0 o`) or *Passphrase* (3–10 words,
5 by default, from the [EFF large wordlist](https://www.eff.org/dice) of 7,776 words, with a
space, `-`, `.`, `_` or nothing between them, optional capitals and an optional digit or
symbol). It uses the console's secure random numbers (`PS_GenerateRandomBytes`) with rejection
sampling, so every character and word is equally likely, shows the strength in bits of entropy
(under 45 weak, 45–60 fair, 60–80 good, 80+ strong), and *Generate again* (X) is one tap.
It keeps only its options; nothing it makes is saved unless you put it in a login.
The wordlist (`romfs/eff_large_wordlist.txt`) is by the Electronic Frontier Foundation,
CC BY 3.0 US; see `romfs/eff_large_wordlist-LICENSE.txt`.

**2FA codes depend on the clock.** The 3DS doesn't set its clock from the network, so it
drifts; codes change every 30 seconds and are wrong if the clock is off by more than about
30 seconds. Folio turns the 3DS clock into UTC using **the time zone set in Folio (Settings),
which must be the zone the 3DS clock is set to, daylight saving included** (fix it when DST
starts or ends). The app shows the UTC time it uses: compare it with a phone's. *Clock
correction* (menu, or tap the time) adds or takes away seconds for codes only (saved, shown
on screen when it isn't zero). Never rely on the 3DS as your only second factor: keep each
account's recovery codes somewhere else. *Add → Scan QR code* reads the setup page's code
(only while 2FA Codes is unlocked) and shows the website, account and settings for a yes or
no before anything is saved; anything other than an `otpauth://` link or a Google
Authenticator export (`otpauth-migration://`, several accounts at once) is refused.
*Export to phone (QR)* (an account's menu) warns first, then shows the account as a QR code
for a phone's authenticator app: hidden until you tap Show, hidden again after a minute,
and gone when 2FA Codes locks.

**Journal and Expenses** can have their own password too (opt-in: SELECT in Journal, or
Journal's entry menu, and Expenses' menu: *Protect with a password*; later *Change the
password* or *Remove password protection*). Protecting writes `journal.vault` /
`expenses.vault`, reads it back, and only then removes the plain file (removing protection
does the reverse), so a failure never leaves you with neither. While protected and locked
nothing of them is in memory: Find leaves the journal out, the home screen hides the journal
nudge and the budget row, the Transfer pages say *Protected with its own password on the 3DS*
(the backup `.tar` holds the encrypted file), quick actions ask for the password first, and
the CSV export is only offered inside the unlocked app.

## QR codes

**Scanning** uses the outer camera (400×240, about 15 frames a second) with a live preview
on the top screen: hold the code 10–20 cm away, inside the corners, in good light; it reads
by itself and plays a sound. Frames are decoded on a separate thread while the preview keeps
moving; frames that arrive while it is busy are only shown. The camera runs only while the
scanner is open and stops on the HOME Menu, sleep and when Folio closes. Camera frames, the
decoded text and anything parsed from it are wiped from memory once you leave the result;
**there is no scan history**. Codes come from strangers, so the text is cleaned before it is
shown (UTF-8 or Latin-1 only, control, bidirectional and zero-width characters removed,
4,000 characters at most), and a link is only opened, in the console's Internet Browser, when
you tap **Open in Internet Browser** (the browser is old: sites that need modern TLS won't load).

*On an Old 3DS / 2DS* decoding shares the processor with the screen, so expect a code to be
read within about a second of holding it still; on a New 3DS it runs on a core of its own.
Small, blurry or dim codes take longer or need more light; a phone screen at full
brightness works well.

**Showing a code** (*Share… ▸ Show as QR code* in the menus of Contacts, Calendar events,
Notes, Lists and To-Do, and *Make a QR code* in the QR Scanner) draws it big on the top screen,
black on white even in the dark theme, with the 3D turned off and the screens at full
brightness until you leave. Scan it from 15–30 cm. Contacts are vCard 3.0, events an
iCalendar `VEVENT` (in UTC when Folio knows your time zone; all-day events, the simple
repeats and the notes come along), notes and to-dos plain text (a note that is only a link
becomes the link), lists one `☐ item` per line, Wi-Fi networks the `WIFI:` format phones
join from. Codes are kept readable on the 3DS screen (at least 2 pixels a module, so at most
about 850 letters); when something is longer Folio offers to leave out the notes (or
checked items, or the address), or says it's too long. Passwords and protected
Journal/Expenses are never offered.

QR decoding is by [quirc](https://github.com/dlbeer/quirc) (ISC licence, Daniel Beer and
contributors; `source/third_party/quirc/`) and encoding by Project Nayuki's
[QR Code generator](https://www.nayuki.io/page/qr-code-generator-library) (MIT licence;
`source/third_party/qrcodegen/`); each folder has its licence and a note of the exact
version used.

## Voice memos

Recording is unchanged by compression: the microphone's samples (mono, 16-bit, 10.9 kHz)
go into memory and are saved as a `.wav` the moment you stop, so nothing can be lost to a
slow encoder. Then a background worker at the lowest priority compresses the memo:

- **Codec:** Opus (libopus), speech mode, resampled by exactly 11/10 to 12 kHz (the mic
  hears nothing above 5.4 kHz anyway), 20 ms frames, ~16 kbps VBR, encoder complexity 1, in a
  standard Ogg Opus file (`memos/<id>.opus`) that phones, browsers and VLC play. About
  80–110 KB a minute instead of 1.3 MB (12–16x smaller; quiet pauses cost less).
- **Safe:** it writes `<id>.opus.part`, decodes all of it again to check it, renames it and
  only then deletes the `.wav`. Closing Folio, deleting the memo, re-encrypting or restoring
  a backup part-way leaves the `.wav` (compressing starts over next time Voice opens).
  With data encryption on, the Ogg bytes are encrypted (same PKV1 blocks as before), never
  the other way round.
- **Old 3DS:** encoding a minute of speech takes about 86 ms on a fast PC core; scaling by
  ~300x for a 268 MHz ARM11 without SIMD (a deliberately pessimistic factor) gives roughly
  25–30 s of processor time per minute of audio, i.e. well under real time but not by a
  safe enough margin to do while recording; hence afterwards, in the background. A
  10-minute memo may take several minutes to compress (it only gets time the screen
  doesn't need), and the top screen shows *Compressing NN%*.
- **Playing** a compressed memo starts at once: it is decoded (about 17 ms per minute on the
  PC, so a few seconds per minute on an Old 3DS) on a thread below the UI while it plays,
  the part you're listening to (or scrubbing to) first. If you jump past what's decoded,
  it says *Loading…* for a moment. Scrubbing and skipping work as before.
- **Old memos** (recorded before this) play as they are. *Options (Y) ▸ Compress old
  memos…* says how much space they take and roughly what they'd take, compresses them in
  the background after you confirm, and reports the space saved.
- **Transfer** offers each compressed memo as its `.opus` (small) and as a `.wav` made on
  the fly (12 kHz, plays anywhere); memos not compressed yet download as `.wav`.
- Backups and the Transfer `.tar` include `.opus` files.

## Games

The Games app (page 2 of the launcher) lists the games. Tap one to see it on the top
screen and tap again (or press A) to play; B goes back. Each game keeps its own save,
`sdmc:/3ds/Folio/games/<game>.json`, with the game in progress and its statistics (in
backups too). Hold the Games tile for *Continue Solitaire*.

### Solitaire

Klondike: build the four suits up from ace to king on the foundations (top right),
moving cards down the seven columns in alternating colours; only a king goes into an
empty column. Turn 1 or 3 cards from the stock (*Menu*), as many passes as you like.

- **Touch:** drag a card, or a run of cards, onto another pile (the place it will land
  lights up). Tap a card to send it where it fits best: a foundation first, else a column.
  Hold a card to send it up to its foundation. Tap the stock to turn cards; once it's
  empty, tap its place to turn the waste back over.
- **Buttons:** the D-Pad (or Circle Pad) moves a cursor between piles; up and down in a
  column choose how many cards to take. A picks them up and puts them down (A on the same
  pile, or B, puts them back), X sends the card to its best place, Y turns the stock,
  L undoes, R finishes the game, SELECT opens the menu.
- **Undo** (L or *Undo*) goes back as far as you like, up to the last 200 steps, which are
  saved with the game.
- **Finishing:** once every card is face up and the rest can be played out, it plays
  itself to the end (also *Finish*, or R).
- **Score:** +10 a card to a foundation, +5 from the waste to a column, +5 for turning a
  card over, -15 from a foundation back down, -100 each pass through the stock (-20 when
  turning 3), and a time bonus when you win. The top screen shows the time, moves, score,
  the card in hand (big), games won and played, the best time and score, and your
  winning streak. A game left unfinished for a new deal counts as lost.
- **Saving:** the game is saved when you leave, on HOME, sleep and exit, and every
  half minute while you play; it's there next time, undo history included.

### Bricks

A brick breaker on the top screen. Knock out every breakable brick to clear a level; 15
original levels (Sunrise, Checkers, Staircase, Lantern, Picket fence, Grin, Gate, Tide,
Heart, Spiral, Fuse, Fortress, Columns, Hourglass, Confetti), then they come round again a
little faster.

- **Moving:** the Circle Pad or D-Pad (the paddle speeds up as you hold it), or slide the
  stylus anywhere on the bottom screen: the paddle follows your finger, the screen's width
  spread across the field. **A** or a tap launches the ball. Where the ball lands on the
  paddle sets its angle: straight up in the middle, steeper towards the ends.
- **Bricks:** coloured ones break at once; slate ones with rivets take two hits; steel
  ones never break; dark bombs blow up their neighbours (and set off other bombs).
- **Capsules** sometimes fall from broken bricks; catch them with the paddle. *Wide*
  (arrows: a longer paddle for 15 s), *Multi* (three dots: two more balls), *Slow*
  (hourglass: a slower ball for 10 s), *Catch* (cup: the ball sticks to the paddle until
  you press A, or 3 s; 15 s), *Life* (heart: one more life, up to 9). The bottom screen
  shows what's active and how long it lasts.
- **Pause:** START, SELECT, the pause button, or B while the ball is moving. The pause menu
  has Resume, New game and High scores; B there leaves. Nothing is lost by leaving: the game
  (level, bricks, score, lives) is kept and carries on next time with a fresh serve, also
  after the HOME Menu or closing the lid (it comes back paused).
- **High scores:** the top five (score, level reached, date), games played and the
  furthest level, in `games/bricks.json`.

The physics run at a fixed 120 steps a second whatever the frame rate, and the ball is
swept against the walls, bricks and paddle each step, so it never passes through a brick
at any speed; a ball circling off walls and steel without hitting anything useful gets a
small nudge. The rules are in `source/games/BricksLogic.cpp` and tested on the PC
(`tests/bricks_test.cpp`: collisions at corners and edges, 400 random shots up to 35 000
px/s with no tunnelling, paddle angles, power-ups, every level clearable, saves, and
replays: the same seed and input give the same game).

### Word guess

Find a hidden five-letter word in six tries. Every guess must be a word; its letters are
then marked on the top screen as **right place** (filled, with a bar under the letter),
**in the word elsewhere** (filled, with a notch in the corner) or **not in the word**
(grey). Repeated letters count: only as many of a letter are marked as the word has, right
places first. The marks don't depend on colour, and *… ▸ High-contrast colours* switches
the tiles to orange and blue. A guess that isn't in the word list shakes and uses no try.

- **Daily:** one word a day, the same for everyone on that date (the day number picks it
  from a fixed shuffled list), with a countdown to the next. **Practice:** a new random
  word whenever you like (*New word* once one is done; *… ▸ Give up* counts as a loss).
- **Typing:** the bottom-screen keyboard (its keys take the marks of the letters guessed),
  or **Write**: write the letters on the pad, one at a time or the whole word, and Folio's
  handwriting recognizer reads them (letters only; a whole word written at once prefers a
  reading that is in the word list).
- **Buttons:** D-Pad / Circle Pad move on the keyboard, A presses a key, Y deletes,
  X or START enters the guess, L / R Daily / Practice, SELECT statistics, B leaves.
- **Statistics** (Stats or SELECT, on the top screen, and by themselves after each game),
  separately for Daily and Practice: games played, win %, current and best streak (Daily:
  on consecutive days), and a bar chart of wins by number of guesses.
- Both games in progress (including a half-typed row), the stats and the options are saved
  in `sdmc:/3ds/Folio/games/wordguess.json` after every guess, when leaving, and on HOME,
  sleep and exit.
- **Words:** `source/games/WordGuessWords.inc`, made by `tools/gen_words5.py` from the word
  list Folio already ships (`romfs/words.txt`, SCOWL / Hunspell en_US, so covered by the
  SCOWL notice in `romfs/words-LICENSE.txt`): about 5,100 accepted guesses (every five-letter
  word in it, minus words that are only names and a blocklist of slurs and vulgar words)
  and about 860 answers, the common ones (those also in the EFF large wordlist, CC BY 3.0
  US), without plain plurals and past tenses and a few words that make poor answers. The
  tool reads only those files (and, to spot names, the system's Hunspell `en_US.dic` when
  installed); re-running it gives the same file. The answer order is part of the game:
  don't change the tool's seed.

### Sudoku

Puzzles are made on the console, each with exactly one solution, in three difficulties graded by the
techniques a person needs: **Easy** (about 36 clues, singles only), **Medium** (also locked candidates,
naked and hidden pairs) and **Hard** (also X-wing, swordfish or XY-wing; never trial and error).
Tap a cell, then a number; **Pencil** (Y) writes small pencil marks instead, and placing a number clears
it from the marks around. **Erase** (X), **Undo** (L) and **Hint** (R: fills the selected cell, or a cell
that has only one possibility). **Write** lets you write the number on the grid with the stylus
(Folio's handwriting recognizer reads it; a tap still selects a cell). With buttons: the D-Pad moves and
A opens a number picker. The top screen shows the time, mistakes, hints, best time (puzzles solved without
hints) and the selected cell's pencil marks, plus how many of each number are left. SELECT opens the menu:
a new puzzle, restart, and whether to show conflicts and mistakes in red. The game in progress is kept in
`games/sudoku.json`.

### Mines

Dig every safe cell of a minefield; a number tells how many of the eight cells around it hide a mine.
Beginner (9×9, 10 mines), Intermediate (16×16, 40) and Large (24×16, 72). The first dig is always safe
and opens an area. Tap to dig, hold to flag (or hold L while tapping, or switch the Dig/Flag control,
R); tap a number whose flags are all in place to dig the cells around it. Bigger fields scroll (drag
them); the top screen shows the whole field with the part on the touch screen outlined, the mines left,
the time, the best time and games won. Buttons: D-Pad cursor, A dig, X flag, Y dig around a number,
SELECT new game. Kept in `games/mines.json`.

## Privacy and security

- **Password lock** (Settings): a PIN, a 3×3 pattern or a password typed on the full
  keyboard (never learned into word suggestions), stored only as a salted
  PBKDF2-SHA256 hash. Locks at start, from the launcher (Lock or SELECT), and after
  sleep or the HOME menu (delay is configurable). Wrong guesses are throttled.
  *Lock when lid closes* (off by default) locks as soon as the lid shuts, however short
  the sleep, and also while the nightstand keeps the console awake with the lid closed
  (Folio watches the lid with `PTMU_GetShellState`).
- **Data encryption** is optional and lives in Settings → Advanced. It encrypts tasks,
  contacts, notes, scribbles, events, countdowns, habits, voice memos, journal, lists, expenses and learned handwriting with AES-256-GCM, using a key derived from your
  lock. **If you forget your PIN, pattern or password, that data cannot be recovered.** A short PIN
  can be brute-forced by someone who copies the SD card, so use a long password if it matters.
  Settings, alarms, timers, exported `.vcf` files and Expenses' CSV exports (`exports/`) are never encrypted.
  Passwords and 2FA Codes are always encrypted with their own password, whatever this setting
  says (see above); with it on they get this layer as well.
- **The camera** is only on while a QR scanner is open (QR Scanner, or 2FA Codes' *Scan QR
  code*), never records or saves anything, and is switched off on the HOME Menu and sleep.
- **Wi-Fi transfer** is off when the Transfer screen opens; you start it (or use the "Start sharing"
  quick action), and it only runs while the screen is open: leaving it, the HOME Menu,
  sleep and closing Folio all stop it. A browser must type the 6-digit code shown on the 3DS
  (new every time sharing starts; wrong guesses are throttled: after 4, a wait of 30 s that
  doubles each time) to get a session cookie, and requests must use the console's IP address.
  The Transfer screen's QR code holds the address with the code (`/pair?code=…`), checked and
  throttled the same way; Folio answers it with a redirect to `/` (and `Referrer-Policy:
  no-referrer`) so the code doesn't stay in the address bar. Anyone who can see the QR code
  can connect, just as with the typed code.
  Everything goes over **HTTPS** (TLS 1.2, ECDHE-ECDSA with ChaCha20-Poly1305 or AES-GCM):
  the code, the cookie (`Secure`, `HttpOnly`, `SameSite=Strict`) and your data are encrypted
  on the network. It listens on port 443 (8443 if 443 can't be had); the plain-HTTP port
  (80, or 8080) only redirects to the `https://` address. The certificate is made by the 3DS
  itself (a P-256 key made once and kept in `transfer-tls.pem` in the data folder, encrypted
  when data encryption is on; the certificate names the console's IP address and is re-issued
  with the same key when the address changes, and every two years or so). It is not left in
  backups. Because no authority vouches for it, the browser warns the first time: check that
  the fingerprint it shows starts with the one on the 3DS screen (*Encrypted · certificate
  AB 12 CD 34 …*, the start of its SHA-256 fingerprint), then go on. In Chrome on Android,
  tap *Advanced* → *Proceed to 192.168.x.x (unsafe)*; to see the fingerprint, tap the
  "Not secure" label left of the address, then the connection details and the certificate
  (*SHA-256 Fingerprint*; the wording varies between versions). Chrome on a computer: that
  label → *Certificate is not valid* → *SHA-256 Fingerprint*. Firefox: *Advanced* → *View
  Certificate* → *Fingerprints*, *SHA-256* (with colons). Firefox remembers the exception for
  good, Chrome for about a week; both ask again if the certificate changes (a new address, or
  X on the Transfer screen, which makes a new key and certificate). The backup
  download is the same set of files a backup copies (encrypted files stay encrypted); unpack
  it into `sdmc:/3ds/Folio/backups/` to restore it from Settings.
  Requests are capped at 64 KB, except an import (`POST /import`): up to 4 MB, and only
  once Folio has seen its head and checked it (right address, a signed-in browser, posted
  from Folio's own page; one at a time, and only if there's memory for it), before any of
  the file is taken. An import is read card by card (contact photos are dropped first),
  shown, and kept in memory until the same browser says what to add (up to 2,000 entries
  a file); duplicates (same name and a shared phone or email; same title and time; same
  to-do and due date) start unticked. vCard 2.1/3.0/4.0, iCalendar and vCalendar 1.0 are
  read by the same code as Palm beams (`beam/PalmFormats`). Voice memos download as their
  `.opus` file or as WAV (decoded as it goes), read and decrypted a block at a time (a
  10-minute memo never sits in memory whole). Search
  uses Find's search plus lists and expenses, and never looks in a Journal or Expenses
  that has its own password.
- **Beam** only listens while you have chosen to receive, shows every item before it is
  added, and needs the sender's 6-digit code over local wireless (it also encrypts the
  link). The code is short, so someone recording the radio could guess it offline
  afterwards: beam nothing secret. Infrared has no code (its range is a few centimetres).
  Nothing private (Journal, Expenses, passwords) can be beamed.
- **Backups** (Settings → Backup & restore) copy everything (settings, alarms, tasks, contacts,
  notes, scribbles, events, countdowns, habits, voice memos, journal, lists, expenses, learned handwriting,
  and the `.vault` files of Passwords, 2FA Codes and protected Journal/Expenses, still encrypted) to
  `sdmc:/3ds/Folio/backups/<date_time>/`. Encrypted files stay encrypted. Restoring
  makes a safety backup first, then closes Folio so it reloads cleanly.

All data lives in `sdmc:/3ds/Folio/` as JSON (scribbles as small binary files, voice
memos as `.opus`, or `.wav` until they're compressed). Writes are atomic, so a crash or dead battery can't leave a half-written file.
`trace.txt` there is a small diagnostic log (app start and close, kept under
16 KB) for finding where a hang happens; it's safe to delete.

## Text

Folio draws text with its own copy of Noto Sans (in `romfs/font/`, five sizes so text
stays sharp at any size, the two largest only for big numbers and headings; SIL Open Font License, see `romfs/font/LICENSE.txt`). The 3DS
system font is only used for the button icons, so text looks the same on a console and in
emulators that lack the system font. `tools/make_fonts.sh` rebuilds the fonts.

## License

Folio's own code is under the MIT License (see `LICENSE`). The libraries, fonts, word lists
and handwriting data built into it keep their own licenses, listed below; their notices must
stay with any copy.

Folio is an unofficial, fan-made app. It is not affiliated with, endorsed or sponsored by
Nintendo or by the owners of the Palm brand. Nintendo 3DS is a trademark of Nintendo; Palm
is a trademark of its respective owner.

## Open-source credits

Settings → About Folio → Open-source credits lists everything built into Folio, with each
full license text (in `romfs/licenses/`, `romfs/font/LICENSE.txt` and the word-list license
files): libctru, citro3d and citro2d (zlib), Jansson (MIT), Mbed TLS (Apache-2.0), Opus
(BSD-3-Clause; libopus 1.4 from devkitPro's portlibs, for voice memos), quirc (ISC) and
the QR Code generator library (MIT) for QR codes, Newlib
(BSD-style notices), Noto Sans (SIL OFL 1.1), the SCOWL/Hunspell word list, the EFF large
wordlist (CC BY 3.0 US), and letter shapes from the UJI Pen Characters (Version 2) dataset
by F. Prat, M. J. Castro, D. Llorens, A. Marzal and J. M. Vilar (CC BY 4.0, UCI Machine
Learning Repository, doi:10.24432/C5FG8S; picked by `tools/hw_templates.cpp`). The list is
in `source/core/Credits.cpp`; add new libraries there.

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
Folio was called PocketOS until December 2026: on first launch it moves any data from
`sdmc:/3ds/PocketOS/` into `sdmc:/3ds/Folio/` (the old `.3dsx` is left behind and can be deleted).
Sound needs `sdmc:/3ds/dspfirm.cdc` (dump it with DSP1).

### Installable .cia (optional)

    ./build.sh cia      # builds Folio.3dsx and Folio.cia

This packages a HOME Menu app with the icon (`icon.png`), the banner and its chime
(`meta/banner.png`, `meta/banner.wav`) and the settings in `meta/cia.rsf`.
The packaging tools aren't in the devkitPro image: on first use `build.sh` runs
`tools/get_cia_tools.sh`, which downloads pinned releases of `makerom`
([Project_CTR](https://github.com/3DSGuy/Project_CTR)) and `bannertool`
([diasurgical/bannertool](https://github.com/diasurgical/bannertool)), checks their
SHA-256 sums and puts them in `tools/bin/` (gitignored; Linux x86_64; no root).
`tools/make_art.py` regenerates the icon, banner and banner chime (needs Pillow).

Installing with FBI (needs custom firmware, e.g. Luma3DS):

1. Copy `Folio.cia` anywhere on the SD card, e.g. `sdmc:/cias/`.
2. Open FBI, choose **SD**, go to the file, choose **Install CIA**
   (or **Install and delete CIA**) and confirm.
3. Back on the HOME Menu, Folio appears with its icon and banner.

The CIA keeps its data in the same `sdmc:/3ds/Folio/` folder as the `.3dsx`, so both can be
installed side by side and see the same notes, contacts and settings. To update, install a
newer `Folio.cia` over the old one; your data is untouched.

To uninstall: in FBI choose **Titles**, pick **Folio** (title ID `000400000F7C3A00`) and
**Delete Title**, or use System Settings > Data Management > Nintendo 3DS > Software.
Uninstalling leaves `sdmc:/3ds/Folio/`, so delete that folder too if you want your data gone.

### Screenshots and debugging

`tools/shot.sh out.png <scene>[/flags] [seconds]` builds a debug copy that opens a scene
at startup, screenshots the emulator, closes it and rebuilds the normal app. Scenes are
app names (`calendar`, `to-do`...) or `editor`, `dialog`, `pin`, `pattern`, `password` (`/setup` for the new-lock screen), `scribble`,
`find`, `advanced`, `selftest` (crypto checks, including RFC 6238 vectors and the app-vault format), `backuptest`, `hand` (handwriting pad), `transfer`,
`passwords`, `codes` (2FA Codes), `sudoku` (`/demo` a game under way with pencil marks, `/write` Write mode with ink on the grid), `mines` (`/demo` a field with flags), `generator` (`/phrase` for passphrases). For Passwords and 2FA Codes, `/demo` opens them
without a password with FAKE sample entries that are never saved; `/warning`, `/setup` and `/unlock` show those screens
instead, `/detail` opens a login and `/reveal` shows its password.
`beam` (with `/sheet`, `/udssend`, `/code`, `/wait`, `/accept`, `/ir` or `/palm`: Beam screens with a pretend peer).
System checks: `/mute` reads the volume slider as zero (with `clock`: an alarm that's on, and the notice), `/volumetoast`
shows the silent-alarm toast (`/holdtoast` keeps a long toast up), `/lowbattery` acts as if the battery were low and
unplugged (the backup question), `/dayfirst` shows dates day first.
Flags: `/demo` (sample data, kept in memory), `/stress` (a heavy user's data: thousands of notes, entries, expenses and events, kept in memory with every write to the card switched off), `/dark`, `/week`, `/agenda`, `/ink`
(pre-written words on the handwriting pad; also writes the recognition time to
`hw-timing.txt`), `/hold` (keep the ink unread), `/typing` and `/typo` (editor with a half-typed word),
`/connected` (Transfer: a pretend browser, no network), `/memo` (Transfer: a 65-second test tone as a voice memo, kept out of the saved list),
`Voice/memos` (three sample memos with real audio, two compressed within seconds, one left "old"; with `/ask` the
*Compress old memos* question, `/menu` the Options sheet, `/play` plays the newest once it's compressed: needs
`dspfirm.cdc` in the emulator's SD), `credits/opus` (the Opus entry), `/testcode` (Transfer: pairing code 123456, for scripted tests;
in the emulator the site is at `https://<PC's IP>:8443/`, so `curl -k`) and `/tlsbench` (Transfer: times the handshake math and
writes it, with every handshake's time and the longest frame, to `tls-bench.txt` in the data folder).
QR codes: `qr` opens the QR Scanner; `qr/fake/<url|vcard|mecard|event|wifi|otp|text>` gives it a made-up camera
showing that kind of code (the emulator's camera settings are left alone), `/hold` keeps scanning and `/timing`
shows the decode time; `qrshow/<contact|event|note|list|todo|wifi|link|secret|long>` shows a code (`/shown` reveals
the 2FA one).
Games: `games` opens the list, `solitaire` a game (`/demo`: part way through with a run picked
up, never saved; `/demo/won`: the end of a game).

`tools/test.sh` runs the host unit tests, including the handwriting recognizer against a
synthetic messy writer and (with jansson and OpenSSL's libcrypto installed) a check that
unlocking, editing, saving and locking a vault leaves no secret in freed or live heap memory. `tools/gen_glyphs.py --sheet out.png` regenerates the built-in
letter shapes (and a proof sheet); `tools/gen_words.py` regenerates the dictionary.

## Controls

| Input | Action |
|---|---|
| Stylus | In lists of tasks, contacts, notes, alarms, cities and agenda items: tap to select (details on the top screen), double-tap to open, hold for the item's menu. Hold an app on the launcher for its quick actions. Elsewhere tap to open. Drag lists to scroll, draw in scribbles |
| D-Pad | Move the selection (on keypads and forms: move a highlight; A presses it) |
| Circle Pad | Scroll what the top screen shows when it doesn't fit (a note, contact card, task, day, calculator tape, laps); set the time on the Timer dial; elsewhere it moves the selection like the D-Pad |
| C-stick (New 3DS) | Quick menu from any screen: push toward an action and let go (see below) |
| A / B | Open or confirm / back |
| X | New item (task, contact, note, event, alarm); on the launcher, the selected app's quick actions |
| Y | Secondary action: the selected item's menu in lists (same as holding it; in the Calendar agenda too, where D-pad left goes to Today), Find on the launcher |
| L / R | Switch tabs or pages (launcher pages too: or swipe the grid) |
| SELECT | Lock (on the launcher), Nightstand (Clock), new scribble (Notes); elsewhere as labelled on screen (e.g. Level's Reset) |
| START | Back to the launcher; exits from the launcher |

On-screen prompts show the 3DS button symbols for A, B, X, Y, L, R, the D-Pad and the Circle
Pad; START and SELECT, which have no symbol, are spelled out.

### Typing numbers with the Circle Pad

On the Calculator, the Timer's New tab and Expenses' amount keypads, SELECT (or the **Stick** button) turns the Circle Pad into a number pad laid out like the keypads (7 8 9 on top): at rest it points at 5, push up for 8, up-right for 9, down-left for 1 and so on, and press A to type the digit. X types 0, L types `.` (Calculator) or `00` (Timer), Y deletes, R gives the result or starts the timer, and B turns it off. In the Calculator the D-Pad types + − × ÷. The same works in the Calculator's other modes (R moves to the next field, D-Pad up/down changes field, left flips the sign) and on Expenses' amount keypads (L types the point, R saves).

### Quick menu (New 3DS)

Push the C-stick in any direction and a wheel of shortcuts appears: Home (up), New task, New note, New event, Find (down), start/stop the stopwatch, Timer and Lock now, clockwise. Point at one and let go to run it; let go before pointing far enough (or press B) to cancel. Everything in it is also on the launcher or in the apps, so Old 3DS and 2DS lose nothing. It doesn't open in the text editor, on the lock screen, or while an alarm rings.

### Focus timer (Pomodoro)

The Timer app's **Focus** tab runs focus sessions with breaks: 25 minutes of focus, a 5-minute break, and after every 4 sessions a 15-minute break (change any of them with − / +, and choose whether the next phase starts by itself). A starts and pauses, X skips to the next phase, Y twice resets the cycle. It keeps running while you use other apps and rings at the end of each phase.

### Alarm and timer sounds

Ringtones are made by Folio itself: Classic (the default), Chimes, Digital, Marimba, Rising and Bell. A ring starts a little softer and swells to full volume within a few seconds. Each alarm has its own sound (the Sound row in the alarm editor, or L/R); finished timers use Settings → Timer sound.

The console's volume slider controls every ring. If it is all the way down when you switch an alarm on, save one, or start a timer or a focus session (from any screen), Folio says so: *The volume is at zero: this alarm will be silent. Turn up the slider on the side.* While alarms are on and the slider is down, the Clock's top screen says so in place of the date. (The 3DS has no vibration, so a ring with the slider down is silent: this warning is all Folio can do.)

### System

- **First start:** Folio reads the console's language, region and country (System Settings) and picks the clock (12- or 24-hour), the date order (Dec 16 or 16 Dec) and the currency symbol for Expenses to match. Only on the very first start: once settings are saved your choices are never changed. Change them in Settings (and Expenses → Currency).
- **Low battery:** when the battery runs low (15 % where the console reports a percentage, otherwise the red-light level) and it isn't charging, Folio asks once *Back up your data now?* (Back up / Not now). It asks again only after the charger has been plugged in and the battery runs down again. Never over the lock screen, a ringing alarm or the nightstand. Settings → *Low battery reminder* turns it off.

In the alarm editor the D-Pad sets the time; the Circle Pad moves a highlight over the sound, label, days and buttons, and A presses it. X edits the label. In a scribble, the ✓ chip finishes, and the page chip also sets the title and clears the page.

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
Done saves the text and what was learned from it; if that takes a moment, a small
"Saving" popup shows instead of the screen freezing.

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
