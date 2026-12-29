// Finds the weights in tournament.hpp: cross-entropy search on one-room's win rate.
// The decks used here (seed 1000+) are never the ones used to report results (seed 1).
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <random>
#include <thread>
#include "tournament.hpp"
static double rateOf(const Weights& w, uint64_t seed, int games) {
  int wins = 0;
  for (int i = 0; i < games; i++) { uint8_t c[DECK]; Rng r(seed, i, 0); Game::shuffle(c, r); Game g(c, {}); wins += playOut(g, w); }
  return double(wins) / games;
}
int main(int argc, char** argv) {
  int rounds = argc > 1 ? atoi(argv[1]) : 30, start = argc > 2 ? atoi(argv[2]) : 1; const int POP = 100, ELITE = 12;
  double mu[PARAMS] = {1, 1, 1, .5, .3, .5, 1, 1, .5, .5, .3, .5, .1, 1}, sd[PARAMS]; for (double& s : sd) s = 1.0;
  // tune ROUNDS START w1 w2 ... : carry on from these weights
  if (argc >= 3 + PARAMS) for (int k = 0; k < PARAMS; k++) mu[k] = atof(argv[3 + k]), sd[k] = 0.3 * std::fabs(mu[k]) + 0.2;
  std::mt19937_64 gen(start); std::normal_distribution<double> N;
  for (int r = 0; r < rounds; r++) {
    int games = r < rounds / 2 ? 3000 : 8000;
    std::vector<Weights> pop(POP); std::vector<double> f(POP);
    for (int i = 0; i < POP; i++) for (int k = 0; k < PARAMS; k++) pop[i].p[k] = mu[k] + (i ? sd[k] * N(gen) : 0);
    std::atomic<int> next{0}; std::vector<std::thread> pool;
    for (unsigned t = 0; t < std::thread::hardware_concurrency(); t++) pool.emplace_back([&] { for (int i; (i = next++) < POP;) f[i] = rateOf(pop[i], 1000 + start * 1000 + r, games); });
    for (auto& p : pool) p.join();
    std::vector<int> idx(POP); for (int i = 0; i < POP; i++) idx[i] = i;
    std::sort(idx.begin(), idx.end(), [&](int a, int b) { return f[a] > f[b]; });
    for (int k = 0; k < PARAMS; k++) {
      double m = 0, v = 0; for (int e = 0; e < ELITE; e++) m += pop[idx[e]].p[k] / ELITE;
      for (int e = 0; e < ELITE; e++) v += (pop[idx[e]].p[k] - m) * (pop[idx[e]].p[k] - m) / ELITE;
      mu[k] = m; sd[k] = std::sqrt(v) + 0.25 * std::pow(0.88, r);
    }
    if (r % 5 == 4 || r == rounds - 1) fprintf(stderr, "round %d: centre %.4f, best %.4f\n", r + 1, f[0], f[idx[0]]);
  }
  printf("{"); for (int k = 0; k < PARAMS; k++) printf("%s%.4f", k ? ", " : "", mu[k]); printf("}\n");
}
