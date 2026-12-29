"""What does a strategy actually do? Replays games and counts its habits."""
import json, subprocess, sys
from collections import Counter
from concurrent.futures import ThreadPoolExecutor
R = {**{str(n): n for n in range(2, 11)}, "J": 11, "Q": 12, "K": 13, "A": 14}
val = lambda c: R[c[:-1]]; mon = lambda c: c[-1] in "CS"
def chunk(a):
    s, i, n = a
    return [json.loads(l) for l in subprocess.run(["./scoundrel", "replay", s, "--game", str(i), "--count", str(n)], capture_output=True, text=True, check=True).stdout.splitlines()]
def study(s, games, size):
    with ThreadPoolExecutor(10) as ex: G = [g for part in ex.map(chunk, [(s, i, size) for i in range(0, games, size)]) for g in part]
    c = Counter(); bare = Counter(); met = Counter(); first = Counter()
    for g in G:
        hp = 20; prev = None; rooms = {}
        for st in g["steps"]:
            cards, new = st["cards"], len(st["cards"]) == 4
            weapon, last = (prev["weapon"], prev["weaponLast"]) if prev else (0, 0)
            if new and st["options"] and not (prev and prev["do"] == "skip"):
                k = sum(map(mon, cards)); c["offer", k] += 1; c["offers"] += 1
                if st["do"] == "skip": c["skip", k] += 1; c["skips"] += 1
            if st["do"] == "take":
                x = st["card"]
                if mon(x):
                    v = val(x); met[v] += 1; usable = weapon and (not last or v < last)
                    if not st["withWeapon"]: bare[v] += 1
                    if usable:
                        c["usable"] += 1; c["held back"] += not st["withWeapon"]
                        if v <= 5: c["small usable"] += 1; c["small bare"] += not st["withWeapon"]
                    if st["withWeapon"] and not last: first[v] += 1
                    c["bare damage"] += 0 if st["withWeapon"] else v; c["armed damage"] += max(0, v - weapon) if st["withWeapon"] else 0
                if x[-1] == "H": c["potions"] += 1; c["wasted potions"] += st["health"] == hp; c["healed"] += st["health"] - hp
                if x[-1] == "D":
                    c["weapons"] += 1; c["downgrades"] += weapon > val(x)
            hp = st["health"]; prev = st
            if st["do"] == "take" and len(cards) == 2 and st["room"] < 15:
                left = [y for y in cards if y != st["card"]][0]; c["left"] += 1
                if mon(left): c["left monster"] += 1; c["left value"] += val(left); c["left big"] += val(left) >= 11
                elif left[-1] == "H": c["left potion"] += 1
                else: c["left weapon"] += 1
    n = len(G); w = sum(g["won"] for g in G)
    print(f"\n{s}: {n} games, {w/n:.1%} won")
    print(f"  skips {c['skips']/n:.1f} per game, {c['skips']/c['offers']:.0%} of chances; by monsters in the room:", {k: f"{c['skip',k]/max(1,c['offer',k]):.0%}" for k in range(5)})
    print(f"  leaves: monster {c['left monster']/c['left']:.0%} (big J-A {c['left big']/c['left']:.0%}, average {c['left value']/max(1,c['left monster']):.1f}), potion {c['left potion']/c['left']:.0%}, weapon {c['left weapon']/c['left']:.0%}")
    print(f"  weapon allowed but bare hands used {c['held back']/c['usable']:.0%}; on monsters of 5 or less {c['small bare']/max(1,c['small usable']):.0%}")
    print(f"  bare hands by monster value:", {v: f"{bare[v]/met[v]:.0%}" for v in sorted(met)})
    print(f"  first kill of a new weapon: average {sum(k*x for k,x in first.items())/max(1,sum(first.values())):.1f}")
    print(f"  per game: healed {c['healed']/n:.1f}, potions that healed nothing {c['wasted potions']/n:.2f} of {c['potions']/n:.2f}, weapons taken {c['weapons']/n:.1f}, swapped for a lower one {c['downgrades']/n:.1f}, damage bare {c['bare damage']/n:.1f} armed {c['armed damage']/n:.1f}")
study("greedy", 5000, 500); study("best-fast", 1500, 15)
