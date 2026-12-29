"""Exact: how often do the opening rooms kill you whatever you do? 20 health, no weapon yet."""
from itertools import combinations, permutations
from collections import defaultdict
CARDS = [("m", v) for v in range(2, 15)] * 2 + [("w", v) for v in range(2, 11)] + [("p", v) for v in range(2, 11)]
def survives(room, hp=20, weapon=0, last=99, drank=False, need=3):
    if need == 0: return True
    for i, (k, v) in enumerate(room):
        rest = room[:i] + room[i + 1:]
        if k == "w": ok = survives(rest, hp, v, 99, drank, need - 1)
        elif k == "p": ok = survives(rest, hp if drank else min(20, hp + v), weapon, last, True, need - 1)
        else: ok = (hp > v and survives(rest, hp - v, weapon, last, drank, need - 1)) or (weapon and v < last and hp > max(0, v - weapon) and survives(rest, hp - max(0, v - weapon), weapon, v, drank, need - 1))
        if ok: return True
    return False
memo = {}; deadly = []; total = 0
for r in combinations(range(44), 4):
    total += 1; key = tuple(sorted(CARDS[i] for i in r))
    if key not in memo: memo[key] = survives(key)
    if not memo[key]: deadly.append(sum(1 << i for i in r))
print(f"rooms that kill a fresh player: {len(deadly)} of {total} = {len(deadly)/total:.2%}")
print("with a weapon or potion in them:", sum(any(m >> i & 1 for i in range(26, 44)) for m in deadly))
pairs = sum(1 for a, b in combinations(deadly, 2) if not a & b) if len(deadly) < 12000 else None
if pairs is not None:
    import math
    print(f"both the first and the second room are deadly: {2*pairs/(total*math.comb(40,4)):.4%}, 1 in {total*math.comb(40,4)/(2*pairs):.0f}")
