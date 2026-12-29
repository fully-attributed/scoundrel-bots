// "Solve the end." Skipped cards go to the bottom in a known order, so once every other card has
// been seen, the rest of the deck is known and the game is a puzzle with no luck left.
//   * In a real game: solve that puzzle and play the solution.
//   * In imagined games: play quickly until that moment, then ask the solver if it can be won.
// It only uses what a card-counting player knows (Game::unseen and Game::knownBottom).
#pragma once
#include <algorithm>
#include <vector>
#include "tournament.hpp"
#include "greedy.hpp"

struct Tail { uint8_t seq[DECK]; uint8_t n; int16_t hp; uint8_t weapon, last; int16_t from; float rate; Move m[4]; uint8_t moves; };

// Fast check that also throws out positions which even a perfect weapon could not save.
inline bool rateTail(Tail& s) {
  int cnt[15] = {}, potions = 0, best = 0, weapons = 0, monsters = 0;
  for (int i = 0; i < s.n; i++) {
    int c = s.seq[i], v = valueOf(c);
    if (kindOf(c) == MONSTER) cnt[v]++, monsters += v; else if (kindOf(c) == POTION) potions += v; else best = std::max(best, v), weapons += v;
  }
  int least = 0; float absorb = 0;
  for (int v = 2; v <= 14; v++) if (cnt[v]) {
    int w = std::max(best, v < s.last ? int(s.weapon) : 0); least += cnt[v] * std::max(0, v - w);
    if (v < s.last) absorb += cnt[v] * std::min(v, int(s.weapon));
  }
  s.rate = s.hp + potions - monsters + .5f * absorb + 1.5f * weapons;
  return s.hp + potions - least > 0;
}

// Most health this known deck can be finished with, keeping `width` positions per room. 0 = no win found.
// line, if given, receives the moves. anyWin = stop at the first win.
inline int solveTail(const Game& g, int width, bool anyWin, std::vector<Move>* line = nullptr) {
  const uint8_t* known; int k = g.knownBottom(known);
  thread_local std::vector<std::vector<Tail>> layers; if (layers.size() < 17) layers.resize(17);
  Tail a{}; for (int i = 0; i < g.roomSize; i++) a.seq[a.n++] = g.room[i];
  if (a.n + k > DECK) return 0;
  for (int i = 0; i < k; i++) a.seq[a.n++] = known[i];
  a.hp = int16_t(g.hp); a.weapon = uint8_t(g.weapon); a.last = uint8_t(g.last); a.from = -1;
  if (!rateTail(a)) return 0;
  layers[0].assign(1, a);
  int best = 0; Tail end{}; int endLayer = -1; uint64_t tried = 0;
  for (int L = 0; L < 16 && !layers[L].empty(); L++) {
    auto& nxt = layers[L + 1]; nxt.clear();
    for (size_t q = 0; q < layers[L].size(); q++) for (int skip = 0; skip <= (layers[L][q].n > 4 && !(L == 0 && g.justSkipped)); skip++) {
      Tail s = layers[L][q]; s.moves = 0;
      if (skip) { std::rotate(s.seq, s.seq + 4, s.seq + s.n); s.m[s.moves++] = {Move::SKIP, 0, false}; }
      int size = std::min<int>(4, s.n), need = std::min(3, size); size_t mine = nxt.size(); bool stop = false;
      auto go = [&](auto&& self, int used, int d, int hp, int weapon, int last, bool drank, bool lastPotion) -> void {
        if (stop) return;
        if (d == need) {
          tried++;
          if (s.n == need) {
            int fin = hp; if (hp == MAX_HP && lastPotion) fin = hp + 1;   // a hair better: the bonus
            if (fin > best) { best = fin; end = s; end.from = int16_t(q); end.moves = uint8_t(skip + need); endLayer = L; if (anyWin) stop = true; }
            return;
          }
          int held = 0; while (used >> held & 1) held++;
          for (size_t i = mine; i < nxt.size(); i++) if (nxt[i].seq[0] == s.seq[held] && nxt[i].hp >= hp && nxt[i].weapon >= weapon && nxt[i].last >= last) return;
          Tail r; r.seq[0] = s.seq[held]; memcpy(r.seq + 1, s.seq + 4, s.n - 4); r.n = uint8_t(s.n - 3);
          r.hp = int16_t(hp); r.weapon = uint8_t(weapon); r.last = uint8_t(last); r.from = int16_t(q); memcpy(r.m, s.m, sizeof r.m); r.moves = uint8_t(skip + need);
          if (rateTail(r)) nxt.push_back(r);
          return;
        }
        for (int i = 0, slot = 0; i < size; i++) {
          if (used >> i & 1) continue;
          int c = s.seq[i], v = valueOf(c), u = used | 1 << i; Move here{Move::TAKE, uint8_t(slot++), false}; s.m[skip + d] = here;
          if (kindOf(c) == WEAPON) self(self, u, d + 1, hp, v, FRESH, drank, false);
          else if (kindOf(c) == POTION) self(self, u, d + 1, drank ? hp : std::min(MAX_HP, hp + v), weapon, last, true, true);
          else {
            if (hp > v) self(self, u, d + 1, hp - v, weapon, last, drank, false);
            int h = hp - std::max(0, v - weapon);
            if (weapon && v < last && h > 0) { here.weapon = true; s.m[skip + d] = here; self(self, u, d + 1, h, weapon, v, drank, false); }
          }
        }
      };
      go(go, 0, 0, s.hp, s.weapon, s.last, false, false);
      if (stop) goto done;
    }
    if (int(nxt.size()) > width) { std::nth_element(nxt.begin(), nxt.begin() + width, nxt.end(), [](const Tail& x, const Tail& y) { return x.rate > y.rate; }); nxt.resize(width); }
  }
done:
  think(3 * tried);   // the solver takes about three times as long for each
  if (best && line) {
    std::vector<Tail> path{end}; int i = end.from;
    for (int L = endLayer; L > 0; L--) { path.push_back(layers[L][i]); i = layers[L][i].from; }
    line->clear(); for (auto p = path.rbegin(); p != path.rend(); ++p) line->insert(line->end(), p->m, p->m + p->moves);
  }
  return best;
}

// Evolved by tune_end.cpp: how the quick player scores a room with a full deck, and with an empty one.
inline const Weights EARLY = {{1.8418, 2.1648, 0.9878, -0.2210, 0.3082, 2.6266, 13.4771, 7.4814, 10.5142, 1.8970, 2.4455, 0.6000, 0.6082, -2.5940}};
inline const Weights LATE = {{2.4715, 0.7833, 2.4530, -0.9614, -0.1947, 4.6814, 12.3001, 6.7642, 9.5400, 2.4192, 2.8058, 1.2894, 0.1108, -4.0240}};
struct EndRule { int width = 12, effort = 150, beam = 6; bool dreamsSolve = true, playSolve = true; Weights w = EARLY, late = LATE; bool reshuffle = false;   // the cheating test: mix the real face-down cards after every room
  double skipBonus = 0;     // pretend skipping wins this much more often than it does (skip_lots.cpp)
  double points = 0.01;   // a dream is worth 1 per win, plus this much per point of score
  // the quick player's weights slide from w (full deck) to late (empty deck)
  Weights at(const Game& g) const { Weights o; double t = (g.deckSize() + g.roomSize) / 44.; for (int i = 0; i < PARAMS; i++) o.p[i] = t * w.p[i] + (1 - t) * late.p[i]; return o; }
};
inline Plan quickPlan(const Game& g, const EndRule& r) { return bestPlan(g, r.at(g)); }
inline bool quickOut(Game& g, const EndRule& r) { while (!g.over) playPlan(g, quickPlan(g, r)); return g.won; }

// One imagined game: 1 for a win, plus r.points times the final score.
inline double dreamOut(Game& x, const EndRule& r) {
  while (!x.over) {
    if (r.dreamsSolve && x.taken == 0 && !x.unseen() && x.deckSize()) {
      Game y = x; bool won = quickOut(y, r); if (won && !r.points) return 1;
      int h = solveTail(x, r.beam, r.points == 0); if (!h && !won) return r.points * y.score();
      return 1 + r.points * std::max(h, won ? y.score() : 0);
    }
    playPlan(x, quickPlan(x, r));
  }
  return x.won + r.points * x.score();
}
inline Plan endPlan(const Game& g, const EndRule& r, Rng& rng) {
  std::vector<Plan> c; const Weights now = r.at(g);
  eachPlan(g, now, [&](const Plan& p) { for (auto& q : c) if (q.hp == p.hp && q.weapon == p.weapon && q.last == p.last && q.held == p.held) return; c.push_back(p); });
  if (c.empty()) return bestPlan(g, now);
  std::sort(c.begin(), c.end(), [](const Plan& a, const Plan& b) { return a.value > b.value; });
  if (c[0].value > 9e5 || c.size() == 1) return c[0];
  Plan skip; for (auto& p : c) if (p.held == -2) skip = p;
  if (int(c.size()) > r.width) { c.resize(r.width); if (skip.n && std::none_of(c.begin(), c.end(), [](const Plan& p) { return p.held == -2; })) c.back() = skip; }
  std::vector<double> sum(c.size());
  for (int games = r.effort; ; games *= 2) {
    for (int t = 0; t < games; t++) { Game dream = g; dream.imagine(rng); for (size_t i = 0; i < c.size(); i++) { Game x = dream; playPlan(x, c[i]); sum[i] += dreamOut(x, r); } }
    if (r.skipBonus) for (size_t i = 0; i < c.size(); i++) if (c[i].held == -2) sum[i] += r.skipBonus * games;
    std::vector<int> idx(c.size()); for (size_t i = 0; i < idx.size(); i++) idx[i] = int(i);
    std::stable_sort(idx.begin(), idx.end(), [&](int a, int b) { return sum[a] > sum[b]; });
    if (c.size() <= 2) return c[idx[0]];
    std::vector<Plan> d; std::vector<double> ds; for (size_t i = 0; i < (idx.size() + 1) / 2; i++) d.push_back(c[idx[i]]), ds.push_back(sum[idx[i]]);
    c = d; sum = ds;
  }
}
// What to do next, at the start of a room: the whole rest of the game if it can be solved, else one room.
inline std::vector<Move> nextMoves(const Game& g, const EndRule& r, Rng& rng) {
  std::vector<Move> line;
  if (r.playSolve && !g.unseen() && g.deckSize()) for (int w : {30, 300, 3000}) if (solveTail(g, w, false, &line)) return line;
  Plan p = endPlan(g, r, rng); return {p.m, p.m + p.n};
}
inline void playGame(Game& g, const EndRule& r, Rng& rng) {
  while (!g.over) {
    for (Move m : nextMoves(g, r, rng)) if (!g.over) g.play(m);
    if (r.reshuffle && !g.over) g.imagine(rng);
  }
}
