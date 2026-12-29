# Beam

Beam moves items between devices.

- **Receiving:** open **Beam** and choose **Receive** (or the tile's *Receive* quick action).
- **Sending:** choose **Send…**, a kind and an item; or hold an item in Notes, Contacts,
  Calendar, Lists or To-Do (or press Y) and choose **Share…**.

That one sheet lists every way to share it: the three ways to beam below, and *Show as QR
code* for a phone (not for scribbles, which have no text; see [QR codes](QR.md)). Then pick
how.

## Nearby 3DS (wireless)

Local wireless, no router needed.

- **The code:** the sender's top screen shows a 6-digit code; the receiver types it.
  - The code is the local network's passphrase, so a 3DS without it can't even join, and the
    link is encrypted with it.
  - It is also checked both ways in a handshake (HMAC-SHA256 of fresh nonces with a key derived
    from the code), so only the intended receiver connects.
- The receiver sees the sender's console name.
- Networks use local-WLAN communication ID `0x0F7C3A42` (Folio's title unique ID `0xF7C3A`
  and `B`).

## Infrared (3DS)

- Point the backs of the two consoles at each other about 10 cm (4 in) apart (the infrared
  window is on the back edge).
- No code: the range is a few centimetres. The receiver still has to accept.

## Infrared (Palm)

**Experimental: written from the IrDA specs and Palm OS's own beaming code, needs a real Palm to
test.**

- **Protocol:** beams with Palm OS's Exchange Manager (IrDA at 9600 baud: IrLAP, IrLMP with
  IAS, TinyTP, IrOBEX).
- **To a Palm:**
  - a contact goes as a vCard 2.1 (Address)
  - an event as a vCalendar 1.0 VEVENT (Date Book)
  - a to-do as a VTODO (To Do List)
  - a note or list as a memo (Memo Pad, cut to 4 KB)
- **From a Palm,** Folio takes vCards (2.1 and 3.0), VEVENTs, VTODOs, memos and "Beam
  Category" bundles.
- **On the Palm:** turn on *Prefs ▸ General ▸ Beam Receive* to receive; beam with *Menu ▸
  Record ▸ Beam …* in each app.
- **Accepting:** a Palm can't wait for a person, so it hears "received" as soon as the item
  arrives; you still accept or decline on the 3DS.
- **Groups:** a group goes to a Palm in one beam, the way a Palm beams a category.
  - Contacts and memos go as a MIME multipart (one record a part), events and to-dos as one
    vCalendar.
  - At most 100 items and 64 KB.
  - Scribbles in a group stay behind (the Note Pad takes one drawing a beam: share each from
    Notes).

## Several at once

In Beam's **Send…**, the first rows of each kind send a whole group:

- *All notes* and *Notes in* each category
- *All contacts*
- *All events* and *Coming up*
- *All to-dos* and *To-dos not done*
- *All lists*

To another Folio they travel as one bundle: one offer, so the receiver sees them all ("Accept
all 12 contacts from Ada?") and accepts or declines them together.

- At most 200 items and 512 KB, so a group of large scribbles may need splitting.
- A Folio from before bundles says it needs updating.

## Receiving is always explicit

- **Listening:** nothing listens until you choose a way to receive, and it stops when you leave
  the screen, at the HOME Menu, on sleep and when Folio closes.
- **Preview:** every incoming item is previewed ("Accept “Groceries” (a list, 12 items) from
  Ada?"; a group lists its names) and added as a new item; nothing you have is ever
  overwritten.
- **Limits:** an item may be at most 64 KB, a group at most 200 items and 512 KB, a session at
  most 20 sends.
- **Checks:** all text is checked (valid UTF-8, no control characters, length limits per field,
  dates and numbers in range).
- **Never offered:** voice memos, the Journal, Expenses and anything password-protected.

## The Folio-to-Folio protocol

- **Frames:** `FB`, version, type, flags, session, sequence, length, payload, CRC-32.
- **Payload:** the item in the same JSON the stores write (a group: kind 6, `FBN1` then each
  item's JSON after its 4-byte length).
- **Exchange:** the sender drives:
  - Hello/HelloAck with version negotiation and the code check
  - Offer
  - Data chunks, each acknowledged and resent until they are
  - Ask, until the receiver's user answers
  - Bye

  Either side can cancel, and both time out.
- **Over infrared** each frame is wrapped in IrDA SIR framing (BOF/EOF, escapes, CRC-16) at
  96 kbps, since the 3DS's `ir:u` service sends raw bytes.
- **Code:** the protocol layers are in `source/beam/` with no 3DS dependencies, tested on the PC
  (`tests/beam_test.cpp`, `tests/palm_test.cpp`) with lossy loopbacks; the 3DS parts
  (`IrPort`, `Uds`, `Session`) run on a worker thread.

[← Back to the README](../README.md)
