# Passwords and 2FA Codes

> [!WARNING]
> Folio was vibecoded (written by an AI), and this encryption has not been audited. Keep
> your real password manager and your accounts' 2FA recovery codes elsewhere. See
> [How it was made](../README.md#how-it-was-made-please-read).

## Read the warning first

The warning is shown on first use and from each app's menu. This is a hobby app on a games
console, written without a security review and not tested the way a real password manager is.

- The 3DS has no secure storage for secrets, and its operating system has known public
  exploits.
- Someone with the console or its SD card can copy the files and try passwords offline as fast
  as their computer allows.

Use it for **low-stakes accounts**, keep another copy of anything that matters, and don't keep
the only copy of an important password or your only second factor here.

## Two layers

Passwords and 2FA Codes each have their **own password**, separate from each other and from the
screen lock (use different ones). It is asked every time the app opens.

- **The inner layer** (`passwords.vault`, `codes.vault`):
  - A key is made from the app's password with PBKDF2-SHA256: a random 16-byte salt and 20,000
    iterations, estimated at about a second on an Old 3DS; both are in the file's header.
  - The app's data is sealed with AES-256-GCM, a fresh nonce on every save, the header bound to
    it, so a wrong password or a changed byte is refused.
- **The outer layer:** if Folio's screen lock and data encryption are on, Folio's own
  encryption is added **on top**, like every other private file.
  - Changing Folio's lock or turning encryption on/off only adds, removes or re-wraps the outer
    layer: it never needs the apps' passwords.

The protection depends mainly on the app's password: choose a long one (a passphrase of 5+
words from the generator is good). Folio's lock and encryption add a second layer and are
recommended.

- **If you forget an app's password, what's inside can't be recovered by anyone.** *Forgot the
  password?* on its unlock screen deletes everything in that app (after two confirmations) so
  you can start over.
- **Wrong passwords** are throttled per app (after 5, a wait of 30 s that doubles), and the
  count survives restarts.

## While an app is open

Its key and the decrypted entries are in memory only. They are wiped:

- when you leave the app
- when Folio closes
- when the console sleeps or goes to the HOME Menu
- after **2 minutes without a tap or button press** (whatever is on screen: menus, dialogs and
  editors over the app close too), after which it asks for the password again

Each app's menu has *Change the password* (re-encrypts with a new salt) and *Lock now*.

## What wiping covers

- **Freed memory:** every block of memory Folio's code frees is overwritten with zeros first.
  Folio replaces C++'s `new`/`delete`, and the JSON library (jansson) gets a zeroing allocator,
  so the copies made while decrypting, parsing, saving (on the background writer too), typing,
  sorting or growing a buffer are gone once they are freed.
- **Memory still in use** when an app locks is wiped there and then:
  - the key
  - the entries (titles, usernames, passwords, websites, notes, 2FA secrets and codes, a
    protected journal's entries and expenses)
  - the search text
  - the text editor's and keyboard's buffers
  - the password screens (an app's password, and Folio's PIN, pattern or password on the lock
    screen)
  - the generator's password
  - the text buffers a revealed password was drawn from (they hold glyph numbers, not
    characters, but those map back to the characters)
- **Short strings:** secrets are kept in a string type that also clears the few bytes short
  strings keep inside the object.

**What it can't promise:**

- short-lived copies on the stack (local variables; overwritten soon but not zeroed);
- copies inside code Folio doesn't control (mbedtls wipes its own key material, but the system,
  the graphics driver's buffers and the screen image itself keep what was last drawn until it
  is drawn over);
- anything read while an app is open by someone or something with access to the console's
  memory.

The 3DS has no swap file, so nothing is written out to the SD card. Zeroing makes freeing memory
a little slower (on a PC, parsing and writing a large JSON file took about a fifth longer).

**Where secrets never go:**

- Passwords, 2FA codes and secrets never appear in Find, on the home screen (Today at a
  glance), on the Transfer pages or in the trace log; backups copy the encrypted files as they
  are.
- Fields typed in these apps (and in a protected Journal or Expenses) are never learned into
  word suggestions or handwriting.

## Password generator

Open it from Passwords' menu, its unlock screen, a login's password, or the launcher's
*Generate a password* without unlocking anything.

- ***Random:*** 8–64 characters; letters, digits, symbols; optionally without look-alikes
  `I l 1 | O 0 o`.
- ***Passphrase:*** 3–10 words, 5 by default, from the
  [EFF large wordlist](https://www.eff.org/dice) of 7,776 words, with a space, `-`, `.`, `_`
  or nothing between them, optional capitals and an optional digit or symbol.
- **Randomness:** it uses the console's secure random numbers (`PS_GenerateRandomBytes`) with
  rejection sampling, so every character and word is equally likely.
- **Strength:** shown in bits of entropy (under 45 weak, 45–60 fair, 60–80 good, 80+ strong).
- *Generate again* (X) is one tap.
- **Nothing kept:** it keeps only its options; nothing it makes is saved unless you put it in a
  login.

The wordlist (`romfs/eff_large_wordlist.txt`) is by the Electronic Frontier Foundation, CC BY
3.0 US; see `romfs/eff_large_wordlist-LICENSE.txt`.

## 2FA codes depend on the clock

The 3DS doesn't set its clock from the network, so it drifts; codes change every 30 seconds and
are wrong if the clock is off by more than about 30 seconds.

- **Time zone:** Folio turns the 3DS clock into UTC using **the time zone set in Folio
  (Settings), which must be the zone the 3DS clock is set to, daylight saving included** (fix
  it when DST starts or ends).
- **Checking:** the app shows the UTC time it uses: compare it with a phone's.
- ***Clock correction*** (menu, or tap the time) adds or takes away seconds for codes only
  (saved, shown on screen when it isn't zero).

Never rely on the 3DS as your only second factor: keep each account's recovery codes somewhere
else.

- ***Add → Scan QR code*** reads the setup page's code (only while 2FA Codes is unlocked) and
  shows the website, account and settings for a yes or no before anything is saved. Anything
  other than an `otpauth://` link or a Google Authenticator export (`otpauth-migration://`,
  several accounts at once) is refused.
- ***Export to phone (QR)*** (an account's menu) warns first, then shows the account as a QR
  code for a phone's authenticator app: hidden until you tap Show, hidden again after a minute,
  and gone when 2FA Codes locks.

## Journal and Expenses

Journal and Expenses can have their own password too (opt-in).

- **Turning it on:** SELECT in Journal, or Journal's entry menu, and Expenses' menu: *Protect
  with a password*; later *Change the password* or *Remove password protection*.
- **Safe switch:** protecting writes `journal.vault` / `expenses.vault`, reads it back, and only
  then removes the plain file (removing protection does the reverse), so a failure never leaves
  you with neither.
- **While protected and locked** nothing of them is in memory:
  - Find leaves the journal out.
  - The home screen hides the journal nudge and the budget row.
  - The Transfer pages say *Protected with its own password on the 3DS* (the backup `.tar`
    holds the encrypted file).
  - Quick actions ask for the password first.
  - The CSV export is only offered inside the unlocked app.

[← Back to the README](../README.md)
