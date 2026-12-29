"""Checks solveTail in endgame.hpp against a plain Python search that tries everything.
Positions come from `build/stronger tails N`: known decks met at the end of real games."""
import subprocess, sys
from functools import lru_cache
kind = lambda c: 'M' if c < 26 else 'W' if c < 35 else 'P'
val = lambda c: c + 2 if c < 13 else c - 11 if c < 26 else c - 24 if c < 35 else c - 33
@lru_cache(None)
def best(seq, hp, weapon, last, skipped):
    """Most health at the end; 21 = 20 plus the bonus for ending on a potion; 0 = cannot win."""
    out = 0
    if len(seq) > 4 and not skipped: out = best(seq[4:] + seq[:4], hp, weapon, last, True)
    size = min(4, len(seq)); need = min(3, size)
    def go(left, d, hp, weapon, last, drank, potion):
        nonlocal out
        if d == need:
            rest = tuple(left) + seq[4:]
            r = (hp + (hp == 20 and potion)) if not rest else best(rest, hp, weapon, last, False)
            out = max(out, r); return
        for i, c in enumerate(left):
            l, v = left[:i] + left[i+1:], val(c)
            if kind(c) == 'W': go(l, d+1, hp, v, 99, drank, False)
            elif kind(c) == 'P': go(l, d+1, hp if drank else min(20, hp+v), weapon, last, True, True)
            else:
                if hp > v: go(l, d+1, hp-v, weapon, last, drank, False)
                h = hp - max(0, v-weapon)
                if weapon and v < last and h > 0: go(l, d+1, h, weapon, v, drank, False)
    go(list(seq[:size]), 0, hp, weapon, last, False, False)
    return out
n = sys.argv[1] if len(sys.argv) > 1 else '300'
same = worse = cheat = won = 0
for line in subprocess.run(['build/stronger', 'tails', n], capture_output=True, text=True, check=True).stdout.splitlines():
    f = list(map(int, line.split())); mine, wide, hp, weapon, last, skipped, *seq = f
    best.cache_clear(); truth = best(tuple(seq), hp, weapon, last, bool(skipped)); won += truth > 0
    if wide > truth or mine > truth: cheat += 1
    elif wide == truth: same += 1
    else: worse += 1
print(f'{same} same best result, {worse} missed a better one, {cheat} claimed too much (must be 0); {won} winnable')
sys.exit(cheat > 0)
