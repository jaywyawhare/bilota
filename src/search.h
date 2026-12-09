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
    T_RAZOR, T_RFP_DEPTH, T_RFP_MARGIN, T_NMP_DIV, T_PROBCUT_MARGIN, T_HIST_PRUNE, T_LMP_BASE, T_FUT_BASE, T_FUT_MARGIN,
    T_SEE_QUIET, T_SEE_NOISY, T_SINGULAR, T_LMR_BASE, T_LMR_DIV, T_LMR_HIST, T_BONUS, T_BONUS_MAX, T_MALUS, T_MALUS_LIN,
    T_MALUS_MAX, T_ASPIRATION, T_QS_DELTA, NTUNE
};
extern Tunable TUNE[NTUNE];

long long msSince(Clock::time_point start);
void setLimits(int depth, long long soft, long long hard, bool infinite, bool scale);
void initLMR();
void clearSearch();
U64 totalNodes();
Move runSearch(const Game &game, bool print);
