// Does skipping more often help, since skipped cards are cards you know?
//   skip_lots quick GAMES                 the quick player (with the solver), liking skips more and more
//   skip_lots strong GAMES MODE ...       the endgame bot, light setting, same decks for every mode
//       MODE: 0 = its own choice, never, always, first:K (skip the first K chances), +X (skips look X points better, -X worse)
//   SEED picks the decks (3), EFFORT the thinking time (30; the best bot has 150)
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <thread>
#include "bots.hpp"
struct Tally { int won = 0, skips = 0, score = 0, known = 0, cardsKnown = 0, dead = 0; };
template <class F> static std::vector<Tally> all(int n, uint64_t seed, F play) {
  std::vector<Tally> out(n); std::atomic<int> next{0}; std::vector<std::thread> p;
  for (unsigned t = 0; t < std::thread::hardware_concurrency(); t++) p.emplace_back([&] { for (int i; (i = next++) < n;) {
    uint8_t c[DECK]; Rng d(seed, i, 0), own(seed, i, 1); Game::shuffle(c, d); Game g(c, {}); play(g, own, out[i]);
    out[i].won = g.won; out[i].skips = g.skips; out[i].score = g.score(); out[i].dead = !g.won && !out[i].known; } });
  for (auto& x : p) x.join();
  return out;
}
static void note(const Game& g, Tally& t) { if (!t.known && !g.unseen() && g.deckSize()) t.known = 1, t.cardsKnown = g.deckSize() + g.roomSize; }
static void print(const char* name, const std::vector<Tally>& v, const std::vector<Tally>* base) {
  double n = v.size(), w = 0, s = 0, k = 0, c = 0, sc = 0, d = 0; int up = 0, dn = 0;
  for (size_t i = 0; i < v.size(); i++) { w += v[i].won; s += v[i].skips; k += v[i].known; c += v[i].cardsKnown; sc += v[i].score; d += v[i].dead; if (base) up += v[i].won > (*base)[i].won, dn += v[i].won < (*base)[i].won; }
  printf("%-10s wins %5.1f%%  score %6.1f  skips %4.1f  dies before the deck is known %5.1f%%  cards left when known %4.1f", name, 100 * w / n, sc / n, s / n, 100 * d / n, c / std::max(1., k));
  if (base) printf("  vs own choice +%d -%d", up, dn);
  puts(""); fflush(stdout);
}
int main(int argc, char** argv) {
  std::string mode = argc > 1 ? argv[1] : ""; int n = argc > 2 ? atoi(argv[2]) : 1000;
  if (mode == "quick") {
    for (double like : {-1000., -8., -4., -2., 0., 2., 4., 8., 16., 1000.}) {
      EndRule r; r.w.p[13] -= like; r.late.p[13] -= like;   // p[13] is the price of a skip
      auto v = all(n, 3, [&](Game& g, Rng&, Tally& t) {
        std::vector<Move> line; while (!g.over) { note(g, t); if (!g.unseen() && g.deckSize() && solveTail(g, 30, false, &line)) for (Move m : line) g.play(m); else playPlan(g, quickPlan(g, r)); } });
      char b[20]; snprintf(b, 20, like == 0 ? "evolved" : like < -99 ? "never" : like > 99 ? "always" : "%+g", like); print(b, v, nullptr);
    }
    return 0;
  }
  std::vector<Tally> base;
  for (int a = 3; a < argc; a++) {
    std::string m = argv[a]; EndRule r; r.effort = getenv("EFFORT") ? atoi(getenv("EFFORT")) : 30; int force = 0; bool never = m == "never";
    if (m == "always") force = 99, r.w.p[13] = r.late.p[13] = -1000;   // its imagined games always skip too
    if (never) r.w.p[13] = r.late.p[13] = 1000;
    if (m.rfind("first:", 0) == 0) force = atoi(m.c_str() + 6);
    if (m[0] == '+' || m[0] == '-') r.skipBonus = atof(m.c_str()) / 100;
    auto v = all(n, getenv("SEED") ? atoi(getenv("SEED")) : 3, [&](Game& g, Rng& rng, Tally& t) {
      while (!g.over) {
        note(g, t); if (never) g.justSkipped = true;
        if (g.unseen() && !g.justSkipped && g.roomSize == 4 && g.skips < force) { g.play({Move::SKIP, 0, false}); continue; }
        for (Move x : nextMoves(g, r, rng)) if (!g.over) g.play(x);
      } });
    print(m.c_str(), v, a > 3 ? &base : nullptr); if (a == 3) base = v;
  }
}
