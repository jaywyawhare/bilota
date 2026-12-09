#pragma once

#include <string>
#include <vector>

#include "bitboard.h"

inline constexpr int PHASE_WEIGHT[6] = {0, 1, 1, 2, 4, 0};
inline constexpr int SEE_VALUE[6] = {100, 320, 330, 500, 900, 20000};
inline constexpr const char *START_FEN = "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1";
extern int PST_MG[2][6][64], PST_EG[2][6][64];

struct MoveList { Move move[256]; int score[256]; int size = 0; void add(Move m) { move[size++] = m; } };

struct Position {
    U64 bb[2][6], occ[2];
    uint8_t board[64];
    int side, epSquare, castle, halfmoves;
    U64 key, pawnKey;
    int mg[2], eg[2], phase;
    U64 all() const { return occ[0] | occ[1]; }
    int nonPawnMaterial(int c) const;
    void addPiece(int sq, int piece);
    void removePiece(int sq);
    void movePiece(int from, int to) { int piece = board[from]; removePiece(from); addPiece(to, piece); }
    bool attacked(int sq, int by) const;
    U64 attackersTo(int sq, U64 occupied) const;
    bool see(Move m, int threshold) const;
    bool inCheck() const { return attacked(lsb(bb[side][KING]), side ^ 1); }
    int captured(Move m) const { return moveFlag(m) == F_EP ? PAWN : board[moveTo(m)] == EMPTY ? -1 : board[moveTo(m)] % 6; }
    void setFen(const std::string &fen);
    bool make(Move m);
    void makeNull();
    void generate(MoveList &moves, bool capsOnly) const;
};

struct Game {
    Position pos;
    std::vector<U64> history;
    void set(const std::string &fen) { pos.setFen(fen); history = {pos.key}; }
};

std::string moveStr(Move m);
MoveList legalMoves(const Position &pos);
U64 perft(const Position &pos, int depth);
