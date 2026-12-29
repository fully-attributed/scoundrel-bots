// Two players that cannot see the deck.
//   evolved:    looks at every way to play this room and scores the position it leaves.
//   tournament: takes the best few of those, imagines the unseen cards in hundreds of random
//               orders, plays each one out with evolved, drops the worse half,
//               and tries the rest harder until one is left.
#pragma once
#include <algorithm>
#include <cmath>
#include <vector>
#include "game.hpp"

constexpr int PARAMS = 14;
struct Weights { double p[PARAMS]; };

struct Plan { Move m[3]; int n = 0; int hp, weapon, last, held; double value = -1e18; };

struct RoomView {   // everything the score needs about the cards still to come
  int cnt[15] = {}, monsters = 0, potions = 0, weapons = 0;
  void add(int c) {
    int v = valueOf(c);
    if (kindOf(c) == MONSTER) cnt[v]++, monsters += v;
    else if (kindOf(c) == POTION) potions += v;
    else weapons += v;
  }
  // damage this weapon could still soak up if it met every monster it is allowed to hit
  mutable int16_t memo[11][16] = {};   // 0 = not worked out yet, else value + 1
  int absorb(int weapon, int last) const {
    int16_t& m = memo[weapon][std::min(last, 15)];
    if (!m) { m = 1; for (int v = 2; v <= 14 && v < last; v++) m += cnt[v] * std::min(v, weapon); }
    return m - 1;
  }
};
inline double score(const RoomView& r, const Weights& w, int hp, int weapon, int last, int held, bool skipped) {
  const double* p = w.p;
  double s = p[0] * hp + p[1] * std::sqrt(double(hp)) + p[2] * r.absorb(weapon, last) / 10 + p[3] * weapon + p[4] * std::min(last, 15) * (weapon ? 1 : 0) / 5
           + p[5] * weapon * std::min(last, 15) / 40 - r.monsters / 10. * p[6] + p[7] * r.potions / 5 + p[8] * r.weapons / 5;
  if (held >= 0) {
    int v = valueOf(held);
    if (kindOf(held) == POTION) s += p[9] * std::min(v, MAX_HP - hp + 4);
    else if (kindOf(held) == WEAPON) s += p[10] * v;
    else { int hit = weapon && v < last ? std::max(0, v - weapon) : v; s -= p[11] * hit + p[12] * v; }
  }
  return skipped ? s - p[13] : s;
}

// Calls leaf(plan) for every way to play this room, skipping included. Only at the start of a turn.
// SCORED = false leaves value at 0 (still 1e6 + health for a win), for players with their own score.
template <bool SCORED = true, class F> void eachPlan(const Game& g, const Weights& w, F&& leaf) {
  RoomView deck;
  if constexpr (SCORED) {
    const uint8_t* known; int k = g.knownBottom(known);
    for (int i = 0; i < k; i++) deck.add(known[i]);
    for (uint64_t u = g.unseen(); u; u &= u - 1) deck.add(__builtin_ctzll(u));
  }
  bool lastRoom = g.deckSize() == 0; int size = g.roomSize, need = std::min(3, size);
  Plan pl;
  if (!g.justSkipped && size == 4) {
    pl.m[0] = {Move::SKIP, 0, false}; pl.n = 1; pl.hp = g.hp; pl.weapon = g.weapon; pl.last = g.last; pl.held = -2;
    pl.value = 0;
    if constexpr (SCORED) { RoomView all = deck; for (int i = 0; i < 4; i++) all.add(g.room[i]); pl.value = score(all, w, g.hp, g.weapon, g.last, -1, true); }
    leaf(pl);
  }
  pl.n = need;
  uint64_t tried = 0;
  auto go = [&](auto&& self, int used, int d, int hp, int weapon, int last, bool drank) -> void {
    if (d == need) {
      tried++;
      pl.hp = hp; pl.weapon = weapon; pl.last = last; pl.held = -1;
      for (int i = 0; i < size; i++) if (!(used >> i & 1)) pl.held = g.room[i];
      if (lastRoom && pl.held < 0) pl.value = 1e6 + hp;
      else if constexpr (SCORED) pl.value = score(deck, w, hp, weapon, last, pl.held, false);
      else pl.value = 0;
      leaf(pl); return;
    }
    for (int i = 0, slot = 0; i < size; i++) {
      if (used >> i & 1) continue;
      int c = g.room[i], v = valueOf(c), u = used | 1 << i; Move here{Move::TAKE, uint8_t(slot++), false};
      pl.m[d] = here;
      if (kindOf(c) == WEAPON) self(self, u, d + 1, hp, v, FRESH, drank);
      else if (kindOf(c) == POTION) self(self, u, d + 1, drank ? hp : std::min(g.rules.health, hp + v), weapon, last, true);
      else {
        if (hp > v) self(self, u, d + 1, hp - v, weapon, last, drank);
        int h = hp - std::max(0, v - weapon);
        if (weapon && (g.rules.orEqual ? v <= last : v < last) && h > 0) { here.weapon = true; pl.m[d] = here; self(self, u, d + 1, h, weapon, v, drank); }
      }
    }
  };
  go(go, 0, 0, g.hp, g.weapon, g.last, false);
  think(tried);
}
inline Plan bestPlan(const Game& g, const Weights& w) {
  Plan best; eachPlan(g, w, [&](const Plan& p) { if (p.value > best.value) best = p; });
  if (!best.n) best.m[0] = {Move::TAKE, 0, false}, best.n = 1;   // every way out is death
  return best;
}
inline bool playOut(Game& g, const Weights& w) {
  while (!g.over) { Plan p = bestPlan(g, w); for (int i = 0; i < p.n && !g.over; i++) g.play(p.m[i]); }
  return g.won;
}
inline Plan lookahead(const Game& g, const Weights& w, Rng& rng, int width, int effort) {
  std::vector<Plan> c;
  eachPlan(g, w, [&](const Plan& p) {   // keep one plan per different result
    for (auto& q : c) if (q.hp == p.hp && q.weapon == p.weapon && q.last == p.last && q.held == p.held) return;
    c.push_back(p);
  });
  if (c.empty()) return bestPlan(g, w);
  std::sort(c.begin(), c.end(), [](const Plan& a, const Plan& b) { return a.value > b.value; });
  if (c[0].value > 9e5 || c.size() == 1) return c[0];
  Plan skip; for (auto& p : c) if (p.held == -2) skip = p;
  if (int(c.size()) > width) { c.resize(width); if (skip.n && std::none_of(c.begin(), c.end(), [](const Plan& p) { return p.held == -2; })) c.back() = skip; }
  std::vector<int> wins(c.size());
  for (int games = effort; ; games *= 2) {   // drop the worse half, then try the rest twice as hard
    for (int t = 0; t < games; t++) {
      Game dream = g; dream.imagine(rng);     // the same imagined deck for every plan
      for (size_t i = 0; i < c.size(); i++) { Game x = dream; for (int j = 0; j < c[i].n; j++) x.play(c[i].m[j]); wins[i] += playOut(x, w); }
    }
    std::vector<int> idx(c.size()); for (size_t i = 0; i < idx.size(); i++) idx[i] = int(i);
    std::stable_sort(idx.begin(), idx.end(), [&](int a, int b) { return wins[a] > wins[b]; });
    if (c.size() <= 2) return c[idx[0]];
    std::vector<Plan> d; std::vector<int> dw;
    for (size_t i = 0; i < (idx.size() + 1) / 2; i++) d.push_back(c[idx[i]]), dw.push_back(wins[idx[i]]);
    c = d; wins = dw;
  }
}
