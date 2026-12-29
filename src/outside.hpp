// Lets a bot be any other program. It gets one JSON object per line on its input, and answers
// with one of the "moves" in it. After that it may add " # 57": how many ways to play a room it
// just tried in its head, for the rating. See bots/scoundrel.py. Such a bot cannot peek: it only gets
// what a player at the table would know.
#pragma once
#include <fcntl.h>
#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <mutex>
#include <string>
#include <vector>
#include "strategy.hpp"

extern char** environ;

inline std::string cardName(int c) {
  static const char* R[] = {"2","3","4","5","6","7","8","9","10","J","Q","K","A"};
  return std::string(R[valueOf(c) - 2]) + (c < 13 ? "C" : c < 26 ? "S" : c < 35 ? "D" : "H");
}

struct Outside : Strategy {
  std::string command; pid_t pid = 0; FILE *to = nullptr, *from = nullptr;
  // "bots/my_bot.py" runs with python3, "cmd:node my_bot.js" runs as written
  static bool wants(const std::string& s) { return s.rfind("cmd:", 0) == 0 || (s.size() > 3 && s.substr(s.size() - 3) == ".py"); }

  explicit Outside(const std::string& what) : command(what) {
    static std::mutex oneAtATime; std::lock_guard<std::mutex> lock(oneAtATime);   // so no other bot inherits these pipes
    signal(SIGPIPE, SIG_IGN);
    int in[2], out[2];
    if (pipe(in) || pipe(out)) fail("could not be started");
    for (int f : {in[0], in[1], out[0], out[1]}) fcntl(f, F_SETFD, FD_CLOEXEC);
    posix_spawn_file_actions_t act; posix_spawn_file_actions_init(&act);
    posix_spawn_file_actions_adddup2(&act, in[0], 0); posix_spawn_file_actions_adddup2(&act, out[1], 1);
    bool py = what.rfind("cmd:", 0) != 0; std::string line = py ? what : what.substr(4);
    std::vector<const char*> a = py ? std::vector<const char*>{"python3", line.c_str(), nullptr} : std::vector<const char*>{"sh", "-c", line.c_str(), nullptr};
    if (posix_spawnp(&pid, a[0], &act, nullptr, const_cast<char**>(a.data()), environ)) fail("could not be started");
    posix_spawn_file_actions_destroy(&act);
    close(in[0]); close(out[1]); to = fdopen(in[1], "w"); from = fdopen(out[0], "r");
  }
  ~Outside() override { fclose(to); fclose(from); int s; waitpid(pid, &s, 0); }

  void fail(const std::string& why) const {   // stops everything, and says it once
    static std::mutex once; once.lock();
    usleep(200000);   // let the bot's own error message come out first
    fprintf(stderr, "\n%s %s\n", command.c_str(), why.c_str()); std::_Exit(1);
  }
  void newGame() override { fputs("{\"new\": true}\n", to); }

  static std::string text(const Move& m, const Game& g) {
    return m.type == Move::SKIP ? "skip" : cardName(g.room[m.slot]) + (m.weapon ? " with weapon" : "");
  }
  template <class F> static std::string list(int n, F item) {
    std::string s = "[";
    for (int i = 0; i < n; i++) s += (i ? ", \"" : "\"") + item(i) + "\"";
    return s + "]";
  }
  Move choose(const Game& g, const Move* moves, int n, Rng&) override {
    std::vector<int> hidden; for (uint64_t u = g.unseen(); u; u &= u - 1) hidden.push_back(__builtin_ctzll(u));
    const uint8_t* bottom; int k = g.knownBottom(bottom);
    fprintf(to, "{\"health\": %d, \"maxHealth\": %d, \"weapon\": %d, \"weaponLast\": %d, \"roomNumber\": %d, \"taken\": %d, \"justSkipped\": %s, "
                "\"room\": %s, \"unseen\": %s, \"bottom\": %s, \"moves\": %s}\n",
            g.hp, g.rules.health, g.weapon, g.last == FRESH ? 0 : g.last, g.roomNo, g.taken, g.justSkipped ? "true" : "false",
            list(g.roomSize, [&](int i) { return cardName(g.room[i]); }).c_str(), list(int(hidden.size()), [&](int i) { return cardName(hidden[i]); }).c_str(),
            list(k, [&](int i) { return cardName(bottom[i]); }).c_str(), list(n, [&](int i) { return text(moves[i], g); }).c_str());
    fflush(to);
    char line[256];
    if (!fgets(line, sizeof line, from)) fail("stopped before the game was over");
    std::string answer = line; while (!answer.empty() && isspace((unsigned char)answer.back())) answer.pop_back();
    size_t hash = answer.find(" # ");
    if (hash != std::string::npos) { think(strtoull(answer.c_str() + hash + 3, nullptr, 10)); answer.resize(hash); }
    for (int i = 0; i < n; i++) if (answer == text(moves[i], g)) return moves[i];
    fail("answered \"" + answer + "\", which is not one of " + list(n, [&](int i) { return text(moves[i], g); }));
    return moves[0];
  }
};
