#pragma once

#include <algorithm>
#include <cstdint>
#include <cstdlib>

using U64 = uint64_t;
using Move = uint32_t;

enum { WHITE, BLACK };
enum { PAWN, KNIGHT, BISHOP, ROOK, QUEEN, KING };
enum { F_NONE, F_EP, F_CASTLE, F_DOUBLE };
constexpr int EMPTY = 12, MAXPLY = 128, MATE = 32000, MATE_BOUND = 31000, INF = 32001;

inline int lsb(U64 b) { return __builtin_ctzll(b); }
inline int popcnt(U64 b) { return __builtin_popcountll(b); }
inline int poplsb(U64 &b) { int sq = lsb(b); b &= b - 1; return sq; }
inline U64 bit(int sq) { return 1ULL << sq; }

inline Move encodeMove(int from, int to, int promo = 0, int flag = 0) { return from | (to << 6) | (promo << 12) | (flag << 15); }
inline int moveFrom(Move m) { return m & 63; }
inline int moveTo(Move m) { return (m >> 6) & 63; }
inline int movePromo(Move m) { return (m >> 12) & 7; }
inline int moveFlag(Move m) { return (m >> 15) & 3; }

extern U64 KNIGHT_ATTACKS[64], KING_ATTACKS[64], PAWN_ATTACKS[2][64];

struct Magic { U64 mask, magic; U64 *attacks; int shift; };
extern Magic ROOK_MAGICS[64], BISHOP_MAGICS[64];

inline U64 rookAttacks(int sq, U64 occ) { const Magic &m = ROOK_MAGICS[sq]; return m.attacks[((occ & m.mask) * m.magic) >> m.shift]; }
inline U64 bishopAttacks(int sq, U64 occ) { const Magic &m = BISHOP_MAGICS[sq]; return m.attacks[((occ & m.mask) * m.magic) >> m.shift]; }
inline U64 pieceAttacks(int type, int sq, U64 occ) {
    return type == KNIGHT ? KNIGHT_ATTACKS[sq] : type == BISHOP ? bishopAttacks(sq, occ) : type == ROOK ? rookAttacks(sq, occ)
           : type == QUEEN ? bishopAttacks(sq, occ) | rookAttacks(sq, occ) : KING_ATTACKS[sq];
}

extern U64 ZOBRIST_PIECE[12][64], ZOBRIST_SIDE, ZOBRIST_CASTLE[16], ZOBRIST_EP[8];
extern int CASTLE_MASK[64];

/**
 * Chebyshev distance between two squares, the number of king moves.
 * @param a (int) first square
 * @param b (int) second square
 * @return (int) distance, 0 to 7
 */
inline int distance(int a, int b) { return std::max(std::abs(a / 8 - b / 8), std::abs(a % 8 - b % 8)); }
inline int squareColor(int sq) { return (sq / 8 + sq % 8) % 2; }

void initTables();
