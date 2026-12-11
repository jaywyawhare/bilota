#pragma once

#include <cstdint>

constexpr int NNUE_HIDDEN = 256, NNUE_BUCKETS = 8;

void nnueApply(int16_t (*accumulator)[NNUE_HIDDEN], const uint16_t *added, int addCount, const uint16_t *removed, int removeCount);
void nnueReset(int16_t (*accumulator)[NNUE_HIDDEN]);
int nnueEvaluate(const int16_t (*accumulator)[NNUE_HIDDEN], int side, int pieces);
