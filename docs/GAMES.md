# Games

The Games app (page 2 of the launcher) lists the games. Tap one to see it on the top
screen and tap again (or press A) to play; B goes back.

- **Saves:** each game keeps its own save, `sdmc:/3ds/Folio/games/<game>.json`, with the game
  in progress and its statistics (in backups too).
- **Shortcut:** hold the Games tile for *Continue Solitaire*.

## Solitaire

Klondike: build the four suits up from ace to king on the foundations (top right),
moving cards down the seven columns in alternating colours; only a king goes into an
empty column. Turn 1 or 3 cards from the stock (*Menu*), as many passes as you like.

- **Touch:** drag a card, or a run of cards, onto another pile (the place it will land
  lights up). Tap a card to send it where it fits best: a foundation first, else a column.
  Hold a card to send it up to its foundation. Tap the stock to turn cards; once it's
  empty, tap its place to turn the waste back over.
- **Buttons:**
  - the D-Pad (or Circle Pad) moves a cursor between piles; up and down in a column choose
    how many cards to take;
  - A picks them up and puts them down (A on the same pile, or B, puts them back);
  - X sends the card to its best place, Y turns the stock, L undoes, R finishes the game,
    SELECT opens the menu.
- **Undo** (L or *Undo*) goes back as far as you like, up to the last 200 steps, which are
  saved with the game.
- **Finishing:** once every card is face up and the rest can be played out, it plays
  itself to the end (also *Finish*, or R).
- **Score:**
  - +10 a card to a foundation
  - +5 from the waste to a column
  - +5 for turning a card over
  - -15 from a foundation back down
  - -100 each pass through the stock (-20 when turning 3)
  - a time bonus when you win
- **Top screen:** the time, moves, score, the card in hand (big), games won and played, the
  best time and score, and your winning streak.
- **New deal:** a game left unfinished for a new deal counts as lost.
- **Saving:** the game is saved when you leave, on HOME, sleep and exit, and every
  half minute while you play; it's there next time, undo history included.

## Bricks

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
- **Capsules** sometimes fall from broken bricks; catch them with the paddle. The bottom
  screen shows what's active and how long it lasts.
  - *Wide* (arrows): a longer paddle for 15 s.
  - *Multi* (three dots): two more balls.
  - *Slow* (hourglass): a slower ball for 10 s.
  - *Catch* (cup): the ball sticks to the paddle until you press A, or 3 s; 15 s.
  - *Life* (heart): one more life, up to 9.
- **Pause:** START, SELECT, the pause button, or B while the ball is moving. The pause menu
  has Resume, New game and High scores; B there leaves.
- **Leaving:** nothing is lost. The game (level, bricks, score, lives) is kept and carries on
  next time with a fresh serve, also after the HOME Menu or closing the lid (it comes back
  paused).
- **High scores:** the top five (score, level reached, date), games played and the
  furthest level, in `games/bricks.json`.

The physics run at a fixed 120 steps a second whatever the frame rate, and the ball is
swept against the walls, bricks and paddle each step, so it never passes through a brick
at any speed. A ball circling off walls and steel without hitting anything useful gets a
small nudge.

The rules are in `source/games/BricksLogic.cpp` and tested on the PC
(`tests/bricks_test.cpp`):

- collisions at corners and edges
- 400 random shots up to 35 000 px/s with no tunnelling
- paddle angles, power-ups
- every level clearable
- saves
- replays: the same seed and input give the same game

## Word guess

Find a hidden five-letter word in six tries. Every guess must be a word; a guess that isn't
in the word list shakes and uses no try. Its letters are then marked on the top screen as:

- **right place** (filled, with a bar under the letter)
- **in the word elsewhere** (filled, with a notch in the corner)
- **not in the word** (grey)

Repeated letters count: only as many of a letter are marked as the word has, right places
first. The marks don't depend on colour, and *… ▸ High-contrast colours* switches the tiles to
orange and blue.

- **Daily:** one word a day, the same for everyone on that date (the day number picks it
  from a fixed shuffled list), with a countdown to the next.
- **Practice:** a new random word whenever you like (*New word* once one is done; *… ▸ Give
  up* counts as a loss).
- **Typing:** the bottom-screen keyboard (its keys take the marks of the letters guessed),
  or **Write**: write the letters on the pad, one at a time or the whole word, and Folio's
  handwriting recognizer reads them (letters only; a whole word written at once prefers a
  reading that is in the word list).
- **Buttons:** D-Pad / Circle Pad move on the keyboard, A presses a key, Y deletes,
  X or START enters the guess, L / R Daily / Practice, SELECT statistics, B leaves.
- **Statistics** (Stats or SELECT, on the top screen, and by themselves after each game),
  separately for Daily and Practice: games played, win %, current and best streak (Daily:
  on consecutive days), and a bar chart of wins by number of guesses.
- **Saving:** both games in progress (including a half-typed row), the stats and the options
  are saved in `sdmc:/3ds/Folio/games/wordguess.json` after every guess, when leaving, and on
  HOME, sleep and exit.
- **Words:** `source/games/WordGuessWords.inc`, made by `tools/gen_words5.py` from the word
  list Folio already ships (`romfs/words.txt`, SCOWL / Hunspell en_US, so covered by the
  SCOWL notice in `romfs/words-LICENSE.txt`).
  - **Guesses:** about 5,100 accepted (every five-letter word in it, minus words that are
    only names and a blocklist of slurs and vulgar words).
  - **Answers:** about 860, the common ones (those also in the EFF large wordlist, CC BY 3.0
    US), without plain plurals and past tenses and a few words that make poor answers.
  - The tool reads only those files (and, to spot names, the system's Hunspell `en_US.dic`
    when installed); re-running it gives the same file.
  - The answer order is part of the game: don't change the tool's seed.

## Sudoku

Puzzles are made on the console, each with exactly one solution, in three difficulties graded
by the techniques a person needs:

- **Easy:** about 36 clues, singles only.
- **Medium:** also locked candidates, naked and hidden pairs.
- **Hard:** also X-wing, swordfish or XY-wing; never trial and error.

Playing:

- **Placing:** tap a cell, then a number.
- **Pencil** (Y) writes small pencil marks instead; placing a number clears it from the marks
  around.
- **Erase** (X), **Undo** (L) and **Hint** (R: fills the selected cell, or a cell that has only
  one possibility).
- **Write** lets you write the number on the grid with the stylus (Folio's handwriting
  recognizer reads it; a tap still selects a cell).
- **With buttons:** the D-Pad moves and A opens a number picker.
- **Top screen:** the time, mistakes, hints, best time (puzzles solved without hints) and the
  selected cell's pencil marks, plus how many of each number are left.
- **Menu** (SELECT): a new puzzle, restart, and whether to show conflicts and mistakes in red.
- **Saving:** the game in progress is kept in `games/sudoku.json`.

## Mines

Dig every safe cell of a minefield; a number tells how many of the eight cells around it hide
a mine. The first dig is always safe and opens an area.

- **Sizes:** Beginner (9×9, 10 mines), Intermediate (16×16, 40) and Large (24×16, 72).
- **Touch:** tap to dig, hold to flag (or hold L while tapping, or switch the Dig/Flag control,
  R); tap a number whose flags are all in place to dig the cells around it.
- **Bigger fields** scroll (drag them).
- **Top screen:** the whole field with the part on the touch screen outlined, the mines left,
  the time, the best time and games won.
- **Buttons:** D-Pad cursor, A dig, X flag, Y dig around a number, SELECT new game.
- **Saving:** kept in `games/mines.json`.

[← Back to the README](../README.md)
