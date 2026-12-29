# Typing, handwriting and text

## Editing text

Every text field has an **Edit** button beside Done (✓): *Select…*, *Select word*, *Select
all*, *Paste*, *Undo* and *Redo*.

- **Selecting** swaps the keyboard for a panel: drag on it like a touchpad (or use the D-Pad;
  L + D-Pad moves by word) to move the end of the selection, which is highlighted on the top
  screen.
- **Then:** **Cut** (X), **Copy** (Y), **Paste** or **Delete**; B or *Back to typing* returns
  to the keyboard.
- **While typing,** L + D-Pad starts selecting from the cursor (L on its own is still Shift).
- **Undo** takes back one burst of typing or deleting at a time (up to 40 steps).

**Shake to undo:** shake the console a couple of times back and forth while typing and Folio
asks "Undo typing?" (Undo / Cancel). Tilting, walking or putting the console down doesn't
count. Turn it off in Settings (*Shake to undo*). The accelerometer is only on while an editor
is open.

**The clipboard** is shared by all of Folio and kept in memory only: never written to the SD
card, and emptied when Folio closes or locks.

- **Secrets:** **Copy** in a login (or X) and in the password generator (or Y) copies the
  password as a *secret*.
  - It is cleared from the clipboard 60 seconds later (wiped from memory, like every other
    secret).
  - Text pasted from it is never learned into word suggestions.
  - Text copied from a Passwords or 2FA Codes field counts as a secret too.
- **Password screens** (Passwords and 2FA Codes, and setting or checking Folio's lock) show
  **Paste** while the clipboard has something.

## Handwriting

Every text field can take handwriting instead of the keyboard: tap the pen button next to
the ✕ (Cancel) at the top left to switch, and the keyboard button to switch back (Folio
remembers your choice).

There is no special alphabet to learn. Write words the way you normally print them, capitals
or lowercase, in any stroke order, dotting i's and crossing t's whenever you like.

- Pause briefly after a word and it becomes text (with a space before it when needed).
  Space and Enter do it right away.
- Other readings of the last word appear in the bar at the top; tap one to fix it (or
  pick it with the Circle Pad and A). Folio then remembers how you write the misread
  letters, and the word itself.
- Del (or B) removes the last stroke while there is ink, otherwise a character. Space and
  Enter are Y and X.
- Letters should be separate: joined-up cursive isn't recognized.

### How recognition works

Recognition runs on the console.

- **Matching:** letter shapes are matched as point clouds, then whole words are read with an
  English dictionary (SCOWL, see `romfs/words-LICENSE.txt`) plus the words you use.
- **Letter shapes:** hand-made ones (`tools/gen_glyphs.py`) plus the commonest ways 40 people
  wrote each character in the UJI Pen Characters dataset (`tools/gen_uji.sh`, which can also
  write the dataset's 20 other writers as test files).
- **Learning:** what it learns is kept in `handwriting.json`, encrypted along with the rest of
  your data when encryption is on.
- **Size and position:** words can be any size and needn't sit on the guide lines: the writing
  size and baseline are found from the ink.

### Handwriting samples

**Handwriting samples** (Settings > Advanced) collects real handwriting from several people
to tune the recognizer.

- **Writers:** each writer picks their name or adds a new one (with handedness, optional).
- **The session:** 93 prompts, most valuable first:
  - the commonest words (covering every lowercase letter in the first 26)
  - then capitals, digits, punctuation (`. , ' ! ? - : @ & ( ) / + =`) and short phrases
  - with extra words after
- Progress is shown and anyone can stop with B and resume later.
- **Files:** each writer's ink goes to `hw-samples/<name>.txt` in the Folio folder (not
  encrypted):
  - a header line `# hw-samples writer=Sam hand=left next=12`
  - then one line per sample, `word<TAB>x,y x,y|x,y ...<TAB>t t|t ...` (pad pixels, strokes
    split by `|`; the optional last field is each point's time in ms since the first touch)
- **Scoring:** score the recognizer on a PC with `HWSAMPLES=path` (a file, a folder of them,
  or several joined by `:`) and the handwriting test binary built by `tools/test.sh`; older
  one-file `hw-samples.txt` recordings still score the same way.

## Text

Folio draws text with its own copy of Noto Sans (in `romfs/font/`; SIL Open Font License,
see `romfs/font/LICENSE.txt`).

- Five sizes, so text stays sharp at any size; the two largest only for big numbers and
  headings.
- The 3DS system font is only used for the button icons, so text looks the same on a console
  and in emulators that lack the system font.
- `tools/make_fonts.sh` rebuilds the fonts.

[← Back to the README](../README.md)
