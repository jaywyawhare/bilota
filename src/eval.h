#pragma once

#include "position.h"

struct Score { int mg, eg; };
enum {
    P_PST = 0, P_MOB = P_PST + 6 * 64, P_DANGER_Q = P_MOB + 6 * 28, P_DANGER_NOQ = P_DANGER_Q + 64,
    P_PASSED = P_DANGER_NOQ + 64, P_PASSED_BLOCKED = P_PASSED + 8, P_DOUBLED = P_PASSED_BLOCKED + 8, P_ISOLATED,
    P_ROOK_OPEN, P_ROOK_SEMI, P_BISHOP_PAIR, P_SHELTER_OPEN, P_SHELTER_SEMI, P_SHELTER_MISSING, P_TEMPO,
    P_THREAT_PAWN, P_THREAT_MINOR, P_THREAT_ROOK, P_HANGING, P_PASSER_KING_OWN, P_PASSER_KING_THEIRS, P_UNSTOPPABLE,
    P_TROPISM, P_MOPUP_CENTER = P_TROPISM + 6, P_MOPUP_KINGS, P_MOPUP_CORNER, NPARAMS
};
extern const Score PARAMS[NPARAMS];

struct PawnEntry { U64 key; Score score[2]; U64 passed[2]; };
constexpr int PAWN_TABLE = 1 << 14;
void initEval();
int evaluate(const Position &pos, PawnEntry *pawnTable = nullptr, int *coefs = nullptr);
