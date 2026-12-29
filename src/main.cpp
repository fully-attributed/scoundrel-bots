// scoundrel list
// scoundrel try <bot> [--games N] [--seed S]       how good is it? plays the video's 2,000 decks
// scoundrel rate <bot>                             its rating: 50 decks, and thinking costs points
// scoundrel run <bot> [--games N] [--seed S] [--or-equal] [--health H] [--fog] [--out file.json]   everything, as JSON
//     --fog reshuffles the face-down cards after every decision: a bot that peeks does worse, a fair one doesn't
// scoundrel replay <bot> --game I [--count N] [--seed S] [--or-equal]              one JSON game per line
// scoundrel rare <bot> [--games N] [--count R] [--seed S] [--or-equal]             win rates too small to see with `run`
//
// <bot> is a name from the list, a Python file such as bots/my_bot.py, "cmd:any program" (see
// src/outside.hpp), or ahead:ROOMS:FUTURES, e.g. ahead:2:500 (15 rooms = to the end).
// Game 7 has the same deck for every bot, as long as the seed is the same.
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <string>
#include <thread>
#include "bots.hpp"
#include "outside.hpp"

constexpr int MIN_SCORE = -208, MAX_HEALTH = 300, MAX_SCORE = MAX_HEALTH + 10, SCORES = MAX_SCORE - MIN_SCORE + 1;

struct Stats {
  uint64_t games = 0, wins = 0, moves = 0, skips = 0, cards = 0;
  uint64_t score[SCORES] = {}, diedIn[LAST_ROOM + 1] = {}, reached[LAST_ROOM + 1] = {};
  uint64_t hpSum[LAST_ROOM + 1] = {}, killer[15] = {}, killedArmed = 0;
  std::vector<uint64_t> winIds;
  uint64_t bestId = 0; int best = -999;
  void add(const Stats& o) {
    games += o.games; wins += o.wins; moves += o.moves; skips += o.skips; cards += o.cards;
    killedArmed += o.killedArmed;
    for (int i = 0; i < SCORES; i++) score[i] += o.score[i];
    for (int i = 0; i <= LAST_ROOM; i++) { diedIn[i] += o.diedIn[i]; reached[i] += o.reached[i]; hpSum[i] += o.hpSum[i]; }
    for (int i = 0; i < 15; i++) killer[i] += o.killer[i];
    for (auto w : o.winIds) if (winIds.size() < 20) winIds.push_back(w);
    if (o.best > best) best = o.best, bestId = o.bestId;
  }
};

static void playOne(Strategy& st, uint64_t seed, uint64_t id, Rules rules, bool fog, Stats& s) {
  uint8_t cards[DECK];
  Rng deckRng(seed, id, 0), rng(seed, id, 1), fogRng(seed, id, 5);
  Game::shuffle(cards, deckRng);
  Game g(cards, rules);
  st.newGame();
  Move moves[9], m{};
  int lastCard = 0, seenRoom = 0;
  while (!g.over) {
    if (g.roomNo != seenRoom) { seenRoom = g.roomNo; s.reached[seenRoom]++; s.hpSum[seenRoom] += g.hp; }
    int n = g.legal(moves);
    m = st.choose(g, moves, n, rng);
    s.moves++;
    if (fog) g.imagine(fogRng);   // after the decision, so knowing the old order is worthless
    if (m.type == Move::TAKE) { lastCard = g.room[m.slot]; s.cards++; }
    g.play(m);
  }
  s.games++; s.skips += g.skips; s.score[g.score() - MIN_SCORE]++;
  if (g.score() > s.best) s.best = g.score(), s.bestId = id;
  if (g.won) { s.wins++; if (s.winIds.size() < 20) s.winIds.push_back(id); }
  else { s.diedIn[g.roomNo]++; s.killer[valueOf(lastCard)]++; s.killedArmed += m.weapon; }
}

template <class T> static void arr(FILE* f, const char* key, const T* a, int from, int to, const char* tail = ",\n") {
  fprintf(f, "  \"%s\": [", key);
  for (int i = from; i <= to; i++) fprintf(f, "%s%llu", i > from ? ", " : "", (unsigned long long)a[i]);
  fprintf(f, "]%s", tail);
}

// The video's results, for `scoundrel try`.
struct Known { const char* who; double wins, score; };
constexpr Known LADDER[] = {
    {"random", 0, -176}, {"greedy", .00002, -80}, {"greedy-left", .0075, -60}, {"average human", .077, 0}, {"simple-rule", .16, -45},
    {"humans with 1,000+ games", .174, 0}, {"evolved", .26, -36}, {"ahead-end", .31, -16}, {"advisor", .41, -13}, {"advisor-wins", .55, -43},
    {"tournament", .65, -25}, {"tournament-deep", .69, -22}, {"best", .8275, -5}, {"seeing every card", .99, 0}};
static void ladder(const Entry& e, double games, double wins, double lo, double hi, double score, double secs) {
  double p = wins / games; bool shown = false;
  printf("\n%s won %.0f of %.0f games in %.1f seconds: %.4g%%, average score %.1f\n", e.name, wins, games, secs, 100 * p, score);
  printf("(with this many games, its real win rate is probably between %.3g%% and %.3g%%)\n\n", 100 * lo, 100 * hi);
  auto you = [&] { if (!shown) printf(">>  %6.2f%%  %5.0f   %s\n", 100 * p, score, e.name); shown = true; };
  printf("      wins   score\n");
  for (auto& k : LADDER) {
    if (std::string(k.who) == e.name) { you(); continue; }
    if (p < k.wins) you();
    printf("    %6.*f%%  ", k.wins < .001 && k.wins ? 3 : k.wins == .8275 ? 2 : k.wins < .2 ? 2 : 0, 100 * k.wins);
    if (k.score) printf("%5.0f   %s\n", k.score, k.who); else printf("        %s\n", k.who);
  }
  you();
}

static int run(const Entry& e, uint64_t games, uint64_t seed, Rules rules, bool fog, const char* out, bool trying = false) {
  int T = std::max(1u, std::thread::hardware_concurrency());
  std::vector<Stats> part(T);
  std::vector<std::thread> pool;
  auto t0 = std::chrono::steady_clock::now();
  for (int t = 0; t < T; t++) pool.emplace_back([&, t] {
    auto st = e.make();
    auto s = std::make_unique<Stats>();
    for (uint64_t i = games * t / T, hi = games * (t + 1) / T; i < hi; i++) playOne(*st, seed, i, rules, fog, *s);
    part[t] = *s;
  });
  for (auto& p : pool) p.join();
  double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
  Stats s; for (auto& p : part) s.add(p);

  double n = double(s.games), p = s.wins / n, z = 1.96, d = 1 + z * z / n;  // Wilson interval
  double mid = (p + z * z / (2 * n)) / d, half = z * std::sqrt(p * (1 - p) / n + z * z / (4 * n * n)) / d;
  double sum = 0; uint64_t acc = 0; int median = MIN_SCORE; bool found = false;
  for (int i = 0; i < SCORES; i++) {
    sum += double(s.score[i]) * (i + MIN_SCORE); acc += s.score[i];
    if (!found && acc * 2 >= s.games) median = i + MIN_SCORE, found = true;
  }
  int lo = 0, hi = SCORES - 1; while (!s.score[lo]) lo++; while (!s.score[hi]) hi--;
  double rooms = 0; for (int r = 1; r <= LAST_ROOM; r++) rooms += double(r - 1) * s.diedIn[r];
  rooms = (rooms + double(LAST_ROOM) * s.wins) / n;

  if (trying) { ladder(e, n, s.wins, s.wins ? std::max(0., mid - half) : 0., mid + half, sum / n, secs); return 0; }

  FILE* f = out ? fopen(out, "w") : stdout;
  if (!f) { perror(out); return 1; }
  fprintf(f, "{\n  \"strategy\": \"%s\",\n  \"description\": \"%s\",\n  \"weaponRule\": \"%s\",\n", e.name, e.description, rules.orEqual ? "lower or equal" : "lower");
  fprintf(f, "  \"startHealth\": %d,\n", rules.health);
  fprintf(f, "  \"seed\": %llu,\n  \"games\": %llu,\n  \"wins\": %llu,\n  \"winRate\": %.12g,\n  \"winRate95\": [%.12g, %.12g],\n",
          (unsigned long long)seed, (unsigned long long)s.games, (unsigned long long)s.wins, p, s.wins ? std::max(0., mid - half) : 0., mid + half);
  fprintf(f, "  \"meanScore\": %.6f,\n  \"medianScore\": %d,\n  \"worstScore\": %d,\n  \"bestScore\": %d,\n", sum / n, median, lo + MIN_SCORE, hi + MIN_SCORE);
  fprintf(f, "  \"meanRoomsCleared\": %.6f,\n  \"meanCardsFaced\": %.6f,\n  \"meanSkips\": %.6f,\n  \"meanDecisions\": %.6f,\n", rooms, s.cards / n, s.skips / n, s.moves / n);
  fprintf(f, "  \"deathsWhileUsingWeapon\": %llu,\n", (unsigned long long)s.killedArmed);
  arr(f, "diedInRoom_1to15", s.diedIn, 1, LAST_ROOM);
  arr(f, "reachedRoom_1to15", s.reached, 1, LAST_ROOM);
  fprintf(f, "  \"meanHealthOnEnteringRoom_1to15\": [");
  for (int r = 1; r <= LAST_ROOM; r++) fprintf(f, "%s%.4f", r > 1 ? ", " : "", s.reached[r] ? double(s.hpSum[r]) / s.reached[r] : 0);
  fprintf(f, "],\n");
  arr(f, "killedByMonster_2to14", s.killer, 2, 14);
  fprintf(f, "  \"scoreHistogramFrom\": %d,\n", lo + MIN_SCORE);
  arr(f, "scoreHistogram", s.score, lo, hi);
  fprintf(f, "  \"bestGame\": %llu,\n", (unsigned long long)s.bestId);
  arr(f, "someWinningGames", s.winIds.data(), 0, int(s.winIds.size()) - 1, "\n");
  fprintf(f, "}\n");
  if (out) fclose(f);
  fprintf(stderr, "%-13s %llu games in %.1fs (%.1fM/s)  wins %llu = %.4g%%  (1 in %.0f)  mean score %.2f  rooms cleared %.2f\n",
          e.name, (unsigned long long)s.games, secs, s.games / secs / 1e6, (unsigned long long)s.wins, 100 * p, p ? 1 / p : 0, sum / n, rooms);
  return 0;
}

// ---------- the rating ---------------------------------------------------------------
// The same 50 decks for everyone. 10 for every percent of wins, and 10 for every point of the
// average score: a point is worth 1% of a win, just like for the best bot. Then it costs 50
// whenever a bot thinks ten times as much, so thinking has to be worth it.
constexpr int RATED_FROM = 901, RATED = 50;
struct Rated { const char* who; int rating; };
constexpr Rated RATINGS[] = {
    {"random", 0}, {"greedy", 27}, {"greedy-left", 293}, {"simple-rule", 625}, {"ahead-end", 699}, {"evolved", 781}, {"advisor-wins", 784},
    {"advisor", 933}, {"tournament", 935}, {"tournament-deep", 1088}, {"best", 1329}, {"best-fast", 1421}};
static int rate(const Entry& e) {
  std::vector<int> won(RATED), score(RATED); std::vector<uint64_t> thought(RATED);
  std::atomic<int> next{0}; std::vector<std::thread> pool;
  for (unsigned t = 0; t < std::max(1u, std::thread::hardware_concurrency()); t++) pool.emplace_back([&] {
    auto st = e.make();
    for (int i; (i = next++) < RATED;) {
      uint8_t cards[DECK]; Rng deckRng(1, RATED_FROM + i, 0), rng(1, RATED_FROM + i, 1);
      Game::shuffle(cards, deckRng); Game g(cards, {}); st->newGame();
      while (!g.over) {
        Move moves[9]; int n = g.legal(moves);
        thoughts = 0; Move m = st->choose(g, moves, n, rng); thought[i] += thoughts;
        g.play(m);
      }
      won[i] = g.won; score[i] = g.score(); fputs(g.won ? "O" : ".", stderr);
    }
  });
  for (auto& p : pool) p.join();
  double wins = 0, points = 0, thinking = 0;
  for (int i = 0; i < RATED; i++) wins += won[i], points += score[i], thinking += double(thought[i]);
  wins /= RATED; points /= RATED; thinking /= RATED;
  double cost = 50 * std::log10(std::max(1., thinking));
  int rating = std::max(0, int(std::floor(1000 + 1000 * wins + 10 * points - cost + .5)));
  printf("\n\n%s: rating %d\n\n", e.name, rating);
  printf("  start                                 1000\n");
  printf("  %2.0f of %d decks won                    %+5.0f\n", wins * RATED, RATED, 1000 * wins);
  printf("  %6.1f points on average              %+5.0f\n", points, 10 * points);
  printf("  %-12.3g thoughts a game            %+5.0f\n\n", thinking, -cost);
  bool shown = false;
  auto you = [&] { if (!shown) printf(">> %5d   %s\n", rating, e.name); shown = true; };
  for (auto& k : RATINGS) {
    if (std::string(k.who) == e.name) { you(); continue; }
    if (rating < k.rating) you();
    printf("   %5d   %s\n", k.rating, k.who);
  }
  you();
  return 0;
}

static void replay(const Entry& e, uint64_t id, uint64_t seed, Rules rules) {
  auto st = e.make(); st->newGame();
  uint8_t cards[DECK];
  Rng deckRng(seed, id, 0), rng(seed, id, 1);
  Game::shuffle(cards, deckRng);
  Game g(cards, rules);
  printf("{\"strategy\":\"%s\",\"seed\":%llu,\"game\":%llu,\"orEqual\":%s,\"startHealth\":%d,\"deck\":[", e.name, (unsigned long long)seed, (unsigned long long)id, rules.orEqual ? "true" : "false", rules.health);
  for (int i = 0; i < DECK; i++) printf("%s\"%s\"", i ? "," : "", cardName(cards[i]).c_str());
  printf("],\"steps\":[");
  Move moves[9]; bool first = true;
  while (!g.over) {
    int n = g.legal(moves);
    printf("%s{\"room\":%d,\"cards\":[", first ? "" : ",", g.roomNo); first = false;
    for (int i = 0; i < g.roomSize; i++) printf("%s\"%s\"", i ? "," : "", cardName(g.room[i]).c_str());
    Move m = st->choose(g, moves, n, rng);
    std::string took = m.type == Move::TAKE ? cardName(g.room[m.slot]) : "";
    g.play(m);
    if (m.type == Move::SKIP) printf("],\"options\":%d,\"do\":\"skip\"", n);
    else printf("],\"options\":%d,\"do\":\"take\",\"card\":\"%s\",\"withWeapon\":%s", n, took.c_str(), m.weapon ? "true" : "false");
    printf(",\"health\":%d,\"weapon\":%d,\"weaponLast\":%d}", g.hp, g.weapon, g.last == FRESH ? 0 : g.last);
  }
  printf("],\"won\":%s,\"score\":%d}\n", g.won ? "true" : "false", g.score());
}

// Multilevel splitting. P(win) = P(clear room 1) * P(clear 2 | cleared 1) * ... : each factor
// is large enough to measure. Play N games up to the next room, then start the next stage
// from N picks among the survivors. Picks favour promising positions by a factor V, and
// each pick carries weight 1/V to cancel that, so the estimate stays unbiased for any V.
// Only valid for strategies that keep no memory between moves.
static int rare(const Entry& e, uint64_t N, uint64_t runs, uint64_t seed, Rules rules, double tilt) {
  struct Particle { Game g; double w; };
  std::vector<double> est(runs);
  std::vector<std::array<double, LAST_ROOM + 1>> reach(runs);
  std::atomic<uint64_t> nextRun{0};
  std::vector<std::thread> pool;
  for (unsigned t = 0; t < std::max(1u, std::thread::hardware_concurrency()); t++) pool.emplace_back([&] {
    auto st = e.make();
    for (uint64_t r; (r = nextRun++) < runs;) {
      Rng rng(seed, r, 2);
      std::vector<Particle> cur, nxt;
      std::vector<double> cum;   // running total of weight * V over the survivors
      reach[r].fill(0);
      for (int room = 1; room <= LAST_ROOM && (room == 1 || !cur.empty()); room++) {
        nxt.clear();
        double alive = 0, total = room == 1 ? 1 : cum.back(), shift = rng.next() * 0x1p-64;
        size_t at = 0;
        for (uint64_t i = 0; i < N; i++) {
          uint8_t cards[DECK];
          if (room == 1) Game::shuffle(cards, rng);
          else { double x = (i + shift) / N * total; while (at + 1 < cum.size() && cum[at] <= x) at++; }
          Game g = room == 1 ? Game(cards, rules) : cur[at].g;
          double w = room == 1 ? 1. / N : total / N / std::exp(tilt * g.hindsight());
          Move moves[9];
          while (!g.over && g.roomNo == room) { int n = g.legal(moves); g.play(st->choose(g, moves, n, rng)); }
          if (!g.over || g.won) alive += w;
          if (!g.over) nxt.push_back({g, w});
        }
        reach[r][room] = alive;   // probability of clearing this room
        std::swap(cur, nxt);
        cum.clear(); double c = 0;
        for (auto& q : cur) cum.push_back(c += q.w * std::exp(tilt * q.g.hindsight()));
      }
      est[r] = reach[r][LAST_ROOM];
    }
  });
  for (auto& p : pool) p.join();
  printf("{\n  \"strategy\": \"%s\", \"weaponRule\": \"%s\", \"method\": \"multilevel splitting\", \"gamesPerStage\": %llu, \"repeats\": %llu,\n  \"clearsRoom_1to15\": [",
         e.name, rules.orEqual ? "lower or equal" : "lower", (unsigned long long)N, (unsigned long long)runs);
  for (int k = 1; k <= LAST_ROOM; k++) { double m = 0; for (auto& a : reach) m += a[k] / runs; printf("%s%.4g", k > 1 ? ", " : "", m); }
  double m = 0, v = 0; for (double x : est) m += x / runs;
  for (double x : est) v += (x - m) * (x - m) / (runs > 1 ? runs - 1 : 1);
  double se = std::sqrt(v / runs);
  printf("],\n  \"winRate\": %.4g, \"standardError\": %.2g, \"oneIn\": %.4g\n}\n", m, se, 1 / m);
  return 0;
}

int main(int argc, char** argv) {
  std::string cmd = argc > 1 ? argv[1] : "";
  if (cmd == "list") { for (auto& e : STRATEGIES) printf("%-16s %s\n", e.name, e.description); return 0; }
  if (argc < 3 || (cmd != "try" && cmd != "rate" && cmd != "run" && cmd != "replay" && cmd != "rare")) {
    fprintf(stderr, "usage: ./scoundrel list\n       ./scoundrel try|rate|run|replay|rare <bot> [options]      e.g. ./scoundrel try my-bot\n"); return 2;
  }
  const Entry* e = nullptr;
  for (auto& x : STRATEGIES) if (x.name == std::string(argv[2])) e = &x;
  int rooms, samples; Entry custom; std::string label = argv[2], json;
  if (!e && sscanf(argv[2], "ahead:%d:%d", &rooms, &samples) == 2 && rooms > 0 && samples > 0) {
    custom = {label.c_str(), "Looks ahead rooms:futures, goal: health minus monsters left", bot<Ahead>(1, rooms, samples)};
    e = &custom;
  }
  if (!e && Outside::wants(label)) {
    if (label.rfind("cmd:", 0) != 0 && access(label.c_str(), R_OK)) { fprintf(stderr, "there is no file %s\n", label.c_str()); return 2; }
    for (char c : label) { if (c == '"' || c == '\\') json += '\\'; json += c; }
    custom = {json.c_str(), "A program of its own", bot<Outside>(label)};
    e = &custom;
  }
  if (!e) { fprintf(stderr, "there is no bot called '%s'. See them all with: ./scoundrel list\n", argv[2]); return 2; }
  uint64_t games = cmd == "try" ? 2000 : 1000000, seed = 1, id = 0, count = 1; const char* out = nullptr; Rules rules; double tilt = 0.25; bool fog = false;
  for (int i = 3; i < argc; i++) {
    std::string a = argv[i];
    if (a == "--or-equal") { rules.orEqual = true; continue; }
    if (a == "--fog") { fog = true; continue; }
    if (i + 1 >= argc) { fprintf(stderr, "%s needs a value\n", a.c_str()); return 2; }
    const char* v = argv[++i];
    if (a == "--games") games = strtoull(v, 0, 10);
    else if (a == "--seed") seed = strtoull(v, 0, 10);
    else if (a == "--game") id = strtoull(v, 0, 10);
    else if (a == "--count") count = strtoull(v, 0, 10);
    else if (a == "--tilt") tilt = atof(v);
    else if (a == "--health") {
      rules.health = atoi(v);
      if (rules.health < 1 || rules.health > MAX_HEALTH) { fprintf(stderr, "--health must be 1 to %d\n", MAX_HEALTH); return 2; }
    }
    else if (a == "--out") out = v;
    else { fprintf(stderr, "unknown option %s\n", a.c_str()); return 2; }
  }
  if (!games) { fprintf(stderr, "--games must be at least 1\n"); return 2; }
  if (cmd == "rate") return rate(*e);
  if (cmd == "try") return run(*e, games, seed, rules, fog, nullptr, true);
  if (cmd == "run") return run(*e, games, seed, rules, fog, out);
  if (cmd == "rare") return rare(*e, games, std::max<uint64_t>(count, 2), seed, rules, tilt);
  for (uint64_t i = 0; i < count; i++) replay(*e, id + i, seed, rules);
}
