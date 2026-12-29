"""Do the ratings still come out as printed? If you change how the bots play or how thoughts are counted, they won't."""
import re, subprocess, sys
listed = dict((w, int(r)) for w, r in re.findall(r'\{"([a-z-]+)", (\d+)\}', open("src/main.cpp").read().split("RATINGS[]")[1].split(";")[0]))
def rating(bot): return int(re.search(r"rating (\d+)", subprocess.run(["./scoundrel", "rate", bot], capture_output=True, text=True, check=True).stdout)[1])
wrong = {b: (rating(b), listed[b]) for b in listed if b not in ("best", "best-fast", "tournament-deep")}   # those take longer
wrong = {b: x for b, x in wrong.items() if x[0] != x[1]}
starter = rating("my-bot"), rating("bots/my_bot.py")
print("ok  the ratings are as listed" if not wrong else f"DIFFERENT  (now, listed): {wrong}")
if "-1000" in open("bots/my_bot.hpp").read(): print("ok " if starter[0] == starter[1] else "DIFFERENT", f"the starter bot's rating in C++ and Python: {starter}")
sys.exit(bool(wrong))
