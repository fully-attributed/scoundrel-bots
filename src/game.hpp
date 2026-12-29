// Scoundrel v1.0 (Zach Gage & Kurt Bieg, 2011): the rules, and nothing else.
//
// Where the official text leaves room for doubt, this is what we play:
//  * A used weapon may only hit a monster strictly lower than its last kill.
//    Rules::orEqual allows an equal one too, a variant some people play.
//  * A skipped room is scooped up in one motion, so its cards keep the order they came in.
//  * The deck is 44 cards and every room uses 3, so the 15th room has only 2 cards.
//    Both must be faced, and it cannot be skipped (skipping would change nothing).
//  * On death the score is minus every monster not yet faced, in the room or the deck.
#pragma once
#include <cstdint>
#include <cstring>

constexpr int DECK = 44, MAX_HP = 20, LAST_ROOM = 15;
constexpr int FRESH = 99;  // `last` of a weapon that has not killed anything

// Card ids: 0-12 clubs 2..A, 13-25 spades 2..A, 26-34 diamonds 2..10, 35-43 hearts 2..10
enum Kind : uint8_t { MONSTER, WEAPON, POTION };
inline Kind kindOf(int c) { return c < 26 ? MONSTER : c < 35 ? WEAPON : POTION; }
inline int valueOf(int c) { return c < 13 ? c + 2 : c < 26 ? c - 11 : c < 35 ? c - 24 : c - 33; }

struct Rng {  // splitmix64
  uint64_t s;
  static uint64_t mix(uint64_t z) {
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ULL;
    z = (z ^ (z >> 27)) * 0x94d049bb133111ebULL;
    return z ^ (z >> 31);
  }
  // stream 0 shuffles the deck, stream 1 belongs to the strategy, so game #i has
  // the same deck for every strategy.
  Rng(uint64_t seed, uint64_t game, uint64_t stream)
      : s(mix(mix(mix(seed + 0x9e3779b97f4a7c15ULL) ^ game) + stream * 0xd1b54a32d192ed03ULL)) {}
  uint64_t next() { return mix(s += 0x9e3779b97f4a7c15ULL); }
  int below(int n) { return int((unsigned __int128)next() * n >> 64); }
};

// How much a bot has thought, for its rating. One thought is one way to play a room, tried in its head.
// eachPlan, the solver and every room played on a copy of the game count by themselves. If your bot
// tries rooms in a way of its own, call think() for each one.
inline constinit thread_local uint64_t thoughts = 0;
inline void think(uint64_t n = 1) { thoughts += n; }

struct Rules {
  bool orEqual = false;    // variant: a used weapon may also hit an equal monster
  int health = MAX_HP;     // starting health, which is also the cap; 20 in the real game
};

struct Move {
  enum Type : uint8_t { SKIP, TAKE } type;
  uint8_t slot;       // index into the room, for TAKE
  bool weapon;        // fight this monster with the weapon?
};

class Game {
 public:
  // --- what the player can see -------------------------------------------------
  int hp = MAX_HP;
  int weapon = 0;            // 0 = none
  int last = FRESH;          // last monster the weapon killed
  uint8_t room[4];
  int roomSize = 0;
  int roomNo = 1;            // 1..15, counts rooms faced, not skipped
  int taken = 0;             // cards taken from this room so far
  bool potionUsed = false;   // this turn
  bool justSkipped = false;
  bool over = false, won = false;
  int skips = 0;
  Rules rules;

  int deckSize() const { return end - top; }
  // Cards never shown yet, as a bitmask of ids. The player can work this out by counting.
  uint64_t unseen() const { return unseenMask; }
  // Skipped cards the player knows to be at the bottom, in the order they will come up.
  int knownBottom(const uint8_t*& cards) const {
    int from = top > DECK ? top : DECK;
    cards = deck + from;
    return end - from;
  }
  bool canUseWeapon(int monster) const {
    return weapon && (rules.orEqual ? monster <= last : monster < last);
  }
  int legal(Move* out) const {
    int n = 0;
    if (over) return 0;
    if (taken == 0 && !justSkipped && roomSize == 4) out[n++] = {Move::SKIP, 0, false};
    for (int i = 0; i < roomSize; i++) {
      out[n++] = {Move::TAKE, uint8_t(i), false};
      if (kindOf(room[i]) == MONSTER && canUseWeapon(valueOf(room[i])))
        out[n++] = {Move::TAKE, uint8_t(i), true};
    }
    return n;
  }
  int score() const { return finalScore; }
  // For the rare-event estimator only: looks at hidden cards, so a fair bot must not call it.
  // Health plus potions minus monsters still to come: how promising is this position really?
  int hindsight() const {
    int s = hp;
    auto add = [&](int c) { if (kindOf(c) != WEAPON) s += kindOf(c) == POTION ? valueOf(c) : -valueOf(c); };
    for (int i = 0; i < roomSize; i++) add(room[i]);
    for (int i = top; i < end; i++) add(deck[i]);
    return s;
  }

  // For the solver only: the room, then the hidden deck in order. Strategies must not call it.
  int cardsToCome(uint8_t* out) const {
    int n = 0;
    for (int i = 0; i < roomSize; i++) out[n++] = room[i];
    for (int i = top; i < end; i++) out[n++] = deck[i];
    return n;
  }

  // Total value of the monsters not faced yet. Fair to use: a player can count it from the discards.
  int monstersLeft() const {
    int s = 0;
    for (int i = 0; i < roomSize; i++) if (kindOf(room[i]) == MONSTER) s += valueOf(room[i]);
    for (int i = top; i < end; i++) if (kindOf(deck[i]) == MONSTER) s += valueOf(deck[i]);
    return s;
  }

  // --- running the game ----------------------------------------------------------
  Game(const uint8_t* cards, Rules r) : rules(r) {
    memcpy(deck, cards, DECK);
    hp = rules.health;
    top = 0; end = DECK;
    unseenMask = (1ULL << DECK) - 1;
    deal();
  }
  static void shuffle(uint8_t* cards, Rng& rng) {
    for (int i = 0; i < DECK; i++) cards[i] = uint8_t(i);
    for (int i = DECK - 1; i > 0; i--) {
      int j = rng.below(i + 1);
      uint8_t t = cards[i]; cards[i] = cards[j]; cards[j] = t;
    }
  }
  // For players that imagine how the game could go on: deals the cards never seen in a new
  // random order. Known cards at the bottom stay put. A strategy that copies the game must
  // call this on the copy before playing it, or it would be peeking.
  void imagine(Rng& rng) {
    for (int i = DECK - 1; i > top; i--) {
      int j = top + rng.below(i - top + 1);
      uint8_t t = deck[i]; deck[i] = deck[j]; deck[j] = t;
    }
  }
  void play(Move m) {
    if (m.type == Move::SKIP) {
      for (int i = 0; i < 4; i++) deck[end++] = room[i];
      roomSize = 0; justSkipped = true; skips++;
      deal();
      return;
    }
    int c = room[m.slot], v = valueOf(c);
    for (int i = m.slot; i + 1 < roomSize; i++) room[i] = room[i + 1];
    roomSize--; taken++;
    bool healedLast = false;
    switch (kindOf(c)) {
      case WEAPON: weapon = v; last = FRESH; break;
      case POTION:
        if (!potionUsed) { hp = hp + v > rules.health ? rules.health : hp + v; potionUsed = true; }
        healedLast = true;
        break;
      case MONSTER:
        if (m.weapon) { if (v > weapon) hp -= v - weapon; last = v; }
        else hp -= v;
        break;
    }
    if (hp <= 0) { think(); hp = 0; over = true; finalScore = -monstersLeft(); return; }
    if (roomSize == 0 && top == end) {
      think();
      over = won = true;
      finalScore = hp == rules.health && healedLast ? hp + v : hp;
      return;
    }
    if (taken == 3) { think(); roomNo++; taken = 0; potionUsed = false; justSkipped = false; deal(); }
  }

 private:
  uint8_t deck[DECK + 4 * (LAST_ROOM + 1)];
  int top, end;
  uint64_t unseenMask;
  int finalScore = 0;
  void deal() {
    while (roomSize < 4 && top < end) {
      room[roomSize++] = deck[top];
      unseenMask &= ~(1ULL << deck[top++]);
    }
  }
};
