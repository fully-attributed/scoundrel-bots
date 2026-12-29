// A stacked deck for the one scoring rule that random games never reach: finishing on full
// health with a potion as the last card scores health + that potion.
#include <cstdio>
#include "game.hpp"
int main() {
  uint8_t d[DECK]; int n = 0;
  d[n++] = 34;                                                    // 10 of diamonds
  for (int v = 14; v >= 2; v--) d[n++] = v - 2, d[n++] = v + 11;  // every monster, high to low
  for (int i = 0; i < 9; i++) { d[n++] = 35 + i; if (i < 8) d[n++] = 26 + i; }  // potions 2..10, weapons between
  Rules r; r.health = 30; r.orEqual = true;       // A K Q J twice against a 10 costs 20 health
  Game g(d, r); int low = 30; bool legal = true;
  while (!g.over) {             // always the leftmost card, so cards are faced in deck order
    bool m = kindOf(g.room[0]) == MONSTER;
    if (m) legal &= g.canUseWeapon(valueOf(g.room[0]));
    g.play({Move::TAKE, 0, m}); if (g.hp < low) low = g.hp;
  }
  bool ok = legal && n == DECK && g.won && low == 10 && g.hp == 30 && g.score() == 40;
  printf("%s  potion bonus: lowest health %d, final health %d, score %d (want 10, 30, 40)\n", ok ? "ok" : "FAILED", low, g.hp, g.score());
  return !ok;
}
