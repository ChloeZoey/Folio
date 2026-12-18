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
      category, then All to-dos, then All events. Each should arrive as ONE beam, the way
      the Palm's own Beam Category does (one "Accept?" on the Palm, all records added).
      Note what each Palm app does: Address and Memo Pad get MIME multipart, To Do and
      Date Book one vCalendar with several VTODOs / VEVENTs. If one app takes only the
      first record or refuses it, note which.
- [ ] My card: in Contacts, hold yourself → This is me; "My card" shows under your name.
      Launcher → Contacts → X → Share my card opens the Share sheet. Delete that contact:
      Share my card then asks you to choose one.
- [ ] Note any failure message as written; it says which step failed.

## 8. Wiping and general
- [ ] Nothing feels slower than before (opening apps, saving, scrolling a long journal).
- [ ] Settings → About → Open-source credits: every entry opens; license text scrolls.
- [ ] Dark mode: look over the new screens (Beam, QR, Transfer, Passwords, 2FA, Credits).
