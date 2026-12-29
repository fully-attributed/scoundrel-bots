// What a bot is. Two ways to write one:
//   RoomBot   give every way to play the room a score, and the best one is played. Start here.
//   Strategy  choose every single move yourself.
//
// Both get a `const Game&`, whose public part is what a player at the table can see. The order
// of the face-down cards is private. Three helpers in it do look at hidden cards, for the solver
// and the statistics: hindsight(), cardsToCome(), and copying the game without calling imagine()
// on the copy. A fair bot uses none of them. `--fog` catches bots that do.
#pragma once
#include "game.hpp"
#include "tournament.hpp"

struct Strategy {
  virtual ~Strategy() = default;
  virtual void newGame() {}
  // Return one of moves[0..n). Called for every single card, not once per room.
  virtual Move choose(const Game& g, const Move* moves, int n, Rng& rng) = 0;
};

// A Plan is one way to play the whole room, and what it leaves you with:
//   hp, weapon (0 = none), last (last monster the weapon killed, FRESH = none yet)
//   held: the card left for the next room, NOTHING_LEFT in the last room, or SKIPPED
constexpr int NOTHING_LEFT = -1, SKIPPED = -2;

struct RoomBot : Strategy {
  virtual double score(const Game& g, const Plan& p) = 0;   // higher = better
  Plan plan; int at = 0;
  void newGame() override { plan.n = at = 0; }
  Move choose(const Game& g, const Move*, int, Rng&) override {
    if (at == plan.n) {
      static const Weights none = {};
      plan = {}; at = 0; double top = 0;
      eachPlan<false>(g, none, [&](const Plan& p) {   // every plan you survive
        double s = p.value > 9e5 ? p.value : score(g, p);   // finishing the dungeon always comes first
        if (!plan.n || s > top) top = s, plan = p;
      });
      if (!plan.n) plan.m[0] = {Move::TAKE, 0, false}, plan.n = 1;   // every plan is deadly
    }
    return plan.m[at++];
  }
};
