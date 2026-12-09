#include "tt.h"

TT tt;

/**
 * Reallocates the table to the largest power-of-two number of buckets that fits.
 * @param mb (size_t) size budget in MiB
 */
void TT::resize(size_t mb) {
    size_t n = 1;
    while (n * 2 * TT_BUCKET * sizeof(TTEntry) <= mb * 1024 * 1024) n *= 2;
    entries.reset(new TTEntry[n * TT_BUCKET]); mask = n - 1; clear();
}

void TT::clear() {
    for (size_t i = 0; i < (mask + 1) * TT_BUCKET; i++) { entries[i].keyXorData.store(0, std::memory_order_relaxed); entries[i].data.store(0, std::memory_order_relaxed); }
    generation = 0;
}

/**
 * Samples the table for entries written in the current search.
 * @return (int) permille of sampled entries from this generation
 */
int TT::hashfull() const {
    int n = 0;
    for (int i = 0; i < 1000; i++) {
        U64 data = entries[i].data.load(std::memory_order_relaxed);
        n += data && (data >> 59) == generation;
    }
    return n;
}

/**
 * Reads an entry, rejecting torn writes by checking key ^ data.
 * @param key (U64) position hash
 * @param m (Move&) stored move
 * @param score (int&) stored score
 * @param depth (int&) stored depth
 * @param flag (int&) bound type
 * @param eval (int&) stored static eval
 * @return (bool) true on a hit
 */
bool TT::probe(U64 key, Move &m, int &score, int &depth, int &flag, int &eval) const {
    TTEntry *slots = bucket(key);
    int i = 0;
    U64 data = 0;
    for (; i < TT_BUCKET; i++) {
        data = slots[i].data.load(std::memory_order_relaxed);
        if ((slots[i].keyXorData.load(std::memory_order_relaxed) ^ data) == key) break;
    }
    if (i == TT_BUCKET) return false;
    m = data & 0x1FFFF; score = (int16_t)(data >> 17); depth = (int8_t)(data >> 33); flag = (data >> 41) & 3; eval = (int16_t)(data >> 43);
    return true;
}

/**
 * Writes an entry into its bucket: over the same position unless that one is much deeper, else over the shallowest, oldest slot.
 * @param key (U64) position hash
 * @param m (Move) best move, 0 keeps the stored one
 * @param score (int) score adjusted for mate distance
 * @param eval (int) static eval
 * @param depth (int) search depth
 * @param flag (int) bound type
 */
void TT::store(U64 key, Move m, int score, int eval, int depth, int flag) {
    TTEntry *slots = bucket(key), *slot = slots;
    U64 oldData = 0;
    bool same = false;
    int worst = INT32_MAX;
    for (int i = 0; i < TT_BUCKET; i++) {
        U64 data = slots[i].data.load(std::memory_order_relaxed), storedKey = slots[i].keyXorData.load(std::memory_order_relaxed);
        if ((storedKey ^ data) == key) { slot = &slots[i]; oldData = data; same = true; break; }
        int value = !data && !storedKey ? INT32_MIN : (int8_t)(data >> 33) - 8 * (int)((generation - (data >> 59)) & 31);
        if (value < worst) { worst = value; slot = &slots[i]; }
    }
    TTEntry &entry = *slot;
    if (same && flag != TT_EXACT && depth < (int)(int8_t)(oldData >> 33) - 2) return;
    if (same && !m) m = oldData & 0x1FFFF;
    U64 data = (U64)m | ((U64)(uint16_t)(int16_t)score << 17) | ((U64)(uint8_t)(int8_t)depth << 33) | ((U64)flag << 41) |
            ((U64)(uint16_t)(int16_t)eval << 43) | (generation << 59);
    entry.data.store(data, std::memory_order_relaxed); entry.keyXorData.store(key ^ data, std::memory_order_relaxed);
}
