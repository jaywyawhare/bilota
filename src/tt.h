#pragma once

#include <atomic>
#include <memory>

#include "bitboard.h"

enum { TT_NONE, TT_UPPER, TT_LOWER, TT_EXACT };
struct TTEntry { std::atomic<U64> keyXorData, data; };
constexpr int TT_BUCKET = 4;
struct TT {
    std::unique_ptr<TTEntry[]> entries;
    size_t mask = 0;
    U64 generation = 0;
    void resize(size_t mb);
    void clear();
    void age() { generation = (generation + 1) & 31; }
    TTEntry *bucket(U64 key) const { return &entries[(key & mask) * TT_BUCKET]; }
    int hashfull() const;
    bool probe(U64 key, Move &m, int &score, int &depth, int &flag, int &eval) const;
    void store(U64 key, Move m, int score, int eval, int depth, int flag);
};

extern TT tt;
