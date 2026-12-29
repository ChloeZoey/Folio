# QR codes

## Scanning

Scanning uses the outer camera (400×240, about 15 frames a second) with a live preview on the
top screen.

- **How to scan:** hold the code 10–20 cm away, inside the corners, in good light; it reads by
  itself and plays a sound.
- **Decoding:** frames are decoded on a separate thread while the preview keeps moving; frames
  that arrive while it is busy are only shown.
- **The camera** runs only while the scanner is open and stops on the HOME Menu, sleep and when
  Folio closes.
- **Nothing kept:** camera frames, the decoded text and anything parsed from it are wiped from
  memory once you leave the result; **there is no scan history**.
- **Cleaning:** codes come from strangers, so the text is cleaned before it is shown (UTF-8 or
  Latin-1 only, control, bidirectional and zero-width characters removed, 4,000 characters at
  most).
- **Links** are only opened, in the console's Internet Browser, when you tap **Open in Internet
  Browser** (the browser is old: sites that need modern TLS won't load).

### Speed

- *On an Old 3DS / 2DS* decoding shares the processor with the screen, so expect a code to be
  read within about a second of holding it still.
- On a New 3DS it runs on a core of its own.
- Small, blurry or dim codes take longer or need more light; a phone screen at full brightness
  works well.

## Showing a code

Use *Share… ▸ Show as QR code* in the menus of Contacts, Calendar events, Notes, Lists and
To-Do, or *Make a QR code* in the QR Scanner.

- **Display:** drawn big on the top screen, black on white even in the dark theme, with the 3D
  turned off and the screens at full brightness until you leave. Scan it from 15–30 cm.
- **Formats:**
  - contacts: vCard 3.0
  - events: an iCalendar `VEVENT` (in UTC when Folio knows your time zone; all-day events, the
    simple repeats and the notes come along)
  - notes and to-dos: plain text (a note that is only a link becomes the link)
  - lists: one `☐ item` per line
  - Wi-Fi networks: the `WIFI:` format phones join from
- **Size:** codes are kept readable on the 3DS screen (at least 2 pixels a module, so at most
  about 850 letters). When something is longer Folio offers to leave out the notes (or checked
  items, or the address), or says it's too long.
- Passwords and protected Journal/Expenses are never offered.

## Libraries

- **Decoding:** [quirc](https://github.com/dlbeer/quirc) (ISC licence, Daniel Beer and
  contributors; `source/third_party/quirc/`).
- **Encoding:** Project Nayuki's
  [QR Code generator](https://www.nayuki.io/page/qr-code-generator-library) (MIT licence;
  `source/third_party/qrcodegen/`).

Each folder has its licence and a note of the exact version used.

[← Back to the README](../README.md)
