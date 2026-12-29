// How big is Scoundrel? Counts decisions, not wins.
//
// count rooms                      every possible room, every legal way to play it (exact)
// count lines [--dives N] [--deck I]          ways to play one deck from start to finish (Knuth 1975 estimate)
// count exact [--decks N] [--rooms R]   lines that end by room R (5), counted exactly for decks 0..N-1.
//                                  A whole deck does not fit in memory. Check of `lines --deck I --rooms R`.
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <mutex>
#include <set>
#include <string>
#include <thread>
#include <tuple>
#include <unordered_map>
#include <vector>
#include "game.hpp"

// ---------- one room -------------------------------------------------------------
// Counts ordered ways to take `need` cards, starting on 20 health and ignoring death.
struct Plans {
  std::set<std::tuple<int, int, int, int>> outcomes;   // health, weapon, last kill, card left behind
  long ways = 0;
  void go(std::vector<int> room, int need, int hp, int weapon, int last, bool drank) {
    if (!need) { ways++; outcomes.insert({hp, weapon, last, room.empty() ? -1 : room[0]}); return; }
    for (size_t i = 0; i < room.size(); i++) {
      auto rest = room; rest.erase(rest.begin() + i);
      int c = room[i], v = valueOf(c);
      if (kindOf(c) == WEAPON) go(rest, need - 1, hp, v, FRESH, drank);
      else if (kindOf(c) == POTION) go(rest, need - 1, drank ? hp : std::min(MAX_HP, hp + v), weapon, last, true);
      else {
        go(rest, need - 1, hp - v, weapon, last, drank);
        if (weapon && v < last) go(rest, need - 1, hp - std::max(0, v - weapon), weapon, v, drank);
      }
    }
  }
};
static std::string name(int c) {
  static const char* R[] = {"2","3","4","5","6","7","8","9","10","J","Q","K","A"};
  return std::string(R[valueOf(c) - 2]) + (c < 13 ? "C" : c < 26 ? "S" : c < 35 ? "D" : "H");
}
static void rooms() {
  // weapon carried into the room: none, or a fresh 6 (which weapon it is does not change the count)
  for (int weapon : {0, 6}) {
    double total = 0, distinct = 0; long n = 0, best = 0, least = 1 << 30; std::vector<int> bestRoom;
    std::vector<long> hist(200);
    double byMonsters[5] = {}, nBy[5] = {}, outBy[5] = {};
    for (int a = 0; a < DECK; a++) for (int b = a + 1; b < DECK; b++) for (int c = b + 1; c < DECK; c++) for (int d = c + 1; d < DECK; d++) {
      if (weapon && (a == 30 || b == 30 || c == 30 || d == 30)) continue;  // the 6 of diamonds is in hand
      Plans p; p.go({a, b, c, d}, 3, MAX_HP, weapon, FRESH, false);
      long w = p.ways + 1;  // + skipping
      n++; total += w; distinct += p.outcomes.size() + 1; hist[w]++;
      int m = (a < 26) + (b < 26) + (c < 26) + (d < 26);
      byMonsters[m] += w; nBy[m]++; outBy[m] += p.outcomes.size() + 1;
      least = std::min(least, w);
      if (w > best) best = w, bestRoom = {a, b, c, d};
    }
    printf("%s: %ld rooms, options per room (skip included): min %ld, mean %.2f, max %ld (e.g.", weapon ? "carrying a fresh weapon" : "no weapon yet", n, least, total / n, best);
    for (int c : bestRoom) printf(" %s", name(c).c_str());
    printf(")\n  different results per room: mean %.2f\n", distinct / n);
    for (int m = 0; m <= 4; m++) printf("  %d monsters: %5.1f%% of rooms, mean %.1f options, %.1f different results\n", m, 100 * nBy[m] / n, byMonsters[m] / nBy[m], outBy[m] / nBy[m]);
    printf("  histogram {options: rooms}:"); for (int i = 0; i < 200; i++) if (hist[i]) printf(" %d:%ld", i, hist[i]);
    printf("\n");
  }
}

// ---------- one deck, every line of play ---------------------------------------------
// Knuth's trick: play one random game and multiply the number of options at every step.
// The average of that product is the number of leaves of the game tree, exactly.
// The product is dominated by the rare games that live long, so the dives are run with the
// same steering as `scoundrel rare`: room by room, restarting from promising survivors.
static void lines(uint64_t dives, double tilt, int fixedDeck, int lastRoom) {
  struct Particle { Game g; double w; };
  const int RUNS = 100; const uint64_t N = dives / RUNS;
  std::vector<double> leaves(RUNS), wins(RUNS);
  std::atomic<int> next{0}; std::vector<std::thread> pool;
  for (unsigned t = 0; t < std::max(1u, std::thread::hardware_concurrency()); t++) pool.emplace_back([&] {
    for (int b; (b = next++) < RUNS;) {
      Rng rng(11, b, 3);
      std::vector<Particle> cur, nxt; std::vector<double> cum;
      for (int room = 1; room <= lastRoom && (room == 1 || !cur.empty()); room++) {
        nxt.clear();
        double total = room == 1 ? 1 : cum.back(), shift = rng.next() * 0x1p-64; size_t at = 0;
        for (uint64_t i = 0; i < N; i++) {
          uint8_t cards[DECK];
          if (room == 1) { if (fixedDeck < 0) Game::shuffle(cards, rng); else { Rng d(1, fixedDeck, 0); Game::shuffle(cards, d); } }
          else { double x = (i + shift) / N * total; while (at + 1 < cum.size() && cum[at] <= x) at++; }
          Game g = room == 1 ? Game(cards, {}) : cur[at].g;
          double w = room == 1 ? 1. / N : total / N / std::exp(tilt * g.hindsight());
          Move m[9];
          while (!g.over && g.roomNo == room) { int n = g.legal(m); w *= n; g.play(m[rng.below(n)]); }
          if (g.over) { leaves[b] += w; if (g.won) wins[b] += w; }
          else nxt.push_back({g, w});
        }
        std::swap(cur, nxt); cum.clear(); double c = 0;
        for (auto& q : cur) cum.push_back(c += q.w * std::exp(tilt * q.g.hindsight()));
      }
    }
  });
  for (auto& p : pool) p.join();
  auto show = [&](const char* what, std::vector<double>& x) {
    double m = 0, v = 0; for (double y : x) m += y / RUNS; for (double y : x) v += (y - m) * (y - m) / (RUNS - 1);
    printf("%s: %.4g +- %.2g\n", what, m, std::sqrt(v / RUNS));
  };
  if (fixedDeck < 0) printf("average over random decks, %llu dives per room, tilt %g\n", (unsigned long long)dives, tilt);
  else printf("deck %d, estimate\n", fixedDeck);
  show("  ways to play one deck", leaves); show("  of which winning", wins);
}

// Exact: walk room by room, merging positions that are identical, and carry the count along.
struct Pos { uint64_t seq[6]; bool operator==(const Pos& o) const { return !memcmp(seq, o.seq, sizeof seq); } };
struct PosHash { size_t operator()(const Pos& p) const { uint64_t h = 0; for (auto x : p.seq) h = Rng::mix(h ^ x) + 0x9e3779b97f4a7c15ULL; return h; } };
struct Exact { double lines = 0, wins = 0, bestScore = -999; size_t positions = 0, widest = 0; bool gaveUp = false; };
static Exact exact(uint64_t id, size_t cap, int lastRoom) {
  uint8_t cards[DECK]; Rng rng(1, id, 0); Game::shuffle(cards, rng);
  // position = cards still to come (held card first) + health, weapon, last kill
  using Seq = std::vector<uint8_t>;
  auto pack = [](const Seq& s, int hp, int weapon, int last) {
    Pos p{}; uint8_t* b = reinterpret_cast<uint8_t*>(p.seq);
    for (size_t i = 0; i < s.size(); i++) b[i] = s[i] + 1;
    b[45] = hp; b[46] = weapon; b[47] = last; return p;
  };
  Exact r; std::unordered_map<Pos, double, PosHash> cur, nxt;
  cur[pack(Seq(cards, cards + DECK), MAX_HP, 0, FRESH)] = 1;
  for (int room = 1; room <= lastRoom && !cur.empty(); room++) {
    nxt.clear();
    for (auto& [p, ways] : cur) {
      const uint8_t* b = reinterpret_cast<const uint8_t*>(p.seq);
      Seq s; for (int i = 0; i < DECK && b[i]; i++) s.push_back(b[i] - 1);
      for (int skip = 0; skip <= (s.size() >= 4); skip++) {
        if (skip) std::rotate(s.begin(), s.begin() + 4, s.end());
        int k = std::min<int>(4, s.size()), take = std::min(3, k);
        auto go = [&](auto&& self, int used, int left, int hp, int weapon, int last, bool drank) -> void {
          if (!left) {
            Seq t; for (int i = 0; i < k; i++) if (!(used >> i & 1)) t.push_back(s[i]);
            t.insert(t.end(), s.begin() + k, s.end());
            if (t.empty()) { r.lines += ways; r.wins += ways; r.bestScore = std::max(r.bestScore, double(hp)); return; }
            nxt[pack(t, hp, weapon, last)] += ways; return;
          }
          for (int i = 0; i < k; i++) if (!(used >> i & 1)) {
            int c = s[i], v = valueOf(c), u = used | 1 << i;
            if (kindOf(c) == WEAPON) self(self, u, left - 1, hp, v, FRESH, drank);
            else if (kindOf(c) == POTION) self(self, u, left - 1, drank ? hp : std::min(MAX_HP, hp + v), weapon, last, true);
            else {
              if (hp > v) self(self, u, left - 1, hp - v, weapon, last, drank); else r.lines += ways;
              if (weapon && v < last) {
                int h = hp - std::max(0, v - weapon);
                if (h > 0) self(self, u, left - 1, h, weapon, v, drank); else r.lines += ways;
              }
            }
          }
        };
        go(go, 0, take, b[45], b[46], b[47], false);
        if (nxt.size() > cap) { r.gaveUp = true; return r; }
      }
    }
    r.positions += nxt.size(); r.widest = std::max(r.widest, nxt.size());
    std::swap(cur, nxt);
  }
  return r;
}
static void exactDecks(int decks, size_t cap, int lastRoom) {
  std::atomic<int> next{0}; std::mutex mu; std::vector<std::thread> pool;
  for (int t = 0; t < 3; t++) pool.emplace_back([&] {   // few threads: each one can use a lot of memory
    for (int d; (d = next++) < decks;) {
      Exact r = exact(d, cap, lastRoom);
      std::lock_guard<std::mutex> l(mu);
      if (r.gaveUp) printf("deck %2d: more than %zu positions in one layer, gave up\n", d, cap);
      else printf("deck %2d: ways to play %.4g  winning %.4g  best health %g  positions %zu, widest layer %zu\n", d, r.lines, r.wins, r.bestScore, r.positions, r.widest);
      fflush(stdout);
    }
  });
  for (auto& p : pool) p.join();
}

int main(int argc, char** argv) {
  std::string cmd = argc > 1 ? argv[1] : "";
  uint64_t n = 0; double tilt = 0.15; int deck = -1, lastRoom = 0;
  for (int i = 2; i + 1 < argc; i += 2) {
    std::string a = argv[i];
    if (a == "--dives" || a == "--decks") n = strtoull(argv[i + 1], 0, 10);
    else if (a == "--tilt") tilt = atof(argv[i + 1]);
    else if (a == "--rooms") lastRoom = atoi(argv[i + 1]);   // only games that end by this room
    else if (a == "--deck") deck = atoi(argv[i + 1]);
  }
  if (cmd == "rooms") rooms();
  else if (cmd == "lines") lines(n ? n : 50000000, tilt, deck, lastRoom ? lastRoom : LAST_ROOM);
  else if (cmd == "exact") exactDecks(n ? n : 4, 8000000, lastRoom ? lastRoom : 5);
  else { fprintf(stderr, "usage: count rooms | lines [--dives N] | exact [--decks N]\n"); return 2; }
}
