"""The starter bot exists twice, in C++ and in Python. Both must play every game the same way."""
import json, subprocess, sys
def games(bot, *flags):
    out = subprocess.run(["./scoundrel", "replay", bot, "--count", "2000", "--game", "0", *flags], capture_output=True, text=True, check=True).stdout
    return [json.loads(l) for l in out.splitlines()]
a, b = games("my-bot"), games("bots/my_bot.py")
if open("bots/my_bot.hpp").read().count("-1000") == 0: print("note: my_bot.hpp was changed, so the two are expected to differ")
same = sum(x["steps"] == y["steps"] and x["score"] == y["score"] for x, y in zip(a, b))
print(f"{'ok' if same == len(a) == len(b) else 'DIFFERENT'}  {same} of {len(a)} games of the starter bot are the same in C++ and Python")
sys.exit(same != len(a) or len(a) != len(b))
