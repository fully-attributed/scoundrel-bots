// The greedy bots.
//   greedy: of every way to play the room, end it with the most health. Ties go to the better
//           weapon, then the less worn one. Skip only a room that cannot be survived.
//   ahead:  for every different result of this room, imagine the next `rooms` rooms many times,
//           play them greedily, and pick the result with the most health left on average
//           (dead = 0). With rooms = 1 that is "the best I can do after the next room".
#pragma once
#include <algorithm>
#include <vector>
#include "tournament.hpp"

struct GreedyRule {
  int tie = 2;         // 0: health only, 1: then weapon value, 2: then weapon value, then wear
  int skipBelow = 1;   // skip if the room would leave less health than this (1 = only if fatal)
  double left = 0;     // also minus this much per point of monster still to be faced (0 = health only)
  bool freeSkip = false;   // skip whenever that scores at least as well as playing
};
inline int monsterIn(int c) { return c >= 0 && kindOf(c) == MONSTER ? valueOf(c) : 0; }
inline double greedyValue(const Plan& p, GreedyRule r) {
  int tie = r.tie;
  if (p.value > 9e5) return p.value;   // the dungeon is cleared
  return (p.hp - r.left * monsterIn(p.held)) * 1e4 + (tie > 0 ? p.weapon * 100 : 0) + (tie > 1 && p.weapon ? std::min(p.last, 15) : 0);
}
inline Plan greedyPlan(const Game& g, GreedyRule r) {
  static const Weights none = {};
  Plan best, skip; double top = -1e18;
  eachPlan<false>(g, none, [&](const Plan& p) {
    if (p.held == -2) { skip = p; return; }
    double v = greedyValue(p, r); if (v > top) top = v, best = p;
  });
  if (skip.n && (!best.n || (best.hp < r.skipBelow && best.value < 9e5))) return skip;
  if (skip.n && r.freeSkip && best.value < 9e5) {   // skipping faces nobody: same health, whole room still to come
    int room = 0; for (int i = 0; i < 4; i++) room += monsterIn(g.room[i]);
    if (skip.hp - r.left * room > best.hp - r.left * monsterIn(best.held)) return skip;
  }
  if (!best.n) best.m[0] = {Move::TAKE, 0, false}, best.n = 1;   // certain death
  return best;
}
inline void playPlan(Game& g, const Plan& p) { for (int i = 0; i < p.n && !g.over; i++) g.play(p.m[i]); }

enum Goal { HEALTH, WINS };
inline Plan aheadPlan(const Game& g, GreedyRule r, Rng& rng, int rooms, int samples, Goal goal) {
  static const Weights none = {};
  std::vector<Plan> c;
  eachPlan<false>(g, none, [&](const Plan& p) {
    for (auto& q : c) if (q.hp == p.hp && q.weapon == p.weapon && q.last == p.last && q.held == p.held) return;
    c.push_back(p);
  });
  if (c.empty()) return greedyPlan(g, r);
  std::vector<double> sum(c.size());
  for (int t = 0; t < samples; t++) {
    Game dream = g; dream.imagine(rng);
    for (size_t i = 0; i < c.size(); i++) {
      Game x = dream; playPlan(x, c[i]);
      int stop = x.roomNo + rooms;
      while (!x.over && x.roomNo < stop) playPlan(x, greedyPlan(x, r));
      sum[i] += goal == WINS ? x.won * 1e4 + x.hp * 1e-3 : (x.hp - r.left * x.monstersLeft()) * 1e2 + x.weapon + (x.weapon ? std::min(x.last, 15) * .01 : 0);
    }
  }
  return c[std::max_element(sum.begin(), sum.end()) - sum.begin()];
}
