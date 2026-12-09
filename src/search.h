#pragma once

#include <atomic>
#include <chrono>

#include "position.h"

using Clock = std::chrono::steady_clock;
extern std::atomic<bool> stopFlag;
extern long long moveOverhead;
extern bool infiniteSearch, silent;
extern int numThreads;

struct Tunable { const char *name; int value, min, max; };
enum {
    T_RAZOR, T_RFP_DEPTH, T_RFP_MARGIN, T_NULL_MOVE_DIV, T_PROBCUT_MARGIN, T_HISTORY_PRUNE, T_LMP_BASE, T_FUTILITY_BASE, T_FUTILITY_MARGIN,
    T_SEE_QUIET, T_SEE_NOISY, T_SINGULAR, T_LMR_BASE, T_LMR_DIV, T_LMR_HISTORY, T_BONUS, T_BONUS_MAX, T_MALUS, T_MALUS_LINEAR,
    T_MALUS_MAX, T_ASPIRATION, T_QSEARCH_DELTA, T_THREAT_ORDER, TUNE_COUNT
};
extern Tunable TUNE[TUNE_COUNT];

long long msSince(Clock::time_point start);
void setLimits(int depth, long long soft, long long hard, bool infinite, bool scale);
void initReductions();
void clearSearch();
U64 totalNodes();
Move runSearch(const Game &game, bool print);
