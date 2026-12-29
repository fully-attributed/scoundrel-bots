// How many decks can be won if you see every card? solve [--decks N] [--from I] [--seed S]
// The search is in solve.hpp. Every win found is replayed through the real engine before it counts.
#include "solve.hpp"

int main(int argc, char** argv) {
  int decks = 1000, from = 0; uint64_t seed = 1; size_t most = 3000000;
  for (int i = 1; i + 1 < argc; i += 2) {
    std::string a = argv[i];
    if (a == "--decks") decks = atoi(argv[i + 1]); else if (a == "--from") from = atoi(argv[i + 1]);
    else if (a == "--seed") seed = strtoull(argv[i + 1], 0, 10); else if (a == "--width") most = strtoull(argv[i + 1], 0, 10);
  }
  std::vector<Verdict> verdict(decks, UNKNOWN); std::vector<int> order(decks), rest;
  for (int i = 0; i < decks; i++) order[i] = i;
  for (size_t width : WIDTHS) {
    if (width > most) break;
    std::atomic<size_t> next{0}; std::vector<std::thread> pool;
    unsigned threads = width > 1000000 ? 2 : width > 100000 ? 5 : std::thread::hardware_concurrency();   // memory
    for (unsigned t = 0; t < threads; t++) pool.emplace_back([&] {
      for (size_t i; (i = next++) < order.size();) {
        int d = order[i]; uint8_t cards[DECK]; Rng rng(seed, from + d, 0); Game::shuffle(cards, rng);
        std::vector<Move> line; size_t widest;
        verdict[d] = search(positionOf(cards), width, line, widest);
        if (verdict[d] == WIN) {
          Game g(cards, {});
          for (Move m : line) { Move ok[9]; int n = g.legal(ok); bool legal = false; for (int j = 0; j < n; j++) legal |= ok[j].type == m.type && ok[j].slot == m.slot && ok[j].weapon == m.weapon; if (!legal) { fprintf(stderr, "deck %d: illegal line\n", d); abort(); } g.play(m); }
          if (!g.won) { fprintf(stderr, "deck %d: line does not win\n", d); abort(); }
        }
      }
    });
    for (auto& p : pool) p.join();
    rest.clear(); for (int d : order) if (verdict[d] == UNKNOWN) rest.push_back(d);
    fprintf(stderr, "width %zu: %zu decks left undecided\n", width, rest.size());
    order = rest; if (order.empty()) break;
  }
  int n[3] = {}; for (auto v : verdict) n[v]++;
  printf("{\n  \"seed\": %llu, \"firstGame\": %d, \"decks\": %d, \"weaponRule\": \"lower\",\n  \"winnable\": %d, \"impossible\": %d, \"undecided\": %d,\n", (unsigned long long)seed, from, decks, n[WIN], n[IMPOSSIBLE], n[UNKNOWN]);
  for (Verdict v : {IMPOSSIBLE, UNKNOWN}) { printf("  \"%s\": [", v == IMPOSSIBLE ? "impossibleGames" : "undecidedGames"); bool c = false; for (int d = 0; d < decks; d++) if (verdict[d] == v) printf("%s%d", c ? ", " : "", from + d), c = true; printf("]%s\n", v == IMPOSSIBLE ? "," : ""); }
  printf("}\n");
}
