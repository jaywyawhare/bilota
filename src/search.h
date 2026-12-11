#pragma once

#include <atomic>
#include <chrono>
#include <functional>
#include <pthread.h>
#include <utility>
#include <vector>

#include "position.h"

using Clock = std::chrono::steady_clock;
extern std::atomic<bool> stopFlag;
extern long long moveOverhead;
extern std::atomic<bool> infiniteSearch, pondering;
extern bool silent;
extern int numThreads, multiPv, strengthElo;

struct Tunable { const char *name; int value, min, max; };
enum {
    T_RAZOR, T_RFP_DEPTH, T_RFP_MARGIN, T_NULL_MOVE_DIV, T_PROBCUT_MARGIN, T_HISTORY_PRUNE, T_LMP_BASE, T_FUTILITY_BASE, T_FUTILITY_MARGIN,
    T_SEE_QUIET, T_SEE_NOISY, T_SINGULAR, T_LMR_BASE, T_LMR_DIV, T_LMR_HISTORY, T_BONUS, T_BONUS_MAX, T_MALUS, T_MALUS_LINEAR,
    T_MALUS_MAX, T_ASPIRATION, T_QSEARCH_DELTA, T_THREAT_ORDER, TUNE_COUNT
};
extern Tunable TUNE[TUNE_COUNT];

long long msSince(Clock::time_point start);
struct SearchLimits {
    int depth = MAX_PLY - 1, mate = 0;
    long long soft = 0, hard = 0;
    U64 nodes = 0;
    bool infinite = false, scale = false, ponder = false;
    std::vector<Move> searchMoves;
};

void setLimits(const SearchLimits &next);
void ponderHit();
void initReductions();
void clearSearch();
U64 totalNodes();
Move runSearch(const Game &game, bool print);
int lastScore();
U64 nodesForElo(int elo);

class SearchThread {
public:
    SearchThread() = default;
    explicit SearchThread(std::function<void()> work);
    SearchThread(SearchThread &&other) noexcept : handle(other.handle), running(std::exchange(other.running, false)) {}
    SearchThread &operator=(SearchThread &&other) noexcept { handle = other.handle; running = std::exchange(other.running, false); return *this; }
    bool joinable() const { return running; }
    void join();

private:
    pthread_t handle{};
    bool running = false;
};
