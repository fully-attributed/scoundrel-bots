"""Checks the C++ engine against a second, separately written version of the rules.

1. Replays games logged by the C++ engine and re-derives every room, legal-move count,
   health, weapon and score from the deck alone.
2. Checks the examples printed in the official rules.
3. Plays random games purely in Python and compares the statistics.
"""
import json, random, subprocess, sys
from collections import Counter

RANK = {**{str(n): n for n in range(2, 11)}, "J": 11, "Q": 12, "K": 13, "A": 14}
val = lambda c: RANK[c[:-1]]
suit = lambda c: c[-1]
is_monster = lambda c: suit(c) in "CS"


class Table:
    def __init__(self, deck, or_equal=False, health=20):
        self.dungeon, self.room, self.or_equal = list(deck), [], or_equal
        self.health, self.cap, self.weapon, self.pile = health, health, None, []   # pile = monsters on the weapon
        self.faced, self.drank, self.avoided = 0, False, False
        self.status, self.score, self.rooms_done = "playing", None, 0
        self.fill()

    def fill(self):
        while len(self.room) < 4 and self.dungeon:
            self.room.append(self.dungeon.pop(0))

    def may_use_weapon(self, c):
        if self.weapon is None: return False
        if not self.pile: return True
        return val(c) <= val(self.pile[-1]) if self.or_equal else val(c) < val(self.pile[-1])

    def options(self):
        o = [("take", c, w) for c in self.room for w in ([False, True] if is_monster(c) and self.may_use_weapon(c) else [False])]
        if self.faced == 0 and not self.avoided and len(self.room) == 4: o.append(("skip", None, False))
        return o

    def do(self, what, card=None, armed=False):
        assert (what, card, armed) in self.options(), (what, card, armed, self.options())
        if what == "skip":
            self.dungeon += self.room; self.room = []; self.avoided = True; self.fill(); return
        self.room.remove(card); self.faced += 1
        if suit(card) == "D": self.weapon, self.pile = card, []
        elif suit(card) == "H":
            if not self.drank: self.health = min(self.cap, self.health + val(card))
            self.drank = True
        elif armed:
            self.health -= max(0, val(card) - val(self.weapon)); self.pile.append(card)
        else: self.health -= val(card)
        if self.health <= 0:
            self.health, self.status = 0, "dead"
            self.score = -sum(val(c) for c in self.room + self.dungeon if is_monster(c))
        elif not self.room and not self.dungeon:
            self.status = "won"
            self.score = self.health + (val(card) if self.health == self.cap and suit(card) == "H" else 0)
        elif self.faced == 3:
            self.faced, self.drank, self.avoided = 0, False, False
            self.rooms_done += 1; self.fill()


FULL = [r + s for s in "CS" for r in RANK] + [str(n) + s for s in "DH" for n in range(2, 11)]
assert len(FULL) == 44 and sum(val(c) for c in FULL if is_monster(c)) == 208


def check_replays(strategy, first, count, *flags):
    out = subprocess.run(["./scoundrel", "replay", strategy, "--game", str(first), "--count", str(count), *flags],
                         capture_output=True, text=True, check=True).stdout.splitlines()
    assert len(out) == count
    steps = won = bonus = 0
    for line in out:
        g = json.loads(line)
        assert sorted(g["deck"]) == sorted(FULL)
        t = Table(g["deck"], g["orEqual"], g["startHealth"])
        for s in g["steps"]:
            assert t.status == "playing" and t.room == s["cards"] and t.rooms_done + 1 == s["room"]
            assert len(t.options()) == s["options"], (g["game"], s, t.options())
            t.do(s["do"], s.get("card"), s.get("withWeapon", False))
            assert t.health == s["health"]
            assert (val(t.weapon) if t.weapon else 0) == s["weapon"]
            assert (val(t.pile[-1]) if t.pile else 0) == s["weaponLast"]
            steps += 1
        assert t.status == ("won" if g["won"] else "dead") and t.score == g["score"]
        won += g["won"]; bonus += t.score > t.cap
    print(f"ok  {count} {strategy} games {' '.join(flags)} replayed step by step ({steps} moves, {won} wins, {bonus} with the potion bonus)")


def rule_examples():
    def fight(weapon, *monsters):
        t = Table([weapon, *monsters] + [c for c in FULL if c not in (weapon, *monsters)])
        t.do("take", weapon)
        return t
    t = fight("5D", "3C", "JS", "2C"); t.do("take", "3C", True); assert t.health == 20
    t = fight("5D", "JS", "3C", "2C"); t.do("take", "JS", True); assert t.health == 14
    t = fight("5D", "QS", "6C", "2C"); t.do("take", "QS", True); assert t.may_use_weapon("6C")
    t = fight("5D", "6C", "QS", "2C"); t.do("take", "6C", True); assert not t.may_use_weapon("QS") and not t.may_use_weapon("6S") and t.may_use_weapon("5C")
    print("ok  the worked examples in the official rules")


def compare_stats(n=200000):
    rnd = random.Random(7); died, scores = Counter(), 0
    for _ in range(n):
        d = FULL[:]; rnd.shuffle(d); t = Table(d)
        while t.status == "playing": t.do(*rnd.choice(t.options()))
        died[t.rooms_done + 1] += 1; scores += t.score
    c = json.loads(subprocess.run(["./scoundrel", "run", "random", "--games", "10000000"], capture_output=True, text=True).stdout)
    for room in range(1, 8):
        a, b = died[room] / n, c["diedInRoom_1to15"][room - 1] / c["games"]
        sigma = (b * (1 - b) / n) ** .5
        assert abs(a - b) < 4.5 * sigma, (room, a, b)
    assert abs(scores / n - c["meanScore"]) < 0.2
    print(f"ok  {n} games played in Python match: mean score {scores/n:.2f} vs {c['meanScore']:.2f}")


rule_examples()
for s in ("random", "random-coin", "random-armed"):
    check_replays(s, 0, 5000); check_replays(s, 0, 5000, "--or-equal")
check_replays("evolved", 0, 3000); check_replays("tournament", 0, 40)
check_replays("greedy", 0, 3000); check_replays("ahead-1", 0, 100)
check_replays("simple-rule", 0, 1000); check_replays("advisor-wins", 0, 20); check_replays("best-fast", 0, 30)
# Random never wins from 20 health, so give it more to test winning and the potion bonus.
check_replays("random", 0, 5000, "--health", "120")
if len(sys.argv) > 1:   # also replay chosen game numbers, e.g. winners
    for i in sys.argv[2:]: check_replays(sys.argv[1], int(i), 1)
compare_stats()
