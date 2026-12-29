// Looks at EVERY possible next room (or next two), instead of 100 random futures. Same goal as the
// greedy bots: health minus monsters left, and the greedy bot plays the imagined rooms.
// A room the greedy bot has to leave counts as a room looked at.
//
// The trick for two rooms: what the greedy bot does in a room depends only on health, weapon, the card
// kept and the new cards. So each (state, new cards) is played once and remembered, clubs and spades
// count as the same card, and the average over the second room is one long weighted sum.
//
// every_room exact|sample LOOKS GAMES [FUTURES [FIRST_DECK]]    every_room check LOOKS POSITIONS FUTURES
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <thread>
#include <vector>
#define private public   // the few endings with hardly any cards left deal the deck in every order
#include "game.hpp"
#undef private
#include "bots.hpp"

static const GreedyRule RULE = [] { GreedyRule r; r.left = getenv("HEALTH") ? 0 : 1; return r; }();   // HEALTH=1: the old goal, health only (sample mode)
constexpr int KINDS = 31;   // 0-12 monsters 2..A (two of each), 13-21 weapons, 22-30 potions
static int kindId(int c) { return c < 13 ? c : c < 26 ? c - 13 : c - 13; }
static int cardOf(int k, bool second = false) { return k < 13 ? k + (second ? 13 : 0) : k + 13; }

// The greedy bot in one room: 'p'layed, 's'kipped or 'd'ead.
static char oneRoom(Game& x) {
  Plan p = greedyPlan(x, RULE);
  if (p.held == -2) { x.play(p.m[0]); return 's'; }
  if (p.n == 1 && x.roomSize > 1) { while (!x.over) x.play({Move::TAKE, 0, false}); return 'd'; }   // nothing survives
  playPlan(x, p);
  return x.over && !x.won ? 'd' : 'p';
}
static double worth(const Game& x) { return (x.hp - RULE.left * x.monstersLeft()) * 1e2 + x.weapon + (x.weapon ? std::min(x.last, 15) * .01 : 0); }
// When two plans tie, the greedy bot takes the first it finds, so the order of the cards can matter.
// `sorted` gives it the new cards in a fixed order, as the tables below do. Only the check uses it.
static bool sorted = false;
static double dream(Game& x, int looks) {
  while (!x.over && looks--) {
    if (sorted) { Game y = x; std::sort(y.room + (x.justSkipped || x.roomSize < 4 ? 0 : 1), y.room + y.roomSize, [](int a, int b) { return kindId(a) < kindId(b); }); if (oneRoom(y) != 'd') { x = y; continue; } }
    oneRoom(x);
  }
  return worth(x);
}

// All sets of three and of four kinds
static int id3[KINDS][KINDS][KINDS], id4[KINDS][KINDS][KINDS][KINDS];
struct Set { uint8_t k[4]; };
static std::vector<Set> sets3, sets4;
static bool can(int a, int b) { return b > a || (b == a && a < 13); }
static void makeSets() {
  for (int a = 0; a < KINDS; a++) for (int b = a; b < KINDS; b++) if (can(a, b)) for (int c = b; c < KINDS; c++) if (can(b, c) && !(a == c)) {
    id3[a][b][c] = int(sets3.size()); sets3.push_back({{uint8_t(a), uint8_t(b), uint8_t(c), 0}});
    for (int d = c; d < KINDS; d++) if (can(c, d) && b != d) { id4[a][b][c][d] = int(sets4.size()); sets4.push_back({{uint8_t(a), uint8_t(b), uint8_t(c), uint8_t(d)}}); }
  }
}
// How many real hands of cards each set stands for, given how many of each kind are unseen
static double pick(int have, int want) { return want == 0 ? 1 : want == 1 ? have : have * (have - 1) / 2; }
static double weightOf(const Set& s, int n, const int* have) {
  double w = 1;
  for (int i = 0; i < n;) { int j = i; while (j < n && s.k[j] == s.k[i]) j++; w *= pick(have[s.k[i]], j - i); i = j; }
  return w;
}
static void weights3(const int* have, float* w) {
  std::fill(w, w + sets3.size(), 0.f);
  int k[KINDS], n = 0; for (int i = 0; i < KINDS; i++) if (have[i]) k[n++] = i;
  for (int a = 0; a < n; a++) for (int b = a; b < n; b++) { if (a == b && have[k[a]] < 2) continue;
    for (int c = b; c < n; c++) { if (b == c && (have[k[b]] < 2 || a == b)) continue;
      w[id3[k[a]][k[b]][k[c]]] = a == b || b == c ? (a == b ? have[k[c]] : have[k[a]]) : have[k[a]] * have[k[b]] * have[k[c]]; } }
}

// What happens in a room, remembered for every set of new cards
struct Row { std::vector<float> v; std::vector<int32_t> next; std::vector<int16_t> faced; };   // next: state, -1 dead, -2 left the room
struct State { int hp, weapon, last, held; };   // held: kind or -1
constexpr int STATES = 20 * 150 * 32;
static int code(const State& s) { return ((s.hp - 1) * 150 + (s.weapon ? s.weapon - 1 : 0) * 15 + (s.last == FRESH ? 0 : s.last - 1)) * 32 + s.held + 1; }
static State decode(int c) { State s; s.held = c % 32 - 1; c /= 32; s.last = c % 15 ? c % 15 + 1 : FRESH; c /= 15; s.weapon = c % 10 ? c % 10 + 1 : 0; s.hp = c / 10 + 1; return s; }
static std::atomic<Row*> rows3[STATES], rows4[STATES], rows4stay[STATES];
static std::atomic<long> made{0};
static const Row& row(int c, int draw, bool mayLeave) {
  auto& slot = (draw == 3 ? rows3 : mayLeave ? rows4 : rows4stay)[c];
  if (Row* r = slot.load(std::memory_order_acquire)) return *r;
  const State s = decode(c); const auto& sets = draw == 3 ? sets3 : sets4;
  Row* r = new Row{std::vector<float>(sets.size()), std::vector<int32_t>(sets.size()), std::vector<int16_t>(sets.size())};
  for (size_t i = 0; i < sets.size(); i++) {
    uint8_t cards[DECK]; bool used[DECK] = {}; int n = 0;
    auto put = [&](int k) { int id = cardOf(k); if (used[id]) id = cardOf(k, true); if (used[id]) return false; used[id] = true; cards[n++] = uint8_t(id); return true; };
    bool ok = s.held < 0 || put(s.held);
    for (int j = 0; j < draw && ok; j++) ok = put(sets[i].k[j]);
    if (!ok) { r->next[i] = -1; continue; }   // three of a kind: never dealt
    for (int id = 0; id < DECK; id++) if (!used[id]) cards[n++] = uint8_t(id);
    Game x(cards, {}); x.hp = s.hp; x.weapon = s.weapon; x.last = s.last; x.justSkipped = !mayLeave;
    int before = x.monstersLeft(); char how = oneRoom(x);
    if (how == 'd') {   // how much is faced before dying depends on the order of the cards: average over all of them
      double sum = 0; int orders = 0, from = s.held < 0 ? 0 : 1, to = from + draw; std::sort(cards + from, cards + to);
      do { Game y(cards, {}); y.hp = s.hp; y.weapon = s.weapon; y.last = s.last; y.justSkipped = !mayLeave; oneRoom(y); orders++;
        sum += (before - y.monstersLeft()) * 1e2 + y.weapon + (y.weapon ? std::min(y.last, 15) * .01 : 0); } while (std::next_permutation(cards + from, cards + to));
      r->v[i] = float(sum / orders); r->next[i] = -1; continue;
    }
    r->faced[i] = int16_t(before - x.monstersLeft());
    r->v[i] = float((x.hp + r->faced[i]) * 1e2 + x.weapon + (x.weapon ? std::min(x.last, 15) * .01 : 0));
    r->next[i] = how == 'd' ? -1 : how == 's' ? -2 : code({x.hp, x.weapon, x.last, kindId(x.room[0])});   // the card kept comes first
  }
  Row* none = nullptr; made++;
  if (!slot.compare_exchange_strong(none, r)) { delete r; return *none; }
  return *r;
}
static double dot(const float* w, const float* v, size_t n) {
  #pragma clang fp reassociate(on)
  double s = 0;
  for (size_t i = 0; i < n; i++) s += double(w[i]) * v[i];
  return s;
}

static std::atomic<long long> seen{0};   // rooms covered
// The average worth of every plan, over every way the next rooms can come up
static std::vector<double> everyRoom(const Game& g, const std::vector<Plan>& c, int looks) {
  std::vector<double> value(c.size());
  int have[KINDS] = {}, unseen = 0;
  for (uint64_t u = g.unseen(); u; u &= u - 1) have[kindId(__builtin_ctzll(u))]++, unseen++;
  if (unseen < 4 * looks) {   // hardly any cards left: deal them in every order
    if (unseen > 7) { fprintf(stderr, "bug\n"); exit(1); }
    std::vector<uint8_t> order(g.deck + g.top, g.deck + g.top + unseen); std::sort(order.begin(), order.end()); double n = 0;
    do { Game d = g; std::copy(order.begin(), order.end(), d.deck + d.top); n++;
      for (size_t i = 0; i < c.size(); i++) { Game x = d; playPlan(x, c[i]); value[i] += dream(x, looks); }
    } while (std::next_permutation(order.begin(), order.end()));
    for (double& v : value) v /= n;
    return value;
  }
  std::vector<float> w(sets3.size());
  const double n3 = unseen * (unseen - 1.) * (unseen - 2) / 6, n4 = n3 * (unseen - 3) / 4;
  auto combos = [](double n, int k) { double r = 1; for (int i = 0; i < k; i++) r = r * (n - i) / (i + 1); return r; };
  struct P { size_t i; const Row* r; double left; };
  std::vector<P> play; size_t skip = c.size(); std::vector<double> sum(c.size());
  for (size_t i = 0; i < c.size(); i++) {
    if (c[i].held == -2) { skip = i; continue; }
    Game x = g; playPlan(x, c[i]);
    play.push_back({i, &row(code({x.hp, x.weapon, x.last, c[i].held < 0 ? -1 : kindId(c[i].held)}), 3, true), 0});
    int faced = 0, held = c[i].held; for (int j = 0; j < g.roomSize; j++) if (g.room[j] != held) faced += monsterIn(g.room[j]);
    play.back().left = g.monstersLeft() - faced;
  }
  if (looks == 1) {
    weights3(have, w.data());
    for (auto& p : play) value[p.i] = dot(w.data(), p.r->v.data(), w.size()) / n3 - p.left * 1e2, seen += (long long)n3;
  } else {
    const double m3 = combos(unseen - 3, 3), m4 = combos(unseen - 3, 4);
    std::vector<float> w4; std::vector<std::pair<int32_t, double>> memo;
    for (size_t a = 0; a < sets3.size(); a++) {
      double wa = weightOf(sets3[a], 3, have); if (!wa) continue;
      int rest[KINDS]; std::copy(have, have + KINDS, rest); for (int j = 0; j < 3; j++) rest[sets3[a].k[j]]--;
      weights3(rest, w.data()); w4.clear(); memo.clear();
      for (auto& p : play) {
        int32_t nx = p.r->next[a]; double v;
        if (nx == -1) v = p.r->v[a];
        else {
          int32_t key = nx == -2 ? -2 - (code({c[p.i].hp, c[p.i].weapon, c[p.i].last, -1})) - 1 : nx; double avg = 0; bool found = false;
          for (auto& m : memo) if (m.first == key) { avg = m.second; found = true; break; }
          if (!found) {
            if (nx == -2) {   // left the room: four new cards, and now it has to be played
              if (w4.empty()) { w4.resize(sets4.size()); for (size_t q = 0; q < sets4.size(); q++) w4[q] = float(weightOf(sets4[q], 4, rest)); }
              avg = dot(w4.data(), row(code({c[p.i].hp, c[p.i].weapon, c[p.i].last, -1}), 4, false).v.data(), w4.size()) / m4;
            } else avg = dot(w.data(), row(nx, 3, true).v.data(), w.size()) / m3;
            memo.push_back({key, avg});
          }
          v = avg + p.r->faced[a] * 1e2;
        }
        sum[p.i] += wa * v; seen.fetch_add((long long)(wa * m3), std::memory_order_relaxed);
      }
    }
    for (auto& p : play) value[p.i] = sum[p.i] / n3 - p.left * 1e2;
  }
  if (skip < c.size()) {
    const Row& r = row(code({g.hp, g.weapon, g.last, -1}), 4, false); double s = 0; const double m3 = combos(unseen - 4, 3);
    for (size_t a = 0; a < sets4.size(); a++) {
      double wa = weightOf(sets4[a], 4, have); if (!wa) continue;
      double v = r.v[a];
      if (looks == 2 && r.next[a] >= 0) {
        int rest[KINDS]; std::copy(have, have + KINDS, rest); for (int j = 0; j < 4; j++) rest[sets4[a].k[j]]--;
        weights3(rest, w.data());
        v = dot(w.data(), row(r.next[a], 3, true).v.data(), w.size()) / m3 + r.faced[a] * 1e2;
      }
      s += wa * v; seen.fetch_add((long long)(wa * (looks == 2 ? m3 : 1)), std::memory_order_relaxed);
    }
    value[skip] = s / n4 - g.monstersLeft() * 1e2;
  }
  return value;
}
static std::vector<Plan> plansOf(const Game& g) {
  std::vector<Plan> c;
  eachPlan<false>(g, TUNED, [&](const Plan& q) { for (auto& o : c) if (o.hp == q.hp && o.weapon == q.weapon && o.last == q.last && o.held == q.held) return; c.push_back(q); });
  return c;
}
static std::vector<double> sampled(const Game& g, const std::vector<Plan>& c, int looks, int futures, Rng& rng, std::vector<double>* sq = nullptr) {
  std::vector<double> sum(c.size()); if (sq) sq->assign(c.size(), 0);
  for (int s = 0; s < futures; s++) { Game d = g; d.imagine(rng);
    for (size_t i = 0; i < c.size(); i++) { Game x = d; playPlan(x, c[i]); double v = dream(x, looks); sum[i] += v; if (sq) (*sq)[i] += v * v; } }
  for (double& v : sum) v /= futures;
  return sum;
}
template <class F> static void everywhere(int n, F f) {
  std::atomic<int> next{0}; std::vector<std::thread> p;
  for (unsigned t = 0; t < std::thread::hardware_concurrency(); t++) p.emplace_back([&] { for (int i; (i = next++) < n;) f(i); });
  for (auto& x : p) x.join();
}

int main(int argc, char** argv) {
  if (argc < 4) { fprintf(stderr, "see the top of every_room.cpp\n"); return 2; }
  makeSets();
  const std::string mode = argv[1]; const int looks = atoi(argv[2]), N = atoi(argv[3]), futures = argc > 4 ? atoi(argv[4]) : 100;
  auto t0 = std::chrono::steady_clock::now(); auto secs = [&] { return std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count(); };
  sorted = getenv("SORTED");
  if (mode == "check") {   // random positions: exact average against the average of many random futures
    std::vector<std::vector<double>> z(N);
    everywhere(N, [&](int i) { uint8_t cards[DECK]; Rng d(7, i, 0), rng(7, i, 1); Game::shuffle(cards, d); Game g(cards, {});
      int stop = i % 13; for (int r = 0; r < stop; r++) { Game x = g; playPlan(x, greedyPlan(x, RULE)); if (x.over || x.taken) break; x.hp = std::max(x.hp, 6); g = x; }
      auto c = plansOf(g); if (c.empty()) return;
      auto e = everyRoom(g, c, looks); std::vector<double> sq; auto s = sampled(g, c, looks, futures, rng, &sq);
      for (size_t k = 0; k < c.size(); k++) { double var = sq[k] / futures - s[k] * s[k], se = std::sqrt(std::max(var, 0.) / futures); z[i].push_back(se < 1e-6 ? (std::fabs(e[k] - s[k]) < .02 ? 0 : 99) : (e[k] - s[k]) / se); if (getenv("SHOW") && std::fabs(z[i].back()) > 4) printf("pos %d unseen %d bottom %d room %d hp %d weapon %d/%d leave %d | plan hp %d w %d/%d held %d | exact %.3f sampled %.3f se %.4f\n", i, __builtin_popcountll(g.unseen()), g.end - g.top - __builtin_popcountll(g.unseen()), g.roomSize, g.hp, g.weapon, g.last, !g.justSkipped, c[k].hp, c[k].weapon, c[k].last, c[k].held, e[k], s[k], se); } });
    int n = 0, over2 = 0, over4 = 0; double sq = 0, worst = 0; for (auto& v : z) for (double x : v) n++, sq += x * x, over2 += std::fabs(x) > 2, over4 += std::fabs(x) > 4, worst = std::max(worst, std::fabs(x));
    printf("%d plans in %d positions, looks %d: typical gap %.2f standard errors (1 is perfect), %.1f%% beyond 2, %d beyond 4, worst %.1f\n", n, N, looks, std::sqrt(sq / n), 100. * over2 / n, over4, worst);
    return 0;
  }
  std::atomic<int> wins{0}; std::atomic<long> score{0}; std::atomic<long> decisions{0};
  const int from = argc > 5 ? atoi(argv[5]) : 0;
  everywhere(N, [&](int i) { i += from; uint8_t cards[DECK]; Rng d(1, i, 0), rng(1, i, 1); Game::shuffle(cards, d); Game g(cards, {});
    while (!g.over) {
      auto c = plansOf(g); if (c.empty()) { playPlan(g, greedyPlan(g, RULE)); continue; }
      auto v = mode == "exact" ? everyRoom(g, c, looks) : sampled(g, c, looks, futures, rng);
      playPlan(g, c[std::max_element(v.begin(), v.end()) - v.begin()]); decisions++;
    }
    wins += g.won; score += g.score(); });
  double p = double(wins) / N, t = secs();
  printf("%s, %d room(s) ahead%s: %d games, %.2f%% wins (+-%.2f), average score %.1f, %.1f s = %.1f s per 1,000 games; %.3g rooms covered per move, %ld tables\n", mode == "exact" ? "every room" : "random futures", looks,
         mode == "exact" ? "" : (" (" + std::to_string(futures) + ")").c_str(), N, 100 * p, 196 * std::sqrt(p * (1 - p) / N), double(score) / N, t, t * 1000 / N, double(seen) / decisions, made.load());
}
