"""With a weapon that can still kill a 7 or higher, how often does a bot fight small monsters bare-handed?"""
import json, subprocess, sys
from collections import Counter
from concurrent.futures import ThreadPoolExecutor
R = {**{str(n): n for n in range(2, 11)}, "J": 11, "Q": 12, "K": 13, "A": 14}
who, games = sys.argv[1], int(sys.argv[2])
def chunk(i): return [json.loads(l) for l in subprocess.run(["./scoundrel", "replay", who, "--game", str(i), "--count", "10"], capture_output=True, text=True, check=True).stdout.splitlines()]
bare, met = Counter(), Counter()
with ThreadPoolExecutor(10) as ex:
    for part in ex.map(chunk, range(0, games, 10)):
        for g in part:
            prev = None
            for st in g["steps"]:
                if prev and st["do"] == "take" and st["card"][-1] in "CS":
                    v, last = R[st["card"][:-1]], prev["weaponLast"] or 99
                    if prev["weapon"] and last > 7 and v < last: met[v] += 1; bare[v] += not st["withWeapon"]
                prev = st
print(who, games, "games:", {v: f"{bare[v]/met[v]:.0%} of {met[v]}" for v in range(2, 8)})
