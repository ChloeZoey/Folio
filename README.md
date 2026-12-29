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

## Status

A hobby project, tested only on a New 3DS XL so far.

- It is written to run on the original (Old) 3DS and 2DS too, but that hasn't been tried; Old
  3DS speeds mentioned in the docs are estimates.
- Beaming to a Palm Pilot is experimental (tested with a Palm m105).
- Things that can only be checked on a real console are listed in
  [docs/HARDWARE_TEST.md](docs/HARDWARE_TEST.md).

Bug reports and pull requests are welcome: see [CONTRIBUTING.md](CONTRIBUTING.md), and
[SECURITY.md](SECURITY.md) for security problems.

## How it was made: please read

> [!WARNING]
> **Folio was vibecoded.** It was written almost entirely by an AI (Anthropic's Claude),
> directed and tested by one person on their own console. Nobody has reviewed the code line
> by line, and its security features have **not** been audited.

That has some consequences worth knowing before you trust it with anything:

- **Security features are unaudited.** The screen lock, data encryption, Passwords and 2FA
  Codes, Wi-Fi Transfer (HTTPS, pairing) and Beam were designed carefully and have automated
  tests.

  But AI-written security code can contain mistakes that tests don't catch, and no security
  expert has checked it. Treat it as a convenience, not as a safe.
- **Don't keep anything in Folio you can't afford to lose or to have read.** Don't make it
  the only copy of a password or a 2FA secret: keep your accounts' recovery codes and a
  proper password manager elsewhere. Anyone who gets the SD card can try to guess a weak
  lock offline.
- **Wi-Fi Transfer serves your data on your network** while its screen is open. Use it only
  on a network you trust (not public Wi-Fi), and leave the screen when you're done.
- **Back up your SD card.** Bugs that lose or damage data are possible; Settings → Backup &
  restore and copying `sdmc:/3ds/Folio/` to a computer now and then are the safety net.
- It is provided as is, with no warranty (see the [license](LICENSE)). If you find a
  security problem, please report it privately: see [SECURITY.md](SECURITY.md).

## Apps

| App | What it does |
|---|---|
| [Calendar](docs/APPS.md#calendar) | Month, week and agenda views of everything that's coming up. |
| [To-Do](docs/APPS.md#to-do) | Tasks with priorities, due dates and a satisfying checkbox. |
| [Notes](docs/APPS.md#notes) | Typed notes and freehand scribbles on the touch screen. |
| [Lists](docs/APPS.md#lists) | Checklists for groceries, packing and shopping. |
| [Clock](docs/APPS.md#clock) | World clocks, alarms and a bedside nightstand mode. |
| [Timer](docs/APPS.md#timer) | Countdown timers and a Pomodoro focus timer that keep running in the background. |
| [Calculator](docs/APPS.md#calculator) | A printing-tape calculator with a scientific mode. |
| [Contacts](docs/APPS.md#contacts) | Your address book, with birthdays on the calendar. |
| [Journal](docs/APPS.md#journal) | A page a day: how it went, how it felt, and what you wrote a year ago. |
| [Expenses](docs/APPS.md#expenses) | Track spending against a monthly budget, by category. |
| [Passwords](docs/APPS.md#passwords) | Saved logins behind their own password, and a password generator. |
| [2FA Codes](docs/APPS.md#2fa-codes) | Two-factor sign-in codes from the 3DS clock, behind their own password. |
| [Habits](docs/APPS.md#habits) | A daily habit tracker with streaks and a month heat map. |
| [Countdowns](docs/APPS.md#countdowns) | Days until the next big thing, or since the last one. |
| [Stopwatch](docs/APPS.md#stopwatch) | Precise timing with laps, best and worst highlighted. |
| [Voice](docs/APPS.md#voice) | Voice memos recorded with the microphone. |
| [QR Scanner](docs/APPS.md#qr-scanner) | Read QR codes with the outer camera, and show your own for a phone to scan. |
| [Transfer](docs/APPS.md#transfer) | Read, download and add to your Folio from a browser on the same Wi-Fi. |
| [Beam](docs/APPS.md#beam) | Send a note, contact, event, to-do or list to a nearby 3DS or a Palm, or receive one. |
| [Level](docs/APPS.md#level) | A bubble level, an edge level and an angle finder. |
| [Tuner](docs/APPS.md#tuner) | A chromatic tuner from the microphone, and a metronome. |
| [Games](docs/APPS.md#games) | Solitaire, Sudoku, Mines, Word guess and Bricks, with your progress saved. |
| [Settings](docs/APPS.md#settings) | Themes, clock format, and the password lock. |

More about each one: [docs/APPS.md](docs/APPS.md).

## Documentation

- [All the apps in detail](docs/APPS.md)
- [Controls](docs/CONTROLS.md): buttons, the quick menu, the text editor
- [Typing, handwriting and text](docs/TYPING.md)
- [Passwords and 2FA Codes](docs/PASSWORDS.md)
- [Privacy and security](docs/PRIVACY.md)
- [Beam](docs/BEAM.md): to another 3DS or a Palm Pilot
- [QR codes](docs/QR.md)
- [Voice memos](docs/VOICE.md)
- [Games](docs/GAMES.md)
- [Building and developing Folio](docs/BUILDING.md)
- [Open-source credits](docs/CREDITS.md)
- [Hardware test checklist](docs/HARDWARE_TEST.md)

## License

Folio is free software: you can redistribute it and/or modify it under the terms of the
[GNU General Public License](LICENSE) as published by the Free Software Foundation, either
version 3 of the License, or (at your option) any later version (GPL-3.0-or-later). It is
distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; see the license
for details. Copyright (C) 2026 ChloeZoey.

Versions released before 1.0.0 were under the MIT License. The libraries, fonts, word lists and
handwriting data built into it keep their own licenses, listed in
[docs/CREDITS.md](docs/CREDITS.md); their notices must stay with any copy.

Folio is an unofficial, fan-made app. It is not affiliated with, endorsed or sponsored by
Nintendo or by the owners of the Palm brand. Nintendo 3DS is a trademark of Nintendo; Palm
is a trademark of its respective owner.
