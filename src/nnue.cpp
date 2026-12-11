#include "nnue.h"

#include <algorithm>
#include <cstring>

constexpr int QA = 255, QB = 64, OUTPUT_SCALE = 400;

struct Network { int16_t feature[768][NNUE_HIDDEN], bias[NNUE_HIDDEN], output[NNUE_BUCKETS][2 * NNUE_HIDDEN]; int32_t outputBias[NNUE_BUCKETS]; };

alignas(64) static const unsigned char NET_BYTES[] = {
#embed "../nets/bilota.nnue"
};
static_assert(sizeof(NET_BYTES) == sizeof(Network), "network file does not match NNUE_HIDDEN");

/**
 * Copies the embedded network into an aligned struct once.
 * @return (const Network&) the network
 */
static const Network &network() {
    alignas(64) static Network net = [] { Network loaded; memcpy(&loaded, NET_BYTES, sizeof(loaded)); return loaded; }();
    return net;
}

/**
 * Applies added and removed features to both perspectives in one pass when the shape is a common move.
 * @param accumulator (int16_t(*)[NNUE_HIDDEN]) white and black accumulators
 * @param added (const uint16_t*) features to add, piece * 64 + square
 * @param addCount (int) number added
 * @param removed (const uint16_t*) features to remove
 * @param removeCount (int) number removed
 */
void nnueApply(int16_t (*accumulator)[NNUE_HIDDEN], const uint16_t *added, int addCount, const uint16_t *removed, int removeCount) {
    const Network &net = network();
    for (int color = 0; color < 2; color++) {
        int16_t *acc = accumulator[color];
        auto column = [&](int feature) { return net.feature[color ? (feature / 64 + 6) % 12 * 64 + (feature % 64 ^ 56) : feature]; };
        if (addCount == 1 && removeCount == 1) {
            const int16_t *a = column(added[0]), *r = column(removed[0]);
            for (int i = 0; i < NNUE_HIDDEN; i++) acc[i] += a[i] - r[i];
        } else if (addCount == 1 && removeCount == 2) {
            const int16_t *a = column(added[0]), *r = column(removed[0]), *q = column(removed[1]);
            for (int i = 0; i < NNUE_HIDDEN; i++) acc[i] += a[i] - r[i] - q[i];
        } else if (addCount == 2 && removeCount == 2) {
            const int16_t *a = column(added[0]), *b = column(added[1]), *r = column(removed[0]), *q = column(removed[1]);
            for (int i = 0; i < NNUE_HIDDEN; i++) acc[i] += a[i] + b[i] - r[i] - q[i];
        } else {
            for (int k = 0; k < addCount; k++) { const int16_t *a = column(added[k]); for (int i = 0; i < NNUE_HIDDEN; i++) acc[i] += a[i]; }
            for (int k = 0; k < removeCount; k++) { const int16_t *r = column(removed[k]); for (int i = 0; i < NNUE_HIDDEN; i++) acc[i] -= r[i]; }
        }
    }
}

/**
 * Sets both accumulators to the feature bias, the empty-board state.
 * @param accumulator (int16_t(*)[NNUE_HIDDEN]) white and black accumulators
 */
void nnueReset(int16_t (*accumulator)[NNUE_HIDDEN]) {
    for (int color = 0; color < 2; color++) memcpy(accumulator[color], network().bias, sizeof(network().bias));
}

/**
 * Network eval through squared clipped ReLU of both perspectives.
 * @param accumulator (const int16_t(*)[NNUE_HIDDEN]) white and black accumulators
 * @param side (int) side to move
 * @param pieces (int) pieces on the board, which picks the output bucket
 * @return (int) centipawns for the side to move
 */
int nnueEvaluate(const int16_t (*accumulator)[NNUE_HIDDEN], int side, int pieces) {
    const Network &net = network();
    int sum = 0, bucket = std::min((pieces - 2) / 4, NNUE_BUCKETS - 1);
    for (int half = 0; half < 2; half++) {
        const int16_t *values = accumulator[side ^ half], *weights = net.output[bucket] + half * NNUE_HIDDEN;
        for (int i = 0; i < NNUE_HIDDEN; i++) {
            int16_t clipped = std::clamp<int16_t>(values[i], 0, QA), product = clipped * weights[i];
            sum += product * clipped;
        }
    }
    return (sum / QA + net.outputBias[bucket]) * OUTPUT_SCALE / (QA * QB);
}
