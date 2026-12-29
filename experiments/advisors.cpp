// Same look-ahead to the end, 100 futures, every plan tried equally; only the player inside the imagined games changes.
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <thread>
#include "bots.hpp"
int main(int argc, char** argv) {   // [GAMES]
  const int N = argc > 1 ? atoi(argv[1]) : 1000;
  for (int smart : {0, 1}) for (Goal goal : {HEALTH, WINS}) {
    std::atomic<int> next{0}, wins{0}; std::vector<std::thread> p; auto t0 = std::chrono::steady_clock::now(); std::atomic<long> score{0};
    for (unsigned t = 0; t < std::thread::hardware_concurrency(); t++) p.emplace_back([&] { for (int i; (i = next++) < N;) {
      uint8_t cards[DECK]; Rng d(1, i, 0), rng(1, i, 1); Game::shuffle(cards, d); Game g(cards, {});
      GreedyRule rule; rule.left = 1;
      while (!g.over) {
        std::vector<Plan> c; eachPlan<false>(g, TUNED, [&](const Plan& q) { for (auto& o : c) if (o.hp == q.hp && o.weapon == q.weapon && o.last == q.last && o.held == q.held) return; c.push_back(q); });
        if (c.empty()) { playPlan(g, greedyPlan(g, rule)); continue; }
        std::vector<double> sum(c.size());
        for (int s = 0; s < 100; s++) { Game dream = g; dream.imagine(rng); for (size_t k = 0; k < c.size(); k++) {
          Game x = dream; playPlan(x, c[k]); while (!x.over) playPlan(x, smart ? bestPlan(x, TUNED) : greedyPlan(x, rule));
          sum[k] += goal == WINS ? x.won + 1e-6 * x.hp : x.hp - x.monstersLeft(); } }
        playPlan(g, c[std::max_element(sum.begin(), sum.end()) - sum.begin()]);
      }
      wins += g.won; score += g.score(); } });
    for (auto& x : p) x.join();
    printf("dream player %s, goal %s: %.1f%% wins, average score %.1f, %.1fs per 1000 games\n", smart ? "evolved (26% alone)" : "greedy-left (0.75% alone)", goal == WINS ? "win the game" : "health minus monsters", 100. * wins / N, double(score) / N, std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count() * 1000 / N); fflush(stdout);
  }
}
