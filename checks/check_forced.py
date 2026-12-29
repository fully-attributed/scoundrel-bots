"""Second opinion on experiments/forced.cpp: is each mid-game position really winnable, or really lost?
Uses the plain Python search from check_impossible.py on every room start of some greedy games."""
import subprocess, sys
from collections import Counter
from concurrent.futures import ProcessPoolExecutor
from check_impossible import winnable
def job(line):
    v, hp, weapon, last, *cards = map(int, line.split())
    deck = [("m", c % 13 + 2) if c < 26 else ("w", c - 24) if c < 35 else ("p", c - 33) for c in cards]
    if len(deck) > 32: return "skipped, too long for Python"
    r = winnable(deck, hp, weapon, last)
    return "too big for Python" if r is None else ("agree, " if r == (v == 0) else "DISAGREE, ") + ("winnable" if r else "lost")
if __name__ == "__main__":
    out = subprocess.run(["build/forced", "dump", "greedy-left", sys.argv[1] if len(sys.argv) > 1 else "40"], capture_output=True, text=True, check=True).stdout.splitlines()
    with ProcessPoolExecutor(4) as ex: print(Counter(ex.map(job, out)))
