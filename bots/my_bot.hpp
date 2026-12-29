// Your bot. Change score(), then:   make && ./scoundrel try my-bot
//
// Every way to play the room comes through here, and the one with the highest score is played.
// Right now it wins 1 game in 280: it wants health, and dislikes leaving monsters behind.
//
// What you can use:
//   p.hp, p.weapon, p.last, p.held     what this plan leaves you with (see Plan in src/strategy.hpp)
//   g.hp, g.weapon, g.room, g.roomNo   how things are now
//   g.unseen(), g.knownBottom(cards)   cards still to come: never seen, and skipped earlier
//   kindOf(card), valueOf(card)        MONSTER, WEAPON or POTION, and 2 to 14 (J=11, Q=12, K=13, A=14)
//
// To look into the future, copy the game, call imagine(rng) on the copy to shuffle the hidden
// cards, and play it out. aheadPlan() in src/greedy.hpp is a short example.
#pragma once
#include "strategy.hpp"

struct MyBot : RoomBot {
  double score(const Game&, const Plan& p) override {
    if (p.held == SKIPPED) return -1000;   // skip only when everything else is deadly
    double s = p.hp;
    if (p.held != NOTHING_LEFT && kindOf(p.held) == MONSTER) s -= valueOf(p.held);
    return s;
  }
};
