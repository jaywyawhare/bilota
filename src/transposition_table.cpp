#include "transposition_table.h"

TranspositionTable transpositionTable;

/**
 * Reallocates the table, 64-byte aligned so each bucket is one cache line, to the largest power-of-two number of buckets that fits.
 * @param megabytes (size_t) size budget in MiB
 */
void TranspositionTable::resize(size_t megabytes) {
    size_t buckets = 1;
    while (buckets * 2 * BUCKET_SIZE * sizeof(HashEntry) <= megabytes * 1024 * 1024) buckets *= 2;
    size_t count = buckets * BUCKET_SIZE;
    entries.reset(static_cast<HashEntry *>(::operator new[](count * sizeof(HashEntry), BUCKET_ALIGN)));
    std::uninitialized_default_construct_n(entries.get(), count);
    mask = buckets - 1;
    clear();
}

void TranspositionTable::clear() {
    for (size_t i = 0; i < (mask + 1) * BUCKET_SIZE; i++) { entries[i].keyXorData.store(0, std::memory_order_relaxed); entries[i].data.store(0, std::memory_order_relaxed); }
    generation = 0;
}

/**
 * Samples the table for entries written in the current search.
 * @return (int) permille of sampled entries from this generation
 */
int TranspositionTable::hashfull() const {
    int used = 0;
    for (int i = 0; i < 1000; i++) {
        U64 data = entries[i].data.load(std::memory_order_relaxed);
        used += data && (data >> 59) == generation;
    }
    return used;
}

/**
 * Reads an entry, rejecting torn writes by checking key ^ data.
 * @param key (U64) position hash
 * @param move (Move&) stored move
 * @param score (int&) stored score
 * @param depth (int&) stored depth
 * @param flag (int&) bound type
 * @param eval (int&) stored static eval
 * @return (bool) true on a hit
 */
bool TranspositionTable::probe(U64 key, Move &move, int &score, int &depth, int &flag, int &eval) const {
    HashEntry *slots = bucket(key);
    int i = 0;
    U64 data = 0;
    for (; i < BUCKET_SIZE; i++) {
        data = slots[i].data.load(std::memory_order_relaxed);
        if ((slots[i].keyXorData.load(std::memory_order_relaxed) ^ data) == key) break;
    }
    if (i == BUCKET_SIZE) return false;
    move = data & 0x1FFFF; score = (int16_t)(data >> 17); depth = (int8_t)(data >> 33); flag = (data >> 41) & 3; eval = (int16_t)(data >> 43);
    return true;
}

/**
 * Writes an entry into its bucket: over the same position unless that one is much deeper, else over the shallowest, oldest slot.
 * @param key (U64) position hash
 * @param move (Move) best move, 0 keeps the stored one
 * @param score (int) score adjusted for mate distance
 * @param eval (int) static eval
 * @param depth (int) search depth
 * @param flag (int) bound type
 */
void TranspositionTable::store(U64 key, Move move, int score, int eval, int depth, int flag) {
    HashEntry *slots = bucket(key), *slot = slots;
    U64 oldData = 0;
    bool same = false;
    int worst = INT32_MAX;
    for (int i = 0; i < BUCKET_SIZE; i++) {
        U64 data = slots[i].data.load(std::memory_order_relaxed), storedKey = slots[i].keyXorData.load(std::memory_order_relaxed);
        if ((storedKey ^ data) == key) { slot = &slots[i]; oldData = data; same = true; break; }
        int value = !data && !storedKey ? INT32_MIN : (int8_t)(data >> 33) - 8 * (int)((generation - (data >> 59)) & 31);
        if (value < worst) { worst = value; slot = &slots[i]; }
    }
    HashEntry &entry = *slot;
    if (same && flag != BOUND_EXACT && depth < (int)(int8_t)(oldData >> 33) - 2) return;
    if (same && !move) move = oldData & 0x1FFFF;
    U64 data = (U64)move | ((U64)(uint16_t)(int16_t)score << 17) | ((U64)(uint8_t)(int8_t)depth << 33) | ((U64)flag << 41) |
            ((U64)(uint16_t)(int16_t)eval << 43) | (generation << 59);
    entry.data.store(data, std::memory_order_relaxed); entry.keyXorData.store(key ^ data, std::memory_order_relaxed);
}
