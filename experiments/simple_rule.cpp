// Finds the numbers in the simple-rule bot: tries 216 combinations.
#include <atomic>
#include <cstdio>
#include <thread>
#include "bots.hpp"
// score = health - a*monsters left + b*(potions left) + c*(weapons left) + d*weapon in hand * freshness
struct F { double a, b, c, d; int mode; };
static Plan pick(const Game& g, const F& f) {
  int M = 0, P = 0, W = 0; const uint8_t* kn; int k = g.knownBottom(kn);
  auto add = [&](int c, int s) { int v = valueOf(c) * s; if (kindOf(c) == MONSTER) M += v; else if (kindOf(c) == POTION) P += v; else W += v; };
  for (int i = 0; i < k; i++) add(kn[i], 1);
  for (uint64_t u = g.unseen(); u; u &= u - 1) add(__builtin_ctzll(u), 1);
  int m0 = M, p0 = P, w0 = W; for (int i = 0; i < g.roomSize; i++) add(g.room[i], 1);
  Plan best; double top = -1e18;
  eachPlan<false>(g, TUNED, [&](const Plan& p) {
    int m = m0, q = p0, w = w0;
    if (p.held == -2) m = M, q = P, w = W; else if (p.held >= 0) { int v = valueOf(p.held); if (kindOf(p.held) == MONSTER) m += v; else if (kindOf(p.held) == POTION) q += v; else w += v; }
    double fresh = f.mode == 0 ? std::min(p.last, 15) / 15. : p.last > 14 ? 1 : p.last > 7 ? .5 : 0;
    double s = p.value > 9e5 ? p.value : p.hp - f.a * m + f.b * q + f.c * w + f.d * p.weapon * fresh;
    if (s > top) top = s, best = p;
  });
  if (!best.n) best.m[0] = {Move::TAKE, 0, false}, best.n = 1;
  return best;
}
static double meanScore;   // of the last rate()
static double rate(const F& f, int N) {
  std::atomic<long> score{0}; std::atomic<int> next{0}, w{0}; std::vector<std::thread> p;
  for (int t = 0; t < int(std::thread::hardware_concurrency()); t++) p.emplace_back([&] { for (int i; (i = next++) < N;) { uint8_t c[DECK]; Rng d(1, i, 0); Game::shuffle(c, d); Game g(c, {}); while (!g.over) playPlan(g, pick(g, f)); w += g.won; score += g.score(); } });
  for (auto& x : p) x.join(); meanScore = double(score) / N; return 100. * w / N;
}
int main() {
  for (F f : {F{1,0,0,0,0}, F{1,1,0,0,0}, F{1,0,1,0,0}, F{1,1,1,0,0}, F{1,1,1,1,0}, F{1,1,1,2,0}, F{1,1,1,1,1}, F{1,1,1,2,1}})
    printf("a%.1f b%.1f c%.1f d%.1f mode%d: %.2f%%\n", f.a, f.b, f.c, f.d, f.mode, rate(f, 200000));
  double top = 0; F bf{};
  for (double a : {.5, .75, 1.}) for (double b : {.5, .75, 1.}) for (double c : {.5, 1., 1.5}) for (double d : {0.5, 1., 2., 3.}) for (int m : {0, 1}) { F f{a, b, c, d, m}; double r = rate(f, 20000); if (r > top) top = r, bf = f, printf("  best so far a%.2f b%.2f c%.1f d%.1f mode%d: %.2f%%\n", a, b, c, d, m, r); }
  double again = rate(bf, 200000); printf("best again on 200k: %.2f%%, average score %.1f\n", again, meanScore);
}
