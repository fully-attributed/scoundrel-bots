// Every bot in the video. To add your own, edit bots/my_bot.hpp, or list another one in STRATEGIES.
#pragma once
#include <functional>
#include <memory>
#include <vector>
#include "endgame.hpp"
#include "greedy.hpp"
#include "strategy.hpp"
#include "../bots/my_bot.hpp"

// Lists every legal move and picks one, all equally likely.
struct RandomMove : Strategy {
  Move choose(const Game&, const Move* moves, int n, Rng& rng) override { return moves[rng.below(n)]; }
};

// Answers each question separately with a fair coin or die:
// skip? (1/2) -> which card? (even) -> use the weapon? (1/2)
struct RandomCoin : Strategy {
  Move choose(const Game&, const Move* moves, int n, Rng& rng) override {
    if (moves[0].type == Move::SKIP) {
      if (rng.below(2)) return moves[0];
      moves++; n--;
    }
    int slot = rng.below(moves[n - 1].slot + 1), i = 0;
    while (moves[i].slot != slot) i++;
    if (i + 1 < n && moves[i + 1].slot == slot) i += rng.below(2);
    return moves[i];
  }
};

// Random, but always fights with the weapon when the rules allow it.
struct RandomArmed : Strategy {
  Move choose(const Game&, const Move* moves, int n, Rng& rng) override {
    Move kept[8]; int k = 0;
    for (int i = 0; i < n; i++) {
      bool armedTwin = i + 1 < n && moves[i].type == Move::TAKE && moves[i + 1].weapon &&
                       !moves[i].weapon && moves[i + 1].slot == moves[i].slot;
      if (!armedTwin) kept[k++] = moves[i];
    }
    return kept[rng.below(k)];
  }
};

// evolved and tournament, from tournament.hpp. They decide a whole room at once, then play it out.
inline const Weights TUNED = {{1.5828, 1.5938, 0.8660, -0.2871, -0.1070, 3.9903, 11.9753, 5.8699, 7.8070, 1.4429, 1.8815, 0.8586, 0.3800, -3.0283}};
struct Tournament : Strategy {
  int width, effort, at = 0; Plan plan;
  Tournament(int w, int e) : width(w), effort(e) {}
  void newGame() override { plan.n = at = 0; }
  Move choose(const Game& g, const Move*, int, Rng& rng) override {
    if (at == plan.n) plan = width ? lookahead(g, TUNED, rng, width, effort) : bestPlan(g, TUNED), at = 0;
    return plan.m[at++];
  }
};

// The greedy bots, from greedy.hpp, looking 0 or more rooms ahead. rooms = 0 is plain greedy.
struct Ahead : Strategy {
  GreedyRule rule; int rooms, samples, at = 0; Plan plan;
  Ahead(double left, int r, int s) : rooms(r), samples(s) { rule.left = left; }
  void newGame() override { plan.n = at = 0; }
  Move choose(const Game& g, const Move*, int, Rng& rng) override {
    if (at == plan.n) plan = rooms ? aheadPlan(g, rule, rng, rooms, samples, HEALTH) : greedyPlan(g, rule), at = 0;
    return plan.m[at++];
  }
};

// The best player, from endgame.hpp: solves the end once every card left is known.
struct Endgame : Strategy {
  EndRule rule; size_t at = 0; std::vector<Move> line;
  Endgame(int effort) { rule.effort = effort; }
  void newGame() override { line.clear(); at = 0; }
  Move choose(const Game& g, const Move*, int, Rng& rng) override {
    if (at == line.size()) { at = 0; line = nextMoves(g, rule, rng); }
    return line[at++];
  }
};

// Five things to add up, no looking ahead: health, monsters left, potions left, weapons left, and
// your weapon's value times how fresh it is. The best of 216 guesses (experiments/simple_rule.cpp).
struct SimpleRule : RoomBot {
  double score(const Game& g, const Plan& p) override {
    int monsters = 0, potions = 0, weapons = 0; const uint8_t* bottom; int k = g.knownBottom(bottom);
    auto add = [&](int c) { (kindOf(c) == MONSTER ? monsters : kindOf(c) == POTION ? potions : weapons) += valueOf(c); };
    for (int i = 0; i < k; i++) add(bottom[i]);
    for (uint64_t u = g.unseen(); u; u &= u - 1) add(__builtin_ctzll(u));
    if (p.held == SKIPPED) for (int i = 0; i < g.roomSize; i++) add(g.room[i]);
    else if (p.held != NOTHING_LEFT) add(p.held);
    return p.hp - .75 * monsters + .75 * potions + weapons + 2 * p.weapon * std::min(p.last, 15) / 15.;
  }
};

// The same look-ahead as ahead-end, but better players act out the imagined games.
struct Advisor : Strategy {
  bool evolved; Goal goal; int at = 0; Plan plan;
  Advisor(bool e, Goal w) : evolved(e), goal(w) {}
  void newGame() override { plan.n = at = 0; }
  Move choose(const Game& g, const Move*, int, Rng& rng) override {
    if (at == plan.n) plan = think(g, rng), at = 0;
    return plan.m[at++];
  }
  Plan think(const Game& g, Rng& rng) {
    GreedyRule rule; rule.left = 1; std::vector<Plan> c;
    eachPlan<false>(g, TUNED, [&](const Plan& p) {   // keep one plan per different result
      for (auto& q : c) if (q.hp == p.hp && q.weapon == p.weapon && q.last == p.last && q.held == p.held) return;
      c.push_back(p);
    });
    if (c.empty()) return greedyPlan(g, rule);
    std::vector<double> sum(c.size());
    for (int t = 0; t < 100; t++) {
      Game dream = g; dream.imagine(rng);
      for (size_t i = 0; i < c.size(); i++) {
        Game x = dream; playPlan(x, c[i]);
        while (!x.over) playPlan(x, evolved ? bestPlan(x, TUNED) : greedyPlan(x, rule));
        sum[i] += goal == WINS ? x.won + 1e-6 * x.hp : x.hp - x.monstersLeft();
      }
    }
    return c[std::max_element(sum.begin(), sum.end()) - sum.begin()];
  }
};

struct Entry {
  const char* name;
  const char* description;
  std::function<std::unique_ptr<Strategy>()> make;
};
template <class T, class... A> std::function<std::unique_ptr<Strategy>()> bot(A... a) { return [=] { return std::make_unique<T>(a...); }; }
inline const std::vector<Entry> STRATEGIES = {
    {"my-bot", "Yours: bots/my_bot.hpp", bot<MyBot>()},
    {"random", "Every legal move equally likely", bot<RandomMove>()},
    {"random-coin", "Coin flip to skip, random card, coin flip for the weapon", bot<RandomCoin>()},
    {"random-armed", "Random, but always uses the weapon when allowed", bot<RandomArmed>()},
    {"greedy", "Most health after this room, ties to the better and less worn weapon", bot<Ahead>(0, 0, 100)},
    {"greedy-left", "Greedy on health minus monsters left", bot<Ahead>(1, 0, 100)},
    {"health-1", "Looks 1 room ahead, goal: health", bot<Ahead>(0, 1, 100)},
    {"health-2", "Looks 2 rooms ahead, goal: health", bot<Ahead>(0, 2, 100)},
    {"ahead-1", "Looks 1 room ahead, goal: health minus monsters left", bot<Ahead>(1, 1, 100)},
    {"ahead-2", "Looks 2 rooms ahead, goal: health minus monsters left", bot<Ahead>(1, 2, 100)},
    {"ahead-3", "Looks 3 rooms ahead, goal: health minus monsters left", bot<Ahead>(1, 3, 100)},
    {"ahead-end", "Looks ahead to the end, goal: health minus monsters left", bot<Ahead>(1, 15, 100)},
    {"simple-rule", "Five things to add up, no looking ahead", bot<SimpleRule>()},
    {"evolved", "Scores every way to play the room with 14 evolved weights", bot<Tournament>(0, 0)},
    {"advisor", "100 futures, acted out by the evolved bot", bot<Advisor>(true, HEALTH)},
    {"advisor-wins", "The same, but only wins count", bot<Advisor>(true, WINS)},
    {"greedy-wins", "Only wins count, but the greedy bot acts out the futures", bot<Advisor>(false, WINS)},
    {"tournament", "Spends its futures on the closest choices", bot<Tournament>(8, 50)},
    {"tournament-deep", "Tournament that thinks longer", bot<Tournament>(12, 300)},
    {"best-fast", "Tournament that also solves the end exactly, light setting", bot<Endgame>(30)},
    {"best", "The bot to beat: best-fast with 5 times the futures. Slow!", bot<Endgame>(150)},
};
