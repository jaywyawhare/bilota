#pragma once

#include <atomic>
#include <memory>
#include <new>

#include "board_tables.h"

enum { BOUND_NONE, BOUND_UPPER, BOUND_LOWER, BOUND_EXACT };
struct HashEntry { std::atomic<U64> keyXorData, data; };
constexpr int BUCKET_SIZE = 4;
constexpr std::align_val_t BUCKET_ALIGN{64};
struct AlignedDelete { void operator()(HashEntry *entries) const { ::operator delete[](entries, BUCKET_ALIGN); } };
struct TranspositionTable {
    std::unique_ptr<HashEntry[], AlignedDelete> entries;
    size_t mask = 0;
    U64 generation = 0;
    void resize(size_t megabytes);
    void clear();
    void age() { generation = (generation + 1) & 31; }
    HashEntry *bucket(U64 key) const { return &entries[(key & mask) * BUCKET_SIZE]; }
    void prefetch(U64 key) const { __builtin_prefetch(bucket(key)); }
    int hashfull() const;
    bool probe(U64 key, Move &move, int &score, int &depth, int &flag, int &eval) const;
    void store(U64 key, Move move, int score, int eval, int depth, int flag);
};

extern TranspositionTable transpositionTable;
