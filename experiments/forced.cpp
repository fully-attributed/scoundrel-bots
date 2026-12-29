// When does a game become impossible to win? Uses the solver, which sees every card.
//   forced thrown <strategy> [GAMES]   after which room did this strategy lose its last way to win?
//   forced dump <strategy> GAMES       every room start and its verdict, for check_forced.py
//   forced decks GAME GAME ...         for decks nobody can win: how many rooms could anyone survive?
#include <map>
#include "solve.hpp"
#include "bots.hpp"

template <class F> static void parallel(int n, F f) {
  std::atomic<int> next{0}; std::vector<std::thread> pool;
  for (unsigned t = 0; t < std::thread::hardware_concurrency(); t++) pool.emplace_back([&] { for (int i; (i = next++) < n;) f(i); });
  for (auto& p : pool) p.join();
}
static void deckOf(int id, uint8_t* c) { Rng r(1, id, 0); Game::shuffle(c, r); }

int main(int argc, char** argv) {
  std::string mode = argc > 2 ? argv[1] : "";
  if (mode == "decks") {
    int n = argc - 2; std::vector<int> best(n, -1);
    parallel(n, [&](int i) {
      uint8_t c[DECK]; deckOf(atoi(argv[2 + i]), c); std::vector<Move> line; size_t w;
      if (search(positionOf(c), 400000, line, w, false, &best[i]) != IMPOSSIBLE) best[i] = -1;   // too big to finish
    });
    std::map<int, int> h; for (int b : best) h[b]++;
    double sum[3] = {}, plain[3] = {}; const int FIRST = 12;   // cards in the first 12: monster damage, weapons, potions
    for (int i = 0; i < n; i++) { uint8_t c[DECK]; deckOf(atoi(argv[2 + i]), c); for (int j = 0; j < DECK; j++) { int k = kindOf(c[j]); double v = k == MONSTER ? valueOf(c[j]) : 1; if (j < FIRST) sum[k] += v / n; plain[k] += v * FIRST / DECK / n; } }
    printf("first %d cards: monster damage %.1f (usual %.1f), weapons %.2f (%.2f), potions %.2f (%.2f)\n", FIRST, sum[0], plain[0], sum[1], plain[1], sum[2], plain[2]);
    for (auto [r, k] : h) printf("%s%d rooms: %d\n", r < 0 ? "undecided " : "at most ", r, k);
    return 0;
  }
  if (mode != "thrown" && mode != "dump") { fprintf(stderr, "see the top of forced.cpp\n"); return 1; }
  const Entry* e = nullptr; for (auto& s : STRATEGIES) if (s.name == std::string(argv[2])) e = &s;
  if (!e) { fprintf(stderr, "no such strategy\n"); return 1; }
  int n = argc > 3 ? atoi(argv[3]) : 1000;
  std::vector<int> lost(n), died(n); std::vector<char> won(n), unsure(n);
  parallel(n, [&](int id) {
    uint8_t c[DECK]; deckOf(id, c); Game g(c, {}); auto st = e->make(); st->newGame(); Rng rng(1, id, 1);
    std::vector<State> at;   // the position at the start of each room
    while (!g.over) {
      if (int(at.size()) < g.roomNo) { uint8_t s[DECK]; int k = g.cardsToCome(s); at.push_back(positionOf(s, k, g.hp, g.weapon, g.last)); }
      Move m[9]; int k = g.legal(m); g.play(st->choose(g, m, k, rng));
    }
    if (mode == "dump") {
      std::string out;
      for (State& a : at) {
        out += std::to_string(decide(a)) + " " + std::to_string(a.hp) + " " + std::to_string(a.weapon) + " " + std::to_string(a.last);
        for (int i = 0; i < a.n; i++) out += " " + std::to_string(a.seq[i]);
        out += "\n";
      }
      fputs(out.c_str(), stdout); return;
    }
    won[id] = g.won; died[id] = g.roomNo;
    if (g.won) { lost[id] = 99; return; }
    // Once lost, always lost: binary search for the first room that starts lost.
    int lo = 0, hi = int(at.size());
    while (lo < hi) { int mid = (lo + hi) / 2; Verdict v = decide(at[mid]); unsure[id] |= v == UNKNOWN; if (v == WIN) lo = mid + 1; else hi = mid; }
    lost[id] = lo;   // 0: the deck itself. r: could still be won at the start of room r, but not after playing it.
  });
  if (mode == "dump") return 0;
  int wins = 0, open = 0; double gap = 0; std::map<int, int> h;
  for (int i = 0; i < n; i++) { wins += won[i]; open += unsure[i]; if (!won[i]) h[lost[i]]++, gap += died[i] - lost[i]; }
  printf("{\"strategy\": \"%s\", \"games\": %d, \"wins\": %d, \"unsure\": %d, \"deckImpossible\": %d, \"roomsPlayedAfterItWasLost\": %.2f, \"thrownInRoom_1to15\": [", e->name, n, wins, open, h[0], gap / std::max(1, n - wins));
  for (int r = 1; r <= LAST_ROOM; r++) printf("%s%d", r > 1 ? ", " : "", h[r]); printf("]}\n");
}
