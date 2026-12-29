# The numbers, and how to get them again

Raw results are in `results/`. Run everything from the main folder. Decks come from seed 1 unless it says otherwise. The evolved weights never saw those decks. Another computer could differ by a game here and there, because of tiny rounding differences.

## The bots

`./scoundrel run <bot> --games N --out file.json` writes everything about a bot: wins, scores, where it dies, and which monster kills it.

| bot | games | wins | average score |
|---|---|---|---|
| `random` | 1,000,000,000 | 0 | −176.0 |
| `greedy` | 3,000,000 | 73 | −80 |
| `greedy-left` | 1,000,000 | 0.75% | −59.5 |
| `simple-rule` | 200,000 | 16.0% | −45.2 |
| `evolved` | 200,000 | 26.0% | −35.5 |
| `ahead-end` | 3,000 | 30.6% | −15.9 |
| `advisor` | 4,000 | 40.9% | −12.7 |
| `advisor-wins` | 4,000 | 55.3% | −42.6 |
| `greedy-wins` | 4,000 | 12.9% | −111.1 |
| `tournament` | 10,000 | 65.0% | −25.1 |
| `tournament-deep` | 2,000 | 69.5% | −21.7 |
| `best` | 2,000 | 82.75% (±1.7) | −4.7 (±2.0) |

**How often would `random` win?** About 1 in 550 trillion, too rare to see even in a billion games. Winning is a chain of smaller steps, one per room, and each step is common enough to measure. So you copy the survivors after every room, play on from there, and multiply the odds. This is called multilevel splitting.

```
./scoundrel rare random --count 100 --games 500000 --tilt 0.2
```

## Looking ahead

Changing the goal helped more than looking further. Each option gets 100 random futures.

| looks ahead | goal: health | goal: health minus monsters left |
|---|---|---|
| this room only | 0.002% | 0.75% |
| 1 room | 0.3% | 10% |
| 2 rooms | 0.5% | 20% |
| 3 rooms | | 22% |
| to the end | | 31% |

The rows for 1 to 3 rooms come from `build/every_room sample 1 10000` (put `HEALTH=1` in front for the old goal). There, a room the bot has to skip counts as a room looked at. The bots `health-1`, `ahead-1` and so on don't count it, so theirs differ a little.

- **Every room instead of 100 random ones:** no better. One room ahead wins 10.4% either way, and two rooms 20.0% against 19.9%, at about 100 times the time. `build/every_room exact 2 1000`
- **More futures:** looking to the end goes from 31% with 100 futures to 37% with 1,000, for 10 times the time. `./scoundrel run ahead:15:1000 --games 1000`

## When every card is visible

`build/solve --decks 1000000` takes about 8 minutes on 10 cores.

- **989,611 of 1,000,000 decks can be won.** The other 10,389 can't, whatever you do. Every win was replayed through the real rules. For every impossible deck, all ways to play were tried or ruled out.
- **A second program agreed** on the first 102 impossible decks: `python3 checks/check_impossible.py 0 102`
- **5.8% of first rooms are deadly:** 7,902 of 135,751 kill you however you play. Two in a row, so that skipping doesn't help, happens in 1 of 457 decks. `python3 experiments/first_rooms.py`
- **Where bots throw it away:** `build/forced thrown greedy` finds the room in which a game became impossible to win. The greedy bot plays on for about 6 more rooms.

## Solving the end

Skipped cards go to the bottom in an order you know. Once you've seen every other card, there's no luck left, and the rest is a puzzle. That happens in 906 of 1,000 games, with 17.7 cards to go on average. `build/stronger when 1000`

The solver keeps only the most promising positions, so it could miss a win. Against a plain search that tries everything, on 800 real endings, it found the best result 799 times and never claimed too much. `python3 checks/check_endgame.py 800`

**What each step adds**, on 1,000 other decks with the light setting:

| | wins |
|---|---|
| no solver | 65% |
| solve the real ending | 70% |
| solve the endings of imagined games too | 78% |

**Does it cheat?** With the hidden cards reshuffled after every room, it won 80.2% instead of 79.4%, which is just noise. A bot that peeks on purpose fell from 79% to 37%.

**Points as well as wins:** the average score went from −11.9 to −4.7 by counting each point as 1% of a win, with about the same number of wins. Compare with `build/stronger 2000 1 0 points=0`.

## Two rooms from the video

These are first rooms, with `best` playing the rest of the game, 1,000 games each.

| room | what most people do | skip it | best |
|---|---|---|---|
| 10♦ 9♠ 6♠ 5♠ | 68.8% | **79.1%** | skip it |
| 10♦ 8♦ 3♣ A♠ | 64.3% | 75.2% | **87.4%**: Ace with the weapon, 3 with bare hands |

All 12 ways to play the first room are worse than skipping it (`results/first-room-all-plays.txt`). The rooms were found with `build/traps`.

## What the best bot does differently

From `python3 experiments/habits.py`, with `best-fast`.

| | greedy | best-fast |
|---|---|---|
| leaves a J, Q, K or A for the next room | 75% | 21% |
| skips per game | 2.7 | 5.8 |

- **It skips easy rooms too:** 46% of the rooms without a monster. Forbidding that costs it wins: 80.8% to 79.1%. `build/skip_ban`
- **But skipping every chance it gets is bad:** 79% drops to 58%, because you can't skip twice in a row, and then you're stuck with whatever comes next. `build/skip_lots strong 1000 0 always`

## How big is the game?

| | |
|---|---|
| orders the deck can be in | 44! ≈ 2.7 × 10⁵⁴ |
| ways to play one deck, on average | about 2.2 × 10¹⁹ |
| of those, ways that win | about 5.5 × 10¹⁵ |
| most options in one room | 137 (47 in the first room) |

`build/count rooms` counts the options exactly. `build/count lines` estimates the ways to play a deck, using random dives (Knuth, 1975). `python3 experiments/positions.py` counts the positions.

The monsters add up to 208 damage. You have 20 health and 54 in potions, which is 74, and you need at least 1 left at the end. So weapons have to block at least 135.

## How the weights were found

`evolved` scores a room with 14 weights. `build/tune` makes 100 random bots, keeps the best 12, makes 100 more like them, and repeats. After 5 rounds a typical bot won 4%, after 15 rounds 19%, and after 24 rounds 26%. `build/tune_end` did the same for the quick player inside `best`.
