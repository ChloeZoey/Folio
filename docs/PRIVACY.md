# Privacy and security

> [!WARNING]
> Folio was vibecoded (written by an AI) and none of what follows has been reviewed by a
> security expert. It describes what the code is meant to do; there may be mistakes. Don't
> rely on it for anything you can't afford to lose or to have read. See
> [How it was made](../README.md#how-it-was-made-please-read).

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
  says (see [Passwords and 2FA Codes](PASSWORDS.md)); with it on they get this layer as well.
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

[← Back to the README](../README.md)
