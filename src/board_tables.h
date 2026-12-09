#pragma once

#include <algorithm>
#include <cstdint>
#include <cstdlib>

using U64 = uint64_t;
using Move = uint32_t;

enum { WHITE, BLACK };
enum { PAWN, KNIGHT, BISHOP, ROOK, QUEEN, KING };
enum { FLAG_NONE, FLAG_EN_PASSANT, FLAG_CASTLE, FLAG_DOUBLE_PUSH };
constexpr int EMPTY = 12, MAX_PLY = 128, MATE = 32000, MATE_BOUND = 31000, INF = 32001;

inline int lsb(U64 bits) { return __builtin_ctzll(bits); }
inline int popCount(U64 bits) { return __builtin_popcountll(bits); }
inline int popLowest(U64 &bits) { int sq = lsb(bits); bits &= bits - 1; return sq; }
inline U64 squareBit(int sq) { return 1ULL << sq; }

inline Move encodeMove(int from, int to, int promo = 0, int flag = 0) { return from | (to << 6) | (promo << 12) | (flag << 15); }
inline int moveFrom(Move move) { return move & 63; }
inline int moveTo(Move move) { return (move >> 6) & 63; }
inline int movePromo(Move move) { return (move >> 12) & 7; }
inline int moveFlag(Move move) { return (move >> 15) & 3; }

extern U64 KNIGHT_ATTACKS[64], KING_ATTACKS[64], PAWN_ATTACKS[2][64];

struct Magic { U64 mask, magic; U64 *attacks; int shift; };
extern Magic ROOK_MAGICS[64], BISHOP_MAGICS[64];

inline U64 rookAttacks(int sq, U64 occupied) { const Magic &entry = ROOK_MAGICS[sq]; return entry.attacks[((occupied & entry.mask) * entry.magic) >> entry.shift]; }
inline U64 bishopAttacks(int sq, U64 occupied) { const Magic &entry = BISHOP_MAGICS[sq]; return entry.attacks[((occupied & entry.mask) * entry.magic) >> entry.shift]; }
inline U64 pieceAttacks(int type, int sq, U64 occupied) {
    return type == KNIGHT ? KNIGHT_ATTACKS[sq] : type == BISHOP ? bishopAttacks(sq, occupied) : type == ROOK ? rookAttacks(sq, occupied)
           : type == QUEEN ? bishopAttacks(sq, occupied) | rookAttacks(sq, occupied) : KING_ATTACKS[sq];
}

extern U64 ZOBRIST_PIECE[12][64], ZOBRIST_SIDE, ZOBRIST_CASTLE[16], ZOBRIST_EP[8];
extern int CASTLE_MASK[64];

/**
 * Chebyshev distance between two squares, the number of king moves.
 * @param from (int) first square
 * @param to (int) second square
 * @return (int) distance, 0 to 7
 */
/**
 * Squares attacked by a set of pawns of one colour.
 * @param color (int) colour of the pawns
 * @param pawns (U64) pawn bitboard
 * @return (U64) attacked squares
 */
inline U64 pawnAttackSet(int color, U64 pawns) {
    constexpr U64 FILE_A = 0x0101010101010101ULL, FILE_H = FILE_A << 7;
    return color == WHITE ? ((pawns << 7) & ~FILE_H) | ((pawns << 9) & ~FILE_A) : ((pawns >> 9) & ~FILE_H) | ((pawns >> 7) & ~FILE_A);
}
inline int distance(int from, int to) { return std::max(std::abs(from / 8 - to / 8), std::abs(from % 8 - to % 8)); }
inline int squareColor(int sq) { return (sq / 8 + sq % 8) % 2; }

void initTables();
