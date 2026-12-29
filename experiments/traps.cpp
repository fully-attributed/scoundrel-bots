// Finds first rooms that look good but are better skipped, or whose obvious play is a mistake.
//   traps search [GAMES]                every inviting room, one-room bot playing on afterwards
//   traps refine GAMES < rooms         every way to play each room, one-room bot after: is skipping really best?
//   traps check GAMES CARD CARD CARD CARD [fast | HP-WEAPON-LAST ...]   every way to play one room, then the look-ahead bot
//       with HP-WEAPON-LAST given: only skipping, the obvious play and the plays that end like that
// "Obvious" is what a sensible player does: most health minus monsters left behind, then the better, less
// worn weapon. So they do hit the Ace with a new weapon, and use the weapon whenever it is free.
#include <array>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <thread>
#include "bots.hpp"
static const GreedyRule SENSIBLE = [] { GreedyRule r; r.left = 1; return r; }();
using Room = std::array<uint8_t, 4>;
template <class F> static void parallel(int n, F f) {
  std::atomic<int> next{0}; std::vector<std::thread> p;
  for (unsigned t = 0; t < std::thread::hardware_concurrency(); t++) p.emplace_back([&] { for (int i; (i = next++) < n;) f(i); });
  for (auto& x : p) x.join();
}
static Game start(const Room& r, uint64_t seed, int i) {   // this room first, the other 40 cards in random order
  uint8_t c[DECK]; Rng d(seed, i, 0); Game::shuffle(c, d);
  for (int k = 0; k < 4; k++) for (int j = 0; j < DECK; j++) if (c[j] == r[k]) { std::swap(c[j], c[k]); break; }
  return Game(c, {});
}
static std::string name(int c) { int v = valueOf(c); return (v < 11 ? std::to_string(v) : std::string(1, "JQKA"[v - 11])) + (c < 13 ? "C" : c < 26 ? "S" : c < 35 ? "D" : "H"); }
static int id(const std::string& s) { char k = s.back(); std::string r = s.substr(0, s.size() - 1); int v = r == "J" ? 11 : r == "Q" ? 12 : r == "K" ? 13 : r == "A" ? 14 : atoi(r.c_str()); return k == 'C' ? v - 2 : k == 'S' ? v + 11 : k == 'D' ? v + 24 : v + 33; }
static std::vector<Plan> plansFor(const Game& g) {   // one per different result
  std::vector<Plan> c; eachPlan(g, TUNED, [&](const Plan& p) { for (auto& q : c) if (q.hp == p.hp && q.weapon == p.weapon && q.last == p.last && q.held == p.held) return; c.push_back(p); }); return c;
}
int main(int argc, char** argv) {
  std::string mode = argc > 1 ? argv[1] : ""; int n = argc > 2 ? atoi(argv[2]) : 2000;
  if (mode == "refine") {
    std::vector<Room> in; char a[4][8]; while (scanf("%7s %7s %7s %7s", a[0], a[1], a[2], a[3]) == 4) in.push_back({uint8_t(id(a[0])), uint8_t(id(a[1])), uint8_t(id(a[2])), uint8_t(id(a[3]))});
    std::vector<std::string> line(in.size());
    parallel(int(in.size()), [&](int k) {
      Game g0 = start(in[k], 77, 0); Plan ob = greedyPlan(g0, SENSIBLE), bp; double skip = 0, best = 0, sens = 0;
      for (auto& p : plansFor(g0)) { int w = 0; for (int i = 0; i < n; i++) { Game g = start(in[k], 77, i); playPlan(g, p); w += playOut(g, TUNED); }
        double q = double(w) / n; if (p.held == -2) skip = q; else if (q > best) best = q, bp = p;
        if (p.hp == ob.hp && p.weapon == ob.weapon && p.last == ob.last && p.held == ob.held) sens = q; }
      char b[160]; snprintf(b, sizeof b, "%.4f %.4f %.4f %d %s %s %s %s best:%d-%d-%d", skip, sens, best, ob.hp, name(in[k][0]).c_str(), name(in[k][1]).c_str(), name(in[k][2]).c_str(), name(in[k][3]).c_str(), bp.hp, bp.weapon, bp.last); line[k] = b;
    });
    for (auto& l : line) puts(l.c_str());
    return 0;
  }
  if (mode == "check") {
    Room r; for (int i = 0; i < 4; i++) r[i] = id(argv[3 + i]); bool fast = argc > 7 && std::string(argv[7]) == "fast";
    EndRule bot; if (getenv("EFFORT")) bot.effort = atoi(getenv("EFFORT"));   // 150 = the best bot, 30 = 5 times faster
    Game g0 = start(r, 500, 0); auto plans = plansFor(g0); Plan obvious = greedyPlan(g0, SENSIBLE);
    if (!fast) {   // keep skip, the obvious play and the best few others
      std::sort(plans.begin(), plans.end(), [](auto& a, auto& b) { return a.value > b.value; }); std::vector<Plan> k;
      for (size_t i = 0; i < plans.size(); i++) { auto& p = plans[i]; if (p.held == -2 || (argc <= 7 && k.size() < 5) || (argc > 7 && [&] { std::string e = std::to_string(p.hp) + '-' + std::to_string(p.weapon) + '-' + std::to_string(p.last); for (int a = 7; a < argc; a++) if (e == argv[a]) return true; return false; }()) || (p.hp == obvious.hp && p.weapon == obvious.weapon && p.last == obvious.last && p.held == obvious.held)) k.push_back(p); } plans = k;
    }
    for (auto& p : plans) { std::atomic<int> w{0};
      parallel(n, [&](int i) { Game g = start(r, 500, i); Rng rng(500, i, 1); playPlan(g, p); if (fast) playOut(g, TUNED); else playGame(g, bot, rng); w += g.won; });
      std::string how; Game g = g0; for (int j = 0; j < p.n; j++) { if (p.m[j].type == Move::SKIP) how = "SKIP"; else { how += name(g.room[p.m[j].slot]) + (p.m[j].weapon ? "(weapon) " : " "); g.play(p.m[j]); } }
      bool ob = p.hp == obvious.hp && p.weapon == obvious.weapon && p.last == obvious.last && p.held == obvious.held;
      printf("%5.1f%%  %-34s health %2d, weapon %d last %d, leaves %s%s\n", 100. * w / n, how.c_str(), p.hp, p.weapon, p.last, p.held >= 0 ? name(p.held).c_str() : "-", ob ? "   <- OBVIOUS" : "");
    }
    return 0;
  }
  std::vector<Room> rooms;   // up to two weapons or one potion, monsters worth 30 or less in all
  for (int a = 2; a <= 14; a++) for (int b = a; b <= 14; b++) {
    uint8_t A = a + 11, B = b == a ? b - 2 : b + 11;
    for (int w = 26; w < 35; w++) for (int p = 35; p < 44; p++) if (a + b <= 30) rooms.push_back({A, B, uint8_t(w), uint8_t(p)});
    for (int w = 26; w < 35; w++) for (int u = w + 1; u < 35; u++) rooms.push_back({A, B, uint8_t(w), uint8_t(u)});
    for (int c = b; c <= 14; c++) if (a + b + c <= 30 && !(a == b && b == c)) { uint8_t D = c == b ? c - 2 : c + 11; if (a == b && c != b) D = c + 11; for (int w = 26; w < 35; w++) rooms.push_back({A, B, D, uint8_t(w)}); }
  }
  for (int a = 2; a <= 14; a++) for (int x = 26; x < 44; x++) for (int y = x + 1; y < 44; y++) for (int z = y + 1; z < 44; z++)   // one monster, both weapons and potions
    if (kindOf(x) == WEAPON && kindOf(z) == POTION) rooms.push_back({uint8_t(a + 11), uint8_t(x), uint8_t(y), uint8_t(z)});
  for (int a = 2; a <= 14; a++) for (int b = a; b <= 14; b++) for (int x = 35; x < 44; x++) for (int y = x + 1; y < 44; y++) if (a + b <= 30)
    rooms.push_back({uint8_t(a + 11), uint8_t(b == a ? b - 2 : b + 11), uint8_t(x), uint8_t(y)});
  struct Out { double skip, obvious, best; }; std::vector<Out> out(rooms.size());
  parallel(int(rooms.size()), [&](int k) {
    Game g0 = start(rooms[k], 9, 0); Plan ob = greedyPlan(g0, SENSIBLE), bp; for (auto& p : plansFor(g0)) if (p.held != -2 && p.value > bp.value) bp = p;
    int w[3] = {};
    for (int i = 0; i < n; i++) { int j = 0; Plan sk; sk.m[0] = {Move::SKIP, 0, false}; sk.n = 1; for (const Plan* p : {&sk, &ob, &bp}) { Game g = start(rooms[k], 9, i); playPlan(g, *p); w[j++] += playOut(g, TUNED); } }
    out[k] = {double(w[0]) / n, double(w[1]) / n, double(w[2]) / n};
  });
  for (size_t k = 0; k < rooms.size(); k++) { Plan ob = greedyPlan(start(rooms[k], 9, 0), SENSIBLE); printf("%.4f %.4f %.4f %d %s %s %s %s\n", out[k].skip, out[k].obvious, out[k].best, ob.hp, name(rooms[k][0]).c_str(), name(rooms[k][1]).c_str(), name(rooms[k][2]).c_str(), name(rooms[k][3]).c_str()); }
}
