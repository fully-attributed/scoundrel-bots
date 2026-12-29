// Tries stronger players on the same decks as `scoundrel run ... --seed SEED`.
//   stronger when N      how early the rest of the deck is known
//   stronger tails N     known endings, for check_endgame.py
//   stronger GAMES SEED FIRST name=value ...   (width effort beam dreams play reshuffle skip points weights save)
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <thread>
#include "endgame.hpp"
int main(int argc, char** argv) {
  if (argc > 2 && !strcmp(argv[1], "when")) {   // how early is the whole rest of the deck known? (light setting)
    int n = atoi(argv[2]), known = 0, won = 0; long cards = 0, bottom = 0; std::vector<int> at(16); EndRule r; r.effort = 30; std::mutex m; std::atomic<int> next{0}; std::vector<std::thread> p;
    for (unsigned t = 0; t < std::thread::hardware_concurrency(); t++) p.emplace_back([&] { for (int i; (i = next++) < n;) {
      uint8_t c[DECK]; Rng d(5, i, 0), own(5, i, 1); Game::shuffle(c, d); Game g(c, {});
      while (!g.over && g.unseen()) playPlan(g, endPlan(g, r, own));
      bool k = !g.over && g.deckSize(); int left = g.deckSize() + g.roomSize, room = g.roomNo, b = g.deckSize(); bool canWin = k && solveTail(g, 3000, true);
      std::lock_guard<std::mutex> l(m); if (k) known++, cards += left, bottom += b, at[room]++, won += canWin; } });
    for (auto& x : p) x.join();
    printf("%d of %d games reach a fully known deck, with %.1f cards left on average (%.1f of them face down); %d of those can be won\nby room:", known, n, double(cards) / known, double(bottom) / known, won);
    for (int i = 1; i < 16; i++) printf(" %d", at[i]); puts(""); return 0;
  }
  if (argc > 2 && !strcmp(argv[1], "tails")) {   // known endings for check_endgame.py: beam 12, beam 3000, position
    EndRule r; int left = atoi(argv[2]);
    for (int i = 0; left > 0; i++) {
      uint8_t c[DECK]; Rng d(99, i, 0); Game::shuffle(c, d); Game g(c, {});
      while (!g.over && g.unseen()) playPlan(g, quickPlan(g, r));
      const uint8_t* k; int n = g.knownBottom(k); if (g.over || !n || n + g.roomSize > 17) continue;
      printf("%d %d %d %d %d %d", solveTail(g, 12, false), solveTail(g, 3000, false), g.hp, g.weapon, g.last, g.justSkipped);
      for (int j = 0; j < g.roomSize; j++) printf(" %d", g.room[j]); for (int j = 0; j < n; j++) printf(" %d", k[j]); puts(""); left--;
    }
    return 0;
  }
  if (argc < 4) { fprintf(stderr, "see the top of experiments/stronger.cpp for how to use this\n"); return 2; }
  int n = atoi(argv[1]), first = atoi(argv[3]); uint64_t seed = strtoull(argv[2], 0, 10); EndRule r; const char* save = nullptr;
  for (int i = 4; i < argc; i++) {
    char* v = strchr(argv[i], '='); if (!v) return 2; *v++ = 0; std::string k = argv[i];
    if (k == "width") r.width = atoi(v); else if (k == "effort") r.effort = atoi(v); else if (k == "beam") r.beam = atoi(v);
    else if (k == "dreams") r.dreamsSolve = atoi(v); else if (k == "play") r.playSolve = atoi(v); else if (k == "reshuffle") r.reshuffle = atoi(v); else if (k == "skip") r.skipBonus = atof(v); else if (k == "points") r.points = atof(v); else if (k == "weights") { char* q = v; for (int j = 0; j < 2 * PARAMS; j++) { (j < PARAMS ? r.w : r.late).p[j % PARAMS] = strtod(q, &q); q++; } }
    else if (k == "save") save = v; else return 2;
  }
  std::vector<int> score(n), won(n); std::atomic<int> next{0}; std::vector<std::thread> pool;
  for (unsigned t = 0; t < std::thread::hardware_concurrency(); t++) pool.emplace_back([&] { for (int i; (i = next++) < n;) {
    uint8_t c[DECK]; Rng d(seed, first + i, 0), own(seed, first + i, 1); Game::shuffle(c, d); Game g(c, {}); playGame(g, r, own); score[i] = g.score(); won[i] = g.won; } });
  for (auto& p : pool) p.join();
  double w = 0, s = 0, lost = 0; for (int i = 0; i < n; i++) w += won[i], s += score[i], lost += won[i] ? 0 : score[i];
  double p = w / n; printf("wins %.2f%% (+-%.2f)  average score %.2f  in losses %.1f\n", 100 * p, 196 * std::sqrt(p * (1 - p) / n), s / n, lost / std::max(1., n - w));
  if (save) { FILE* f = fopen(save, "a"); for (int i = 0; i < n; i++) fprintf(f, "%d %d %d\n", first + i, won[i], score[i]); fclose(f); }
}
