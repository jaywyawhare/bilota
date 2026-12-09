#include "board_tables.h"

U64 KNIGHT_ATTACKS[64], KING_ATTACKS[64], PAWN_ATTACKS[2][64];
Magic ROOK_MAGICS[64], BISHOP_MAGICS[64];
static U64 ROOK_TABLE[102400], BISHOP_TABLE[5248];
U64 ZOBRIST_PIECE[12][64], ZOBRIST_SIDE, ZOBRIST_CASTLE[16], ZOBRIST_EP[8];
int CASTLE_MASK[64];

/**
 * Computes slider attacks by walking rays; used only to build the magic tables.
 * @param sq (int) origin square
 * @param occupied (U64) occupied squares
 * @param bishop (bool) diagonal rays when true, orthogonal otherwise
 * @return (U64) attacked squares
 */
static U64 slideAttacks(int sq, U64 occupied, bool bishop) {
    static const int ROOK_DIRS[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
    static const int BISHOP_DIRS[4][2] = {{1, 1}, {1, -1}, {-1, 1}, {-1, -1}};
    U64 attacks = 0;
    for (auto &step : bishop ? BISHOP_DIRS : ROOK_DIRS) {
        int rank = sq / 8 + step[0], file = sq % 8 + step[1];
        while (rank >= 0 && rank < 8 && file >= 0 && file < 8) {
            attacks |= squareBit(rank * 8 + file);
            if (occupied & squareBit(rank * 8 + file)) break;
            rank += step[0]; file += step[1];
        }
    }
    return attacks;
}

static U64 rngState = 0x9E3779B97F4A7C15ULL;
static U64 rand64() { rngState ^= rngState >> 12; rngState ^= rngState << 25; rngState ^= rngState >> 27; return rngState * 2685821657736338717ULL; }

/**
 * Finds magic multipliers for every square and fills the shared attack table.
 * @param magics (Magic*) per-square magic entries to fill
 * @param table (U64*) attack table backing all squares
 * @param bishop (bool) bishop magics when true, rook otherwise
 */
static void initMagics(Magic *magics, U64 *table, bool bishop) {
    U64 occupancies[4096], attackSets[4096];
    int owner[4096] = {}, attempt = 0;
    for (int sq = 0, offset = 0; sq < 64; sq++) {
        U64 edges = ((0xFFULL | 0xFF00000000000000ULL) & ~(0xFFULL << (sq / 8 * 8))) |
                    ((0x0101010101010101ULL | 0x8080808080808080ULL) & ~(0x0101010101010101ULL << (sq % 8)));
        Magic &entry = magics[sq];
        entry.mask = slideAttacks(sq, 0, bishop) & ~edges;
        entry.shift = 64 - popCount(entry.mask);
        entry.attacks = table + offset;
        int count = 0;
        U64 subset = 0;
        do { occupancies[count] = subset; attackSets[count++] = slideAttacks(sq, subset, bishop); subset = (subset - entry.mask) & entry.mask; } while (subset);
        auto fits = [&] {
            attempt++;
            for (int i = 0; i < count; i++) {
                int index = (int)((occupancies[i] * entry.magic) >> entry.shift);
                if (owner[index] != attempt) { owner[index] = attempt; entry.attacks[index] = attackSets[i]; }
                else if (entry.attacks[index] != attackSets[i]) return false;
            }
            return true;
        };
        do entry.magic = rand64() & rand64() & rand64();
        while (popCount((entry.magic * entry.mask) >> 56) < 6 || !fits());
        offset += 1 << (64 - entry.shift);
    }
}

/**
 * Builds leaper attacks, castling masks, magics and Zobrist keys.
 */
void initTables() {
    for (int sq = 0; sq < 64; sq++) {
        int rank = sq / 8, file = sq % 8;
        auto add = [&](U64 &table, int rankStep, int fileStep) {
            int toRank = rank + rankStep, toFile = file + fileStep;
            if (toRank >= 0 && toRank < 8 && toFile >= 0 && toFile < 8) table |= squareBit(toRank * 8 + toFile);
        };
        static const int KNIGHT_STEPS[8][2] = {{1, 2}, {2, 1}, {-1, 2}, {-2, 1}, {1, -2}, {2, -1}, {-1, -2}, {-2, -1}};
        for (auto &step : KNIGHT_STEPS) add(KNIGHT_ATTACKS[sq], step[0], step[1]);
        for (int rankStep = -1; rankStep <= 1; rankStep++)
            for (int fileStep = -1; fileStep <= 1; fileStep++)
                if (rankStep || fileStep) add(KING_ATTACKS[sq], rankStep, fileStep);
        add(PAWN_ATTACKS[WHITE][sq], 1, -1); add(PAWN_ATTACKS[WHITE][sq], 1, 1);
        add(PAWN_ATTACKS[BLACK][sq], -1, -1); add(PAWN_ATTACKS[BLACK][sq], -1, 1);
        CASTLE_MASK[sq] = 15;
    }
    CASTLE_MASK[0] = 13; CASTLE_MASK[4] = 12; CASTLE_MASK[7] = 14; CASTLE_MASK[56] = 7; CASTLE_MASK[60] = 3; CASTLE_MASK[63] = 11;
    initMagics(ROOK_MAGICS, ROOK_TABLE, false);
    initMagics(BISHOP_MAGICS, BISHOP_TABLE, true);
    for (auto &row : ZOBRIST_PIECE) for (auto &key : row) key = rand64();
    for (auto &key : ZOBRIST_CASTLE) key = rand64();
    for (auto &key : ZOBRIST_EP) key = rand64();
    ZOBRIST_SIDE = rand64();
}
