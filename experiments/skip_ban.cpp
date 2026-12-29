// Is skipping rooms without monsters really a good idea? Forbids it and compares.
#include <atomic>
#include <cmath>
#include <cstdio>
#include <thread>
#include "bots.hpp"
// the endgame bot (light setting), but the real player may not skip rooms with <= ban monsters. justSkipped is set so the option disappears.
int main() {
  const int N = 2000; int base[N]; EndRule rule; rule.effort = 30;
  for (int ban : {-1, 0}) {
    std::atomic<int> next{0}; int win[N]; std::atomic<int> skips{0}; std::vector<std::thread> p;
    for (int t = 0; t < int(std::thread::hardware_concurrency()); t++) p.emplace_back([&] { for (int i; (i = next++) < N;) {
      uint8_t c[DECK]; Rng d(1, i, 0), r(1, i, 1); Game::shuffle(c, d); Game g(c, {});
      while (!g.over) { int m = 0; for (int k = 0; k < g.roomSize; k++) m += kindOf(g.room[k]) == MONSTER; if (m <= ban) g.justSkipped = true; for (Move x : nextMoves(g, rule, r)) if (!g.over) g.play(x); }
      win[i] = g.won; skips += g.skips; } });
    for (auto& x : p) x.join();
    int w = 0, up = 0, dn = 0; for (int i = 0; i < N; i++) { if (ban < 0) base[i] = win[i]; w += win[i]; up += win[i] > base[i]; dn += win[i] < base[i]; }
    printf("may not skip rooms with <= %d monsters: %.1f%% wins, %.1f skips per game, vs base +%d -%d, z %.1f\n", ban, 100. * w / N, double(skips) / N, up, dn, up + dn ? (up - dn) / std::sqrt(double(up + dn)) : 0); fflush(stdout);
  }
}
