// Can this position be won if you see every card?
//
// Room by room, keep every different position (a "layer"). Small layers first, keeping only
// the most promising positions: that finds a win quickly on most decks. If it fails, widen.
// If a layer was never cut and no win turned up, no way of playing wins: a proof.
#pragma once
#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>
#include "game.hpp"

struct State {
  uint8_t seq[DECK]; uint8_t n, hp, weapon, last;   // seq = held card, then the deck
  uint64_t seqHash;
  float score;
  uint32_t trail;
};
struct Trail { uint32_t parent; uint8_t skip, n; Move m[3]; };
static int same(int c) { return c < 13 ? c + 13 : c; }   // a club plays exactly like its spade

static void rate(State& s, bool& hopeless) {
  int cnt[15] = {}, potions = 0, monsters = 0, best = 0, weapons = 0; uint64_t h = s.n;
  for (int i = 0; i < s.n; i++) {
    int c = s.seq[i], v = valueOf(c); h = Rng::mix(h * 0x9e3779b97f4a7c15ULL + same(c) + 1);
    if (kindOf(c) == MONSTER) cnt[v]++, monsters += v; else if (kindOf(c) == POTION) potions += v; else best = std::max(best, v), weapons += v;
  }
  s.seqHash = h;
  int least = 0; double absorb = 0;   // least = damage nobody can avoid, even in a dream
  for (int v = 2; v <= 14; v++) {
    int w = std::max(best, v < s.last ? int(s.weapon) : 0);
    least += cnt[v] * std::max(0, v - w);
    if (v < s.last) absorb += cnt[v] * std::min(v, int(s.weapon));
  }
  hopeless = s.hp + potions - least <= 0;
  s.score = float(s.hp + potions - monsters + 0.5 * absorb + 1.5 * weapons);
}

enum Verdict { WIN, IMPOSSIBLE, UNKNOWN };
// The position at the start of a room: the cards in the order they come, health and weapon.
static State positionOf(const uint8_t* cards, int n = DECK, int hp = MAX_HP, int weapon = 0, int last = FRESH) {
  State a{}; memcpy(a.seq, cards, n); a.n = n; a.hp = hp; a.weapon = weapon; a.last = last; a.trail = ~0u; return a;
}
// prune = false keeps positions that are already lost, so `rooms` is how many rooms anyone could survive.
static Verdict search(const State& start, size_t width, std::vector<Move>& line, size_t& widest, bool prune = true, int* rooms = nullptr) {
  std::vector<State> cur{start}, nxt; std::vector<Trail> trail; if (rooms) *rooms = -1;
  bool cut = false; widest = 1;
  std::unordered_map<uint64_t, uint32_t> seen;
  while (!cur.empty()) {
    if (rooms) ++*rooms;
    nxt.clear(); seen.clear();
    for (const State& from : cur) for (int skip = 0; skip <= (from.n > 4); skip++) {
      State s = from; if (skip) std::rotate(s.seq, s.seq + 4, s.seq + s.n);
      int k = std::min<int>(4, s.n), need = std::min(3, k); Move mv[3]; bool won = false;
      auto go = [&](auto&& self, int used, int depth, int hp, int weapon, int last, bool drank) -> void {
        if (won) return;
        if (depth == need) {
          Trail t{from.trail, uint8_t(skip), uint8_t(need), {mv[0], mv[1], mv[2]}};
          if (s.n == need) { trail.push_back(t); won = true; return; }
          State r; int j = 0; for (int i = 0; i < s.n; i++) if (i >= 4 || !(used >> i & 1)) r.seq[j++] = s.seq[i];
          r.n = j; r.hp = hp; r.weapon = weapon; r.last = last;
          bool hopeless; rate(r, hopeless); if (hopeless && prune) return;
          auto [it, fresh] = seen.try_emplace(Rng::mix(r.seqHash ^ (uint64_t(weapon) << 8 | last)), uint32_t(nxt.size()));
          if (!fresh && nxt[it->second].hp >= hp) return;
          r.trail = uint32_t(trail.size()); trail.push_back(t);
          if (fresh) nxt.push_back(r); else nxt[it->second] = r;
          return;
        }
        for (int i = 0, slot = 0; i < k; i++) {
          if (used >> i & 1) continue;
          int c = s.seq[i], v = valueOf(c), u = used | 1 << i;
          mv[depth] = {Move::TAKE, uint8_t(slot++), false};
          if (kindOf(c) == WEAPON) self(self, u, depth + 1, hp, v, FRESH, drank);
          else if (kindOf(c) == POTION) self(self, u, depth + 1, drank ? hp : std::min(MAX_HP, hp + v), weapon, last, true);
          else {
            if (hp > v) self(self, u, depth + 1, hp - v, weapon, last, drank);
            if (won) return;
            int h = hp - std::max(0, v - weapon);
            if (weapon && v < last && h > 0) { mv[depth].weapon = true; self(self, u, depth + 1, h, weapon, v, drank); }
          }
          if (won) return;
        }
      };
      go(go, 0, 0, s.hp, s.weapon, s.last, false);
      if (won) {
        std::vector<Trail> path; for (uint32_t t = uint32_t(trail.size() - 1); t != ~0u; t = trail[t].parent) path.push_back(trail[t]);
        line.clear();
        for (auto p = path.rbegin(); p != path.rend(); ++p) { if (p->skip) line.push_back({Move::SKIP, 0, false}); line.insert(line.end(), p->m, p->m + p->n); }
        return WIN;
      }
      if (nxt.size() > 6000000) return UNKNOWN;   // memory
    }
    // Drop positions that another one with the same cards beats on health, weapon and wear.
    std::sort(nxt.begin(), nxt.end(), [](const State& x, const State& y) { return x.seqHash != y.seqHash ? x.seqHash < y.seqHash : x.hp > y.hp; });
    size_t out = 0;
    for (size_t i = 0, group = 0; i < nxt.size(); i++) {
      if (!out || nxt[out - 1].seqHash != nxt[i].seqHash) group = out;
      bool beaten = false;
      for (size_t j = group; j < out && !beaten; j++) beaten = nxt[j].weapon >= nxt[i].weapon && nxt[j].last >= nxt[i].last;
      if (!beaten) { State t = nxt[i]; nxt[out++] = t; }
    }
    nxt.resize(out);
    if (nxt.size() > width) {
      std::nth_element(nxt.begin(), nxt.begin() + width, nxt.end(), [](const State& x, const State& y) { return x.score > y.score; });
      nxt.resize(width); cut = true;
    }
    widest = std::max(widest, nxt.size());
    std::swap(cur, nxt);
  }
  return cut ? UNKNOWN : IMPOSSIBLE;
}

// Narrow first: half of all decks fall to a width of 10.
constexpr size_t WIDTHS[] = {10, 30, 100, 300, 1000, 3000, 10000, 200000, 3000000};
inline Verdict decide(const State& start, size_t most = 200000) {
  std::vector<Move> line; size_t widest;
  for (size_t w : WIDTHS) { if (w > most) break; Verdict v = search(start, w, line, widest); if (v != UNKNOWN) return v; }
  return UNKNOWN;
}
