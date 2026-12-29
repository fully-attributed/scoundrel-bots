"""Wins and time for each look-ahead depth and number of imagined futures. Same 1,000 decks for all."""
import json, subprocess, time
rows = []
for futures in (100, 500, 1000):
    for rooms in (1, 2, 3, 15):
        t = time.time()
        d = json.loads(subprocess.run(["./scoundrel", "run", f"ahead:{rooms}:{futures}", "--games", "1000"], capture_output=True, text=True, check=True).stdout)
        rows.append({"roomsAhead": "end" if rooms == 15 else rooms, "futures": futures, "games": 1000, "wins": d["wins"], "winRate": d["winRate"], "winRate95": d["winRate95"], "secondsFor1000Games": round(time.time() - t, 1)})
        print(rows[-1], flush=True)
        json.dump({"machine": "Apple M5, all 10 cores", "goal": "health minus monsters left", "rows": rows}, open("results/ahead-futures.json", "w"), indent=1)
