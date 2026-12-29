# Apps

One section per app. The home screen itself (Today at a glance, Find, quick actions and
rearranging apps) is described [at the end](#home-screen).

## Calendar

Month, week and agenda views, with repeating events. It also shows to-dos and birthdays.

## To-Do

Tasks in Today / Upcoming / Someday / Done, with priorities 1–5 and due dates.

## Notes

Text notes with categories and pins, plus stylus **scribble** notes.

## Lists

Checklists for groceries, packing and shopping.

- **Lists:** named, with a colour and icon. Start blank or from Groceries, Packing or Party.
- **Items:** quantities ("2x Eggs"); adding items keeps the editor open for the next one.
- **Checking off:** checked items sink into a foldable Done section; Uncheck all to reuse a
  packing list.
- **Reordering:** drag the ≡ handle (or Y → Move).
- **Buttons inside a list:** A checks, X adds, Y item menu, SELECT list menu, L/R next list.

## Clock

A big LCD clock, alarms and world clocks.

- **Alarms:** repeat days, snooze and a choice of ringtones.
- **World clocks.**
- **Nightstand mode:** dims the screens to their lowest brightness; hold A, B, X or Y for
  2 s to leave.

## Timer

Several countdown timers at once, and a Pomodoro **Focus** tab; all keep running in the
background.

- **Timers:** presets and a Circle Pad dial.
- **Timer menu:** on the Timers tab, Y (or hold or double tap a timer) opens its menu: pause,
  +1 min, reset, delete.
- **Focus:** see [Focus timer (Pomodoro)](CONTROLS.md#focus-timer-pomodoro).

## Calculator

Scientific functions and a scrolling tape, plus everyday calculators under **Modes**.

- **Scientific:** degrees/radians.
- **Tape:** the Circle Pad scrolls it; X reuses the highlighted result.
- **Modes:**
  - Tip (split between people, optional round-up)
  - Discount & tax
  - Percent
  - Unit converter (length, weight, volume, temperature, speed, area)
  - Date (days between, add days, weekdays)
  - Loan

### Calculator modes

- **Choosing a mode:** tap **Modes** (inside a mode, L/R also switch).
- **Entering values:** tap a field (or highlight it with the D-Pad and press A) and type with
  the keypad. The first digit replaces the old value.
- **Keys:** A or **Next** moves on, ± makes a number negative, **Reset** restores the mode's
  defaults.
- Results show on the top screen; the mode and values are remembered.

## Contacts

Your address book.

- **Fields:** phones, email, address, birthday.
- **A–Z rail** beside the list.
- **vCard:** import/export (`contacts.vcf`).
- **My card:** mark your own contact (*This is me* in its menu; shown as "My card" in the
  list) and share it in one tap: *Share my card* in Contacts' menu or the launcher's quick
  actions.

## Journal

One entry a day with a mood (five faces, Awful to Great).

- **Views:** entries newest first, and a month view coloured by mood (L/R switch).
- **Top screen:** the day's entry, word count, your writing streak and "On this day" (the same
  date in earlier months and years).
- **Buttons:** A writes or edits the day, X writes today, Y has Edit, Change mood, Delete.

## Expenses

Spending by month against a budget.

- **Adding:** quick add with a keypad; income entries too.
- **Categories:** seven, renameable.
- **Views:** entries grouped by day, a category donut, what's left per day and a 6-month chart
  on top.
- **Buttons:** L/R change month; SELECT (Menu): budget, currency symbol, category names, CSV
  export.

## Passwords

Saved logins (title, username, password, website, notes) behind **their own password**. See
[Passwords and 2FA Codes](PASSWORDS.md).

- **List:** searchable, sorted by title.
- **Detail view:** the password is hidden until you tap Show (or Y).
  - It hides again after 30 seconds or when you leave.
  - Only once shown does it appear on the top screen: big, with digits blue, symbols orange and
    capitals underlined, so look-alikes are told apart.
- **Copy** (or X): on the clipboard for 60 seconds; see [Editing text](TYPING.md#editing-text).
- **Editing:** on the password keyboard (nothing learned); delete with confirmation.
- **Password generator.**

## 2FA Codes

Two-factor sign-in codes behind **their own password**.

- **Supported:** TOTP (RFC 6238, SHA1/SHA256/SHA512, 6–8 digits, any period); counter-based
  HOTP too.
- **Adding an account:** you see what will be added first.
  - **Scan its QR code** with the outer camera (a Google Authenticator export too).
  - Type its secret key (Base32; spaces and lowercase are fine) and the website's name.
  - Or type its `otpauth://` link.
- **Codes:** each row shows the code grouped ("123 456") with a countdown ring; in the last 5
  seconds the next code shows too.
- **Top screen:** the current UTC time (check it against a phone) and the clock correction, if
  any.
- **Account menu:** *Export to phone (QR)*.
- **Menu** (Y/SELECT): Clock correction, Time zone, Help.

## Habits

Daily or N-times-a-week habits.

- Check today (or yesterday); A checks today off.
- Streaks, 30-day completion and a month heat map.

## Countdowns

Days until (or since) anything.

- Yearly birthdays and anniversaries roll over.
- A big 3D card, with hours and minutes near the day.

## Stopwatch

Laps, with the best and worst highlighted.

## Voice

Voice memos from the microphone, up to 10 minutes each.

- **Recording:** a live level meter and waveform.
- **Playing:** scrub to any point (drag the bar, or push the Circle Pad left or right).
- **Managing:** rename, delete.
- **Storage:** saved, then compressed in the background to Opus (about 100 KB a minute instead
  of 1.3 MB; see [Voice memos](VOICE.md)), encrypted when encryption is on.

## QR Scanner

Reads QR codes with the outer camera and shows what they hold, with the one or two useful things
to do. See [QR codes](QR.md).

- **Link:** shown in full; save it as a note.
- **Contact** (vCard or MECARD): *Add to Contacts*, always as a new contact.
- **Event** (iCalendar/vCalendar): *Add to Calendar*.
- **Wi-Fi network:** name and security; the password hidden until you tap; save as a note.
- **2FA setup code:** handed to 2FA Codes, never kept anywhere else.
- **Text:** scrolls; save as a note.
- ***Make a QR code*** shows text, a link, a Wi-Fi network or a contact card for a phone to
  scan.
- Nothing is kept: no scan history.

## Transfer

Wi-Fi transfer: while this screen is open, a browser on the same network can use your Folio.

- **Read:** your notes, journal, lists, contacts, calendar, to-dos and expenses.
- **Download:**
  - contacts (`.vcf`), the calendar (`.ics`), a month of expenses (`.csv`)
  - voice memos (`.opus` as kept, or `.wav` for any player)
  - scribbles (`.png` or `.svg`)
  - a full backup (`.tar`; Passwords, 2FA Codes and protected Journal/Expenses only as their
    encrypted files)
- **Add:** type new notes or list items on a real keyboard.
- **Search** everything (the box in the page header).
- **Import** a contacts (`.vcf`) or calendar (`.ics`/`.vcs`) file: it shows what's in the file
  first (duplicates unticked) and adds only what you tick.
- **Connecting:** open the address shown (e.g. `https://192.168.1.20/`) and type the 6-digit
  pairing code; the connection is encrypted (HTTPS).
- **Scan to connect:** a phone can instead scan the QR code beside the address. It opens the
  address with the code in it and pairs straight away (the phone still warns about the
  certificate the first time).
- **Buttons:** A stops or restarts sharing, X makes a new certificate.

## Beam

Send a note, contact, event, to-do or whole list (or a whole group: all contacts, the notes in a
category…) to someone nearby, or receive them. See [Beam](BEAM.md).

- **Another 3DS:** over local wireless (the sender shows a 6-digit code to type) or infrared
  (backs of the consoles together).
- **A Palm:** by infrared (**experimental: needs a real Palm to test**).
- **Receiving:** everything that arrives is shown first: Accept adds it as new items, Decline
  drops it.
- **Sharing from apps:** *Share…* in the item menus of Notes, Contacts, Calendar (events), Lists
  and To-Do.

## Level

- **Bubble level** (lying flat).
- **Edge level** for hanging pictures.
- **Angle finder** between two surfaces.
- Calibrate on a flat surface.
- No compass: the 3DS has no magnetometer.

## Tuner

A chromatic tuner and a metronome; L/R switch tabs.

### Tuner tab

- **Reading:** the note, its octave and how many cents off it is on a needle (green within 5
  cents), and the frequency.
- **Guitar:** the nearest guitar string (E2 A2 D3 G3 B3 E4) is lit.
- **Reference:** A4 is 440 Hz, adjustable from 430 to 450 (SELECT goes back to 440).
- **How it listens:** pitch is found with YIN several times a second from the microphone. The
  mic is on only while the Tuner tab shows (off on HOME and sleep, back on return).

### Metronome tab

- **Tempo:** 30–250 BPM (– / +, hold to go faster, or tap Tap / X on the beat).
- **Beats:** 1–12 beats per bar, with the first accented (higher click, red dot).
- A starts and stops.
- Clicks are synthesized and timed to the sample.

## Games

Quick games in one app. See [Games](GAMES.md).

- **Solitaire** (Klondike)
- **Sudoku**
- **Mines**
- **Word guess** (a daily five-letter word)
- **Bricks** (a brick breaker)

The list shows how each game is going; the top screen describes the selected one with its
statistics. Every game saves itself when you leave, press HOME or close the lid.

## Settings

- **Options:** 24-hour clock, date order (Dec 16 / 16 Dec), sounds, word suggestions, shake to
  undo, time zone, lock, lock when the lid closes, backups, low battery reminder.
- **Choice lists:** Timer sound, Appearance (Light/Dark/Auto), Date order and Lock after sleep
  open a list of every choice with the current one ticked.

## Home screen

### Today at a glance

The launcher's top screen shows the clock, then a short summary of your day:

- a running focus session or timer
- the next alarm (within a day, with how long until it)
- today's next events (or tomorrow's first)
- to-dos due today or overdue
- what's left of this month's budget (if you set one)
- daily habits still to do
- a countdown within a week
- a nudge when today's journal entry isn't written yet

Only things with something to say get a row, and the four most important are shown (the clock
grows back when there are fewer). The selected app sits in a strip below it with the usual
X Actions / A Open.

It refreshes when you come back from an app and every minute, and stays hidden while Folio is
locked. Settings → *Today on home screen* turns it off for the big clock and app card.

### Find

**Find** (launcher, or Y) searches tasks, contacts, notes, events, countdowns and habits at
once. Tap a result to see it on top; double tap or A to open it.

### Quick actions

Hold an app on the launcher (or press X on it) for shortcuts into it:

- **Clock:** New alarm, Nightstand
- **Timer:** start a 5-minute timer or a focus session
- **Stopwatch:** start/stop the stopwatch
- **Contacts:** new contact or *Share my card*
- **Notes:** new note or scribble
- **Calendar, To-Do, Countdowns, Habits:** new event, task, countdown or habit
- **Voice:** record a memo
- **Level:** a level mode
- **Settings:** Appearance or Lock now
- **Journal:** write today's journal entry
- **Lists:** a new list or your last one
- **Expenses:** add an expense
- **Calculator:** a tip calculator or unit converter
- **Transfer:** start sharing over Wi-Fi
- **Passwords:** a new login or *Generate a password* (no Passwords password needed: the
  generator stores nothing)
- **2FA Codes:** show 2FA codes or add an account
- **QR Scanner:** scan a QR code
- **Games:** continue Solitaire

Actions for Passwords, 2FA Codes and protected Journal/Expenses ask for that app's password
first. Slide onto one and let go, or tap it; B or a tap elsewhere closes the menu.

### Rearranging apps

Choose *Rearrange apps* in the quick actions menu. The apps wobble.

- **By touch:** drag one by its icon to a new place (hold it at a side of the screen, or press
  L/R, for another page).
- **By buttons:** pick it up with A, move it with the D-Pad and put it down with A (B puts it
  back).
- **Reset:** Y or *Reset order* restores the default order:
  - page 1: Calendar, To-Do, Notes, Lists, Clock, Timer, Calculator, Contacts, Journal,
    Expenses, Passwords, 2FA Codes
  - page 2: Habits, Countdowns, Stopwatch, Voice, QR Scanner, Transfer, Beam, Level, Tuner,
    Games, Settings
- **Done:** B, START or Done finish.

The order is kept in `launcher.json`.

[← Back to the README](../README.md)
