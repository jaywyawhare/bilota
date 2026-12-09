#include "bitboard.h"

U64 KNIGHT_ATTACKS[64], KING_ATTACKS[64], PAWN_ATTACKS[2][64];
Magic ROOK_MAGICS[64], BISHOP_MAGICS[64];
static U64 ROOK_TABLE[102400], BISHOP_TABLE[5248];
U64 ZOBRIST_PIECE[12][64], ZOBRIST_SIDE, ZOBRIST_CASTLE[16], ZOBRIST_EP[8];
int CASTLE_MASK[64];

/**
 * Computes slider attacks by walking rays; used only to build the magic tables.
 * @param sq (int) origin square
 * @param occ (U64) occupied squares
 * @param bishop (bool) diagonal rays when true, orthogonal otherwise
 * @return (U64) attacked squares
 */
static U64 slideAttacks(int sq, U64 occ, bool bishop) {
    static const int ROOK_DIRS[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
    static const int BISHOP_DIRS[4][2] = {{1, 1}, {1, -1}, {-1, 1}, {-1, -1}};
    U64 attacks = 0;
    for (auto &dir : bishop ? BISHOP_DIRS : ROOK_DIRS) {
        int r = sq / 8 + dir[0], f = sq % 8 + dir[1];
        while (r >= 0 && r < 8 && f >= 0 && f < 8) {
            attacks |= bit(r * 8 + f);
            if (occ & bit(r * 8 + f)) break;
            r += dir[0]; f += dir[1];
        }
    }
    return attacks;
}

static U64 rng = 0x9E3779B97F4A7C15ULL;
static U64 rand64() { rng ^= rng >> 12; rng ^= rng << 25; rng ^= rng >> 27; return rng * 2685821657736338717ULL; }

/**
 * Finds magic multipliers for every square and fills the shared attack table.
 * @param magics (Magic*) per-square magic entries to fill
 * @param table (U64*) attack table backing all squares
 * @param bishop (bool) bishop magics when true, rook otherwise
 */
static void initMagics(Magic *magics, U64 *table, bool bishop) {
    U64 occs[4096], refs[4096];
    int owner[4096] = {}, attempt = 0;
    for (int sq = 0, offset = 0; sq < 64; sq++) {
        U64 edges = ((0xFFULL | 0xFF00000000000000ULL) & ~(0xFFULL << (sq / 8 * 8))) |
                    ((0x0101010101010101ULL | 0x8080808080808080ULL) & ~(0x0101010101010101ULL << (sq % 8)));
        Magic &m = magics[sq];
        m.mask = slideAttacks(sq, 0, bishop) & ~edges;
        m.shift = 64 - popcnt(m.mask);
        m.attacks = table + offset;
        int n = 0;
        U64 sub = 0;
        do { occs[n] = sub; refs[n++] = slideAttacks(sq, sub, bishop); sub = (sub - m.mask) & m.mask; } while (sub);
        auto fits = [&] {
            attempt++;
            for (int i = 0; i < n; i++) {
                int idx = (int)((occs[i] * m.magic) >> m.shift);
                if (owner[idx] != attempt) { owner[idx] = attempt; m.attacks[idx] = refs[i]; }
                else if (m.attacks[idx] != refs[i]) return false;
            }
            return true;
        };
        do m.magic = rand64() & rand64() & rand64();
        while (popcnt((m.magic * m.mask) >> 56) < 6 || !fits());
        offset += 1 << (64 - m.shift);
    }
}

/**
 * Builds leaper attacks, castling masks, magics and Zobrist keys.
 */
void initTables() {
    for (int sq = 0; sq < 64; sq++) {
        int r = sq / 8, f = sq % 8;
        auto add = [&](U64 &table, int dr, int df) {
            int nr = r + dr, nf = f + df;
            if (nr >= 0 && nr < 8 && nf >= 0 && nf < 8) table |= bit(nr * 8 + nf);
        };
        static const int KNIGHT_STEPS[8][2] = {{1, 2}, {2, 1}, {-1, 2}, {-2, 1}, {1, -2}, {2, -1}, {-1, -2}, {-2, -1}};
        for (auto &dir : KNIGHT_STEPS) add(KNIGHT_ATTACKS[sq], dir[0], dir[1]);
        for (int dr = -1; dr <= 1; dr++)
            for (int df = -1; df <= 1; df++)
                if (dr || df) add(KING_ATTACKS[sq], dr, df);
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
