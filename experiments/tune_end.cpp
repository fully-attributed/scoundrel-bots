// Finds the weights in endgame.hpp: like tune.cpp, but the quick player has the endgame solver behind it,
// and its weights slide from one set (full deck) to another (empty deck).
// The decks used here (seed 1000+) are never the ones used to report results (seed 1).
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <random>
#include <thread>
#include "bots.hpp"
constexpr int N2 = 2 * PARAMS; struct Both { double p[N2]; };
static EndRule rule(const Both& b) { EndRule r; for (int i = 0; i < PARAMS; i++) r.w.p[i] = b.p[i], r.late.p[i] = b.p[PARAMS + i]; return r; }
static double rateOf(const Both& w, uint64_t seed, int games) {
  int wins = 0; EndRule e = rule(w);
  for (int i = 0; i < games; i++) { uint8_t c[DECK]; Rng r(seed, i, 0); Game::shuffle(c, r); Game g(c, {}); wins += dreamOut(g, e) > 0; }
  return double(wins) / games;
}
int main(int argc, char** argv) {
  int rounds = argc > 1 ? atoi(argv[1]) : 30, start = argc > 2 ? atoi(argv[2]) : 1; const int POP = 120, ELITE = 15;
  double mu[N2], sd[N2]; for (int k = 0; k < N2; k++) mu[k] = TUNED.p[k % PARAMS];
  if (argc >= 3 + N2) for (int k = 0; k < N2; k++) mu[k] = atof(argv[3 + k]);
  for (int k = 0; k < N2; k++) sd[k] = 0.25 * std::fabs(mu[k]) + 0.3;
  std::mt19937_64 gen(start); std::normal_distribution<double> N;
  for (int r = 0; r < rounds; r++) {
    int games = r < rounds / 2 ? 3000 : 6000;
    std::vector<Both> pop(POP); std::vector<double> f(POP);
    for (int i = 0; i < POP; i++) for (int k = 0; k < N2; k++) pop[i].p[k] = mu[k] + (i ? sd[k] * N(gen) : 0);
    std::atomic<int> next{0}; std::vector<std::thread> pool;
    for (unsigned t = 0; t < std::thread::hardware_concurrency(); t++) pool.emplace_back([&] { for (int i; (i = next++) < POP;) f[i] = rateOf(pop[i], 1000000 + start * 1000 + r, games); });
    for (auto& p : pool) p.join();
    std::vector<int> idx(POP); for (int i = 0; i < POP; i++) idx[i] = i;
    std::sort(idx.begin(), idx.end(), [&](int a, int b) { return f[a] > f[b]; });
    for (int k = 0; k < N2; k++) {
      double m = 0, v = 0; for (int e = 0; e < ELITE; e++) m += pop[idx[e]].p[k] / ELITE;
      for (int e = 0; e < ELITE; e++) v += (pop[idx[e]].p[k] - m) * (pop[idx[e]].p[k] - m) / ELITE;
      mu[k] = m; sd[k] = std::sqrt(v) + 0.15 * std::pow(0.9, r);
    }
    if (r % 5 == 4 || r == rounds - 1) fprintf(stderr, "round %d: centre %.4f, best %.4f\n", r + 1, f[0], f[idx[0]]);
  }
  printf("{"); for (int k = 0; k < N2; k++) printf("%s%.4f", k ? ", " : "", mu[k]); printf("}\n");
}
