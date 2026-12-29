// Is this first room better played or skipped? The tournament bot plays the rest (fast: the evolved bot).
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <thread>
#include "bots.hpp"
static int id(const std::string& s) { char k = s.back(); std::string r = s.substr(0, s.size() - 1); int v = r == "J" ? 11 : r == "Q" ? 12 : r == "K" ? 13 : r == "A" ? 14 : atoi(r.c_str()); return k == 'C' ? v - 2 : k == 'S' ? v + 11 : k == 'D' ? v + 24 : v + 33; }
int main(int argc, char** argv) {   // N card card card card
  if (argc < 6) { fprintf(stderr, "usage: build/first_room GAMES CARD CARD CARD CARD [fast]     e.g. 1000 10D 9S 6S 5S fast\n"); return 2; }
  int N = atoi(argv[1]); uint8_t want[4]; for (int i = 0; i < 4; i++) want[i] = id(argv[2 + i]);
  int win[2] = {}, only[2] = {}; std::vector<char> res[2];
  for (int skip : {0, 1}) { res[skip].resize(N); std::atomic<int> next{0}; std::vector<std::thread> p;
    for (int t = 0; t < int(std::thread::hardware_concurrency()); t++) p.emplace_back([&] { for (int i; (i = next++) < N;) {
      uint8_t c[DECK]; Rng d(500, i, 0), r(500, i, 1); Game::shuffle(c, d);
      for (int k = 0; k < 4; k++) for (int j = 0; j < DECK; j++) if (c[j] == want[k]) std::swap(c[j], c[k]);
      Game g(c, {}); if (skip) g.play({Move::SKIP, 0, false}); else g.justSkipped = true;   // may not skip this room
      while (!g.over) playPlan(g, argc > 6 ? bestPlan(g, TUNED) : lookahead(g, TUNED, r, 8, 50));
      res[skip][i] = g.won; } });
    for (auto& x : p) x.join(); for (char v : res[skip]) win[skip] += v; }
  for (int i = 0; i < N; i++) { only[0] += res[0][i] > res[1][i]; only[1] += res[1][i] > res[0][i]; }
  printf("%s %s %s %s: play it %.1f%%, skip it %.1f%%  (%d games, z %.1f)\n", argv[2], argv[3], argv[4], argv[5], 100. * win[0] / N, 100. * win[1] / N, N, (only[1] - only[0]) / std::sqrt(double(only[0] + only[1])));
}
