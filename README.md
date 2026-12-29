# Can you beat 83%?

This is the code from the [Fully Attributed](https://fullyattributed.com) video about solving Scoundrel, a card game you play alone against a dungeon. People win about 8% of their games. The best bot here wins about 83%.

It has a fast simulator, every bot from the video, and an empty spot for yours.

You can play the game yourself at [fullyattributed.com/play/scoundrel](https://fullyattributed.com/play/scoundrel/).

## Get it running

You need a C++ compiler and `make`. Python 3 is only needed for Python bots and the checks.

- **Mac:** run `xcode-select --install` once
- **Linux:** `sudo apt install build-essential`, or the same for your system
- **Windows:** use [WSL](https://learn.microsoft.com/windows/wsl/install), then follow the Linux line

```
make
./scoundrel try evolved
```

`try` plays 2,000 games and shows where a bot ranks. `rate` gives it a [rating](#get-a-rating). `./scoundrel list` shows all the bots.

## Write a bot

Open one of these. Both hold the same small bot, and it wins about 1 game in 280.

| language | edit | then run |
|---|---|---|
| C++ (fastest) | `bots/my_bot.hpp` | `make && ./scoundrel try my-bot` |
| Python | `bots/my_bot.py` | `./scoundrel try bots/my_bot.py` |

The simulator works out every way to play the room. You write `score()`, which says how good each one is, and the best one gets played. The comments at the top of each file list what you can use.

**First thing to try:** count *all* the monsters still in the deck, the potions and weapons too, and how fresh your weapon is. `SimpleRule` in `src/bots.hpp` does this in a few lines, and wins 16%.

**Want full control?** Choose every card yourself with `Strategy` in C++ (see `src/strategy.hpp`) or `play_moves` in Python.

**Another language?** A bot can be any program that reads a line and answers with a line. `bots/scoundrel.py` explains how.

## The scores to beat

| bot | wins | average score | how it thinks |
|---|---|---|---|
| `random` | 0% | −176 | picks any legal move |
| `greedy` | 0.002% | −80 | keeps the most health |
| `greedy-left` | 0.75% | −60 | health, minus the monsters still left |
| *average human* | *7.7%* | | |
| `simple-rule` | 16% | −45 | five things to add up |
| *humans with 1,000+ games* | *17.4%* | | |
| `evolved` | 26% | −36 | 14 weights, found by evolution |
| `ahead-end` | 31% | −16 | plays out 100 random futures per option |
| `advisor` | 41% | −13 | the same, with `evolved` playing the futures |
| `advisor-wins` | 55% | −43 | only wins count |
| `tournament` | 65% | −25 | more futures for the closest options |
| `tournament-deep` | 69% | −22 | the same, thinking longer |
| **`best`** | **83%** | **−5** | also solves the end, once every card left is known |
| *seeing every card* | *99%* | | the most anyone could win |

`best` took about 20 minutes for its 2,000 games on an Apple M5. For a quicker look, add `--games 100`, or use `best-fast` (79%).

The human numbers come from the makers of the app *Scoundrel: The Descent*: [Odds of winning](https://www.scoundrelcardgame.com/odds-of-winning).

## Get a rating

Winning more by thinking for an hour isn't that clever. So there's a second score, which isn't in the video:

```
./scoundrel rate my-bot
```

Every bot plays the same 50 decks. It starts at 1000, and then:

- **+10** for every 1% of games it wins
- **+10** for every point of its average score (so a minus score pulls it down)
- **−50** every time it thinks ten times as much

One *thought* is one way to play a room, tried in the bot's head. They're counted, not timed, so a faster computer doesn't help.

| bot | rating | thoughts per game |
|---|---|---|
| `my-bot`, before you change it | 216 | 311 |
| `greedy` | 27 | 297 |
| `simple-rule` | 625 | 501 |
| `evolved` | 781 | 604 |
| `advisor` | 933 | 5.5 million |
| `tournament` | 935 | 4.8 million |
| `tournament-deep` | 1088 | 60 million |
| `best` | 1329 | 270 million |
| `best-fast` | **1421** | 52 million |

So `best-fast` is the one to beat here: it thinks a fifth as much as `best`. But 50 decks is a small test, and luck can easily move a rating by 100. Use `try` to find out which bot really wins more.

If you use the helpers, your thoughts are counted for you. That covers `eachPlan` and playing on a copy of the game in C++, and `plans()` in Python. If your bot tries rooms in its own way, call `think()` for each one. Nobody checks, so be honest.

## Did you really beat it?

1. **Play enough games.** 2,000 games can be off by 2% either way, just by luck. `try` shows the likely range.
2. **Use new decks.** If you tuned your bot on the usual decks, test it on others: `--seed 2`.
3. **Make sure it isn't peeking.** This shuffles the face-down cards after every move, so knowing their order is worthless. A fair bot scores about the same.
   ```
   ./scoundrel run my-bot --games 2000 --fog --out fog.json
   ```

If it still beats 83%, open an issue or a pull request with your bot. I'd love to see it.

## The rules used here

These are the official v1.0 rules (2011). Where they leave room for doubt:

- A used weapon can only hit a monster **strictly lower** than the last one it killed. Add `--or-equal` to `run` to allow equal ones. (`best`, `best-fast` and Python bots that use `play_rooms` always play by the strict rule.)
- A skipped room goes to the bottom of the deck in the order it was dealt, so you know what's coming back.
- The last room has only 2 cards, and you face both.
- If you die, your score is minus all the monsters you haven't faced yet. If you win, it's your health. If you finish on full health and your last card is a potion, you also add that potion.

## What's in here

| | |
|---|---|
| `bots/` | your bot, in C++ or Python |
| `src/game.hpp` | the rules, and nothing else |
| `src/bots.hpp` | every bot in the video. The thinking is in `greedy.hpp`, `tournament.hpp` and `endgame.hpp` |
| `src/solve.hpp` | can this deck be won, if you see every card? |
| `experiments/` | the programs behind the video's other numbers |
| `checks/` | a second version of the rules in Python, and other double-checks |
| `results/` | the raw results, explained in [RESULTS.md](RESULTS.md) |

`make -j4 test` runs the checks, which takes about a minute.

Game 7 always has the same deck, whichever bot plays it. So you can compare two bots on equal luck, or watch any game move by move: `./scoundrel replay best --game 7`.

## Credits

Scoundrel was designed by Zach Gage and Kurt Bieg. This project isn't connected to them.

The code is under the [MIT license](LICENSE), so you can use it for anything.
