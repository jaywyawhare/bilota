#pragma once

#include <string>
#include <vector>

#include "board_tables.h"
#include "nnue.h"

inline constexpr int PHASE_WEIGHT[6] = {0, 1, 1, 2, 4, 0};
inline constexpr int SEE_VALUE[6] = {100, 320, 330, 500, 900, 20000};
inline constexpr const char *START_FEN = "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1";
extern int PST_MG[2][6][64], PST_EG[2][6][64];

struct MoveList { Move list[256]; int score[256]; int size = 0; void add(Move move) { list[size++] = move; } };

struct Position {
    U64 pieceBB[2][6], colorBB[2];
    uint8_t board[64];
    int side, epSquare, castleRights, halfmoves;
    U64 key, pawnKey, nonPawnKey[2], pieceKey[2];
    int pstMg[2], pstEg[2], phase;
    alignas(64) int16_t accumulator[2][NNUE_HIDDEN];
    uint16_t added[4], removed[4];
    int addCount, removeCount;
    void applyFeatures() { nnueApply(accumulator, added, addCount, removed, removeCount); addCount = removeCount = 0; }
    U64 allPieces() const { return colorBB[0] | colorBB[1]; }
    int nonPawnMaterial(int color) const;
    void addPiece(int sq, int piece);
    void removePiece(int sq);
    void movePiece(int from, int to) { int piece = board[from]; removePiece(from); addPiece(to, piece); }
    bool attacked(int sq, int byColor) const;
    U64 attackersTo(int sq, U64 occupied) const;
    bool see(Move move, int threshold) const;
    bool inCheck() const { return attacked(lsb(pieceBB[side][KING]), side ^ 1); }
    int captured(Move move) const { return moveFlag(move) == FLAG_EN_PASSANT ? PAWN : board[moveTo(move)] == EMPTY ? -1 : board[moveTo(move)] % 6; }
    void setFen(const std::string &fen);
    bool make(Move move);
    void makeNullMove();
    void generate(MoveList &moves, bool capturesOnly) const;
};

struct Game {
    Position pos;
    std::vector<U64> history;
    void set(const std::string &fen) { pos.setFen(fen); history = {pos.key}; }
};

std::string moveToUci(Move move);
MoveList legalMoves(const Position &pos);
U64 perft(const Position &pos, int depth);
