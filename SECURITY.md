# Security

> [!WARNING]
> **Folio was vibecoded.** It was written almost entirely by an AI (Anthropic's Claude),
> directed and tested by one person on their own console. Nobody has reviewed the code line
> by line, and its security features have **not** been audited.
> Its security features are best-effort: please don't rely on them for anything you can't
> afford to lose or to have read. See [How it was made](README.md#how-it-was-made-please-read).

Folio keeps personal data on the SD card, and some of it is sensitive:

- Passwords and 2FA Codes are encrypted with their own password.
- Other data is optionally encrypted with AES-256-GCM.
- Wi-Fi Transfer serves your data over HTTPS on the local network while its screen is open.

How each of these works, and their limits, is described under
[Privacy and security](docs/PRIVACY.md).

## Reporting a problem

Please report these privately rather than in a public issue:

- a way to read or change someone's Folio data without their password or pairing code;
- a way to get around the lock screen;
- a way to attack Wi-Fi Transfer or Beam from the network.

Use **Security → Report a vulnerability** on this repository's GitHub page.

Please include the Folio version (or commit), the console model, and steps to
reproduce. You'll get a reply as soon as possible; fixes are released as a new version
with a note in its release notes.

## Out of scope

- Someone with the SD card brute-forcing a short PIN: [docs/PRIVACY.md](docs/PRIVACY.md)
  warns that a short PIN can be guessed offline and recommends a long password when it
  matters.
- Anything that needs code already running on the console (homebrew or a modified
  system can read Folio's memory).
- The self-signed certificate warning browsers show for Wi-Fi Transfer: that is
  expected; [docs/PRIVACY.md](docs/PRIVACY.md) explains how to check its fingerprint.
