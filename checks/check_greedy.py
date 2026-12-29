"""Second, separate version of the greedy bot, using the Python rules in check.py's
Table. Prints rooms cleared, to compare with the C++ `greedy`, and why it dies."""
import random, sys, copy
from concurrent.futures import ProcessPoolExecutor
src = open("checks/check.py").read(); exec(src[:src.index("def check_replays")])

def ends(t, path=()):
    """every finished way to play the current room, as (table, moves)"""
    done = t.rooms_done
    for o in t.options():
        if o[0] == "skip": continue
        u = Table.__new__(Table); u.__dict__ = {**t.__dict__, "room": t.room[:], "dungeon": t.dungeon[:], "pile": t.pile[:]}
        u.do(*o)
        if u.status == "dead": continue
        if u.status == "won" or u.rooms_done > done: yield u, path + (o,)
        else: yield from ends(u, path + (o,))

def worth(u):
    return (u.status == "won", u.health, val(u.weapon) if u.weapon else 0, val(u.pile[-1]) if u.pile else 15 if u.weapon else 0)

def play(seed):
    rnd = random.Random(seed); d = FULL[:]; rnd.shuffle(d); t = Table(d); left = []
    while True:
        best = max(ends(t), key=lambda e: worth(e[0]), default=None)
        if best: t = best[0]; left.append(val(t.room[0]) if t.room and is_monster(t.room[0]) else 0)
        elif ("skip", None, False) in t.options(): t.do("skip")
        else: break
        if t.status == "won": return 15, 1, left, 0, 0
    big = [val(c) for c in t.room if is_monster(c)]
    return t.rooms_done, 0, left, sum(big), t.health

if __name__ == "__main__":
    n = 6000
    with ProcessPoolExecutor(8) as ex: r = list(ex.map(play, range(n), chunksize=50))
    print(f"python greedy: {sum(x[1] for x in r)} wins in {n}, {sum(x[0] for x in r)/n:.2f} rooms cleared")
    carried = [v for x in r for v in x[2]]
    print(f"card left behind is a monster {sum(v > 0 for v in carried)/len(carried):.0%} of the time, average value {sum(carried)/max(1,sum(v>0 for v in carried)):.1f}; an average monster is 8.0")
    print(f"left behind a J, Q, K or A: {sum(v >= 11 for v in carried)/len(carried):.0%}")
    lost = [x for x in r if not x[1]]
    print(f"in the room that kills it: monsters worth {sum(x[3] for x in lost)/len(lost):.1f}, health {sum(x[4] for x in lost)/len(lost):.1f}")
