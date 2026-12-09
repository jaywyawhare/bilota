#pragma once

#include "position.h"

struct Score { int mg, eg; };
enum {
    P_PST = 0, P_MOBILITY = P_PST + 6 * 64, P_DANGER_QUEEN = P_MOBILITY + 6 * 28, P_DANGER_NO_QUEEN = P_DANGER_QUEEN + 64,
    P_PASSED = P_DANGER_NO_QUEEN + 64, P_PASSED_BLOCKED = P_PASSED + 8, P_DOUBLED = P_PASSED_BLOCKED + 8, P_ISOLATED,
    P_ROOK_OPEN, P_ROOK_SEMI, P_BISHOP_PAIR, P_SHELTER_OPEN, P_SHELTER_SEMI, P_SHELTER_MISSING, P_TEMPO,
    P_THREAT_PAWN, P_THREAT_MINOR, P_THREAT_ROOK, P_HANGING, P_PASSER_KING_OWN, P_PASSER_KING_THEIRS, P_UNSTOPPABLE,
    P_TROPISM, P_MOPUP_CENTER = P_TROPISM + 6, P_MOPUP_KINGS, P_MOPUP_CORNER, PARAM_COUNT
};
extern const Score PARAMS[PARAM_COUNT];

struct PawnEntry { U64 key; Score score[2]; U64 passed[2]; };
constexpr int PAWN_TABLE_SIZE = 1 << 14;
void initEval();
int evaluate(const Position &pos, PawnEntry *pawnTable = nullptr, int *coefs = nullptr);
