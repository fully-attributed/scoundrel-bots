"""Second opinion on the decks experiments/solve.cpp calls impossible: a plain search in Python that
tries every way to play, room by room, and only merges positions that are truly identical
(same cards to come, weapon, last kill; keeping the higher health). No pruning."""
import json, subprocess, sys, time
from concurrent.futures import ProcessPoolExecutor
RANK = {**{str(n): n for n in range(2, 11)}, "J": 11, "Q": 12, "K": 13, "A": 14}
LIMIT = 400_000

def plays(cards, need, hp, weapon, last, drank):
    """every (cards left in room, hp, weapon, last) after taking `need` of `cards`"""
    if need == 0:
        yield cards, hp, weapon, last; return
    for i, (kind, v) in enumerate(cards):
        rest = cards[:i] + cards[i + 1:]
        if kind == "w": yield from plays(rest, need - 1, hp, v, 99, drank)
        elif kind == "p": yield from plays(rest, need - 1, hp if drank else min(20, hp + v), weapon, last, True)
        else:
            if hp > v: yield from plays(rest, need - 1, hp - v, weapon, last, drank)
            if weapon and v < last and hp > max(0, v - weapon):
                yield from plays(rest, need - 1, hp - max(0, v - weapon), weapon, v, drank)

def winnable(deck, hp=20, weapon=0, last=99):
    layer = {(tuple(deck), weapon, last): hp}
    while layer:
        nxt = {}
        for (seq, weapon, last), hp in layer.items():
            for s in ([seq, seq[4:] + seq[:4]] if len(seq) > 4 else [seq]):
                for left, h, w, l in set(plays(s[:4], min(3, len(s)), hp, weapon, last, False)):
                    rest = left + s[4:]
                    if not rest: return True
                    if nxt.get((rest, w, l), 0) < h: nxt[rest, w, l] = h
            if len(nxt) > LIMIT: return None
        layer = nxt
    return False

def job(game):
    out = subprocess.run(["./scoundrel", "replay", "random", "--game", str(game)], capture_output=True, text=True, check=True).stdout
    deck = [("m" if c[-1] in "CS" else "w" if c[-1] == "D" else "p", RANK[c[:-1]]) for c in json.loads(out)["deck"]]
    return game, winnable(deck)

if __name__ == "__main__":
    first, count = (int(a) for a in (sys.argv[1:] + ["0", "100"][len(sys.argv) - 1:]))   # FIRST COUNT, in the list of impossible decks
    games = json.load(open("results/open-deck.json"))["impossibleGames"][first:first + count]; t = time.time()
    with ProcessPoolExecutor(5) as ex: res = list(ex.map(job, games))
    print({"agree, impossible": sum(r is False for _, r in res), "DISAGREE": [g for g, r in res if r], "too big for this check": sum(r is None for _, r in res)}, f"{time.time()-t:.0f}s")
