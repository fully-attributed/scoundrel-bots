"""Pure counting: shuffles, rooms, and how many positions a player can find themselves in.

A position = what the player knows between two rooms: the held card, which cards are gone,
which skipped cards wait at the bottom and in what order, health, weapon, last kill.
Clubs and spades of the same rank count as the same card. Positions are counted whether or
not a player could really survive to reach them, so these are upper bounds.
"""
from fractions import Fraction as F
from math import comb, factorial as f, log10

print(f"shuffles of the 44 cards: 44! = {f(44):.4e}")
print(f"  treating same-rank clubs and spades as one: 44!/2^13 = {f(44) / 2**13:.4e}")
print(f"opening rooms: C(44,4) = {comb(44, 4):,}")
print(f"  no monsters {comb(18,4)/comb(44,4):.2%}, all monsters {comb(26,4)/comb(44,4):.2%}, no weapon {comb(35,4)/comb(44,4):.2%}")
print("damage in the deck 208, health 20 + potions 54 = 74, so weapons must absorb at least", 208 - 73)

RANKS = [(2, "m")] * 13 + [(1, "w")] * 9 + [(1, "p")] * 9   # (copies, kind)


def tables(copies, forced):
    """ways to split the copies of one rank: {(gone, at bottom): weight, held?}"""
    out = {}
    for gone in range(forced, copies + 1):
        for bottom in range(copies - gone + 1):
            for held in range(2 if copies - gone - bottom else 1):
                out[gone, bottom, held] = out.get((gone, bottom, held), 0) + F(1, f(bottom))
    return out


def product(ts):
    poly = {(0, 0, 0): F(1)}
    for t in ts:
        nxt = {}
        for (a, b, h), x in poly.items():
            for (da, db, dh), y in t.items():
                if h + dh <= 1 and a + da <= 42 and b + db <= 28:
                    k = (a + da, b + db, h + dh); nxt[k] = nxt.get(k, 0) + x * y
        poly = nxt
    return poly


# (weapon in hand, last kill): the weapon and that monster must be among the cards already gone.
# All 9 weapons count alike, and all 13 monsters, so three cases cover everything.
def case(weapon, kill):
    ts, w, m = [], weapon, kill
    for copies, kind in RANKS:
        force = 0
        if kind == "w" and w: force, w = 1, 0
        if kind == "m" and m: force, m = 1, 0
        ts.append(tables(copies, force))
    return product(ts)


cases = [(1, case(0, 0)), (9, case(1, 0)), (9 * 13, case(1, 1))]
totals = {}
for faced in range(1, 15):              # rooms already faced
    for skipped in range(0, faced + 1):   # skipped rooms still lying at the bottom, untouched
        gone, bottom = 3 * faced, 4 * skipped
        if gone + bottom + 1 > 44: continue
        n = sum(mult * p.get((gone, bottom, 1), 0) for mult, p in cases) * f(bottom) * 20
        totals[skipped] = totals.get(skipped, 0) + n
print(f"positions, never skipping: {float(totals[0]):.3e}")
print(f"positions, with skips:     {float(sum(totals.values())):.3e}  (before the skipped cards come round again)")
