#include "eval.h"

static const int KING_ATTACK_W[6] = {0, 2, 2, 3, 5, 0};
const Score PARAMS[NPARAMS] = {
    {82, 94}, {82, 94}, {82, 94}, {82, 94}, {82, 94}, {82, 94}, {82, 94}, {82, 94},
    {47, 107}, {81, 102}, {62, 102}, {59, 104}, {67, 107}, {106, 94}, {120, 96}, {60, 87},
    {56, 98}, {78, 101}, {78, 88}, {72, 95}, {85, 94}, {85, 89}, {115, 93}, {70, 86},
    {55, 107}, {80, 103}, {77, 91}, {94, 87}, {99, 87}, {88, 86}, {92, 97}, {57, 93},
    {68, 126}, {95, 118}, {88, 107}, {103, 99}, {105, 92}, {94, 98}, {99, 111}, {59, 111},
    {76, 188}, {89, 194}, {108, 179}, {113, 161}, {147, 150}, {138, 147}, {107, 176}, {62, 178},
    {180, 272}, {216, 267}, {143, 252}, {177, 228}, {150, 241}, {208, 226}, {116, 259}, {71, 281},
    {82, 94}, {82, 94}, {82, 94}, {82, 94}, {82, 94}, {82, 94}, {82, 94}, {82, 94},
    {232, 252}, {316, 230}, {279, 258}, {304, 266}, {320, 259}, {309, 263}, {318, 231}, {314, 217},
    {308, 239}, {284, 261}, {325, 271}, {334, 276}, {336, 279}, {355, 261}, {323, 258}, {318, 237},
    {314, 258}, {328, 278}, {349, 280}, {347, 296}, {356, 291}, {354, 278}, {362, 261}, {321, 259},
    {324, 263}, {341, 275}, {353, 297}, {350, 306}, {365, 297}, {356, 298}, {358, 285}, {329, 263},
    {328, 264}, {354, 284}, {356, 303}, {390, 303}, {374, 303}, {406, 292}, {355, 289}, {359, 263},
    {290, 257}, {397, 261}, {374, 291}, {402, 290}, {421, 280}, {466, 272}, {410, 262}, {381, 240},
    {264, 256}, {296, 273}, {409, 256}, {373, 279}, {360, 272}, {399, 256}, {344, 257}, {320, 229},
    {170, 223}, {248, 243}, {303, 268}, {288, 253}, {398, 250}, {240, 254}, {322, 218}, {230, 182},
    {332, 274}, {362, 288}, {351, 274}, {344, 292}, {352, 288}, {353, 281}, {326, 292}, {344, 280},
    {369, 283}, {380, 279}, {381, 290}, {365, 296}, {372, 301}, {386, 288}, {398, 282}, {366, 270},
    {365, 285}, {380, 294}, {380, 305}, {380, 307}, {379, 310}, {392, 300}, {383, 290}, {375, 282},
    {359, 291}, {378, 300}, {378, 310}, {391, 316}, {399, 304}, {377, 307}, {375, 294}, {369, 288},
    {361, 294}, {370, 306}, {384, 309}, {415, 306}, {402, 311}, {402, 307}, {372, 300}, {363, 299},
    {349, 299}, {402, 289}, {408, 297}, {405, 296}, {400, 295}, {415, 303}, {402, 297}, {363, 301},
    {339, 289}, {381, 293}, {347, 304}, {352, 285}, {395, 294}, {424, 284}, {383, 293}, {318, 283},
    {336, 283}, {369, 276}, {283, 286}, {328, 289}, {340, 290}, {323, 288}, {372, 280}, {357, 273},
    {458, 503}, {464, 514}, {478, 515}, {494, 511}, {493, 507}, {484, 499}, {440, 516}, {451, 492},
    {433, 506}, {461, 506}, {457, 512}, {468, 514}, {476, 503}, {488, 503}, {471, 501}, {406, 509},
    {432, 508}, {452, 512}, {461, 507}, {460, 511}, {480, 505}, {477, 500}, {472, 504}, {444, 496},
    {441, 515}, {451, 517}, {465, 520}, {476, 516}, {486, 507}, {470, 506}, {483, 504}, {454, 501},
    {453, 516}, {466, 515}, {484, 525}, {503, 513}, {501, 514}, {512, 513}, {469, 511}, {457, 514},
    {472, 519}, {496, 519}, {503, 519}, {513, 517}, {494, 516}, {522, 509}, {538, 507}, {493, 509},
    {504, 523}, {509, 525}, {535, 525}, {539, 523}, {557, 509}, {544, 515}, {503, 520}, {521, 515},
    {509, 525}, {519, 522}, {509, 530}, {528, 527}, {540, 524}, {486, 524}, {508, 520}, {520, 517},
    {1024, 903}, {1007, 908}, {1016, 914}, {1035, 893}, {1010, 931}, {1000, 904}, {994, 916}, {975, 895},
    {990, 914}, {1017, 913}, {1036, 906}, {1027, 920}, {1033, 920}, {1040, 913}, {1022, 900}, {1026, 904},
    {1011, 920}, {1027, 909}, {1014, 951}, {1023, 942}, {1020, 945}, {1027, 953}, {1039, 946}, {1030, 941},
    {1016, 918}, {999, 964}, {1016, 955}, {1015, 983}, {1023, 967}, {1021, 970}, {1028, 975}, {1022, 959},
    {998, 939}, {998, 958}, {1009, 960}, {1009, 981}, {1024, 993}, {1042, 976}, {1023, 993}, {1026, 972},
    {1012, 916}, {1008, 942}, {1032, 945}, {1033, 985}, {1054, 983}, {1081, 971}, {1072, 955}, {1082, 945},
    {1001, 919}, {986, 956}, {1020, 968}, {1026, 977}, {1009, 994}, {1082, 961}, {1053, 966}, {1079, 936},
    {997, 927}, {1025, 958}, {1054, 958}, {1037, 963}, {1084, 963}, {1069, 955}, {1068, 946}, {1070, 956},
    {-15, -53}, {36, -34}, {12, -21}, {-54, -11}, {8, -28}, {-28, -14}, {24, -24}, {14, -43},
    {1, -27}, {7, -11}, {-8, 4}, {-64, 13}, {-43, 14}, {-16, 4}, {9, -5}, {8, -17},
    {-14, -19}, {-14, -3}, {-22, 11}, {-46, 21}, {-44, 23}, {-30, 16}, {-15, 7}, {-27, -9},
    {-49, -18}, {-1, -4}, {-27, 21}, {-39, 24}, {-46, 27}, {-44, 23}, {-33, 9}, {-51, -11},
    {-17, -8}, {-20, 22}, {-12, 24}, {-27, 27}, {-30, 26}, {-25, 33}, {-14, 26}, {-36, 3},
    {-9, 10}, {24, 17}, {2, 23}, {-16, 15}, {-20, 20}, {6, 45}, {22, 44}, {-22, 13},
    {29, -12}, {-1, 17}, {-20, 14}, {-7, 17}, {-8, 17}, {-4, 38}, {-38, 23}, {-29, 11},
    {-65, -74}, {23, -35}, {16, -18}, {-15, -18}, {-56, -11}, {-34, 15}, {2, 4}, {13, -17},
    {0, 0}, {0, 0}, {0, 0}, {0, 0}, {0, 0}, {0, 0}, {0, 0}, {0, 0},
    {0, 0}, {0, 0}, {0, 0}, {0, 0}, {0, 0}, {0, 0}, {0, 0}, {0, 0},
    {0, 0}, {0, 0}, {0, 0}, {0, 0}, {0, 0}, {0, 0}, {0, 0}, {0, 0},
    {0, 0}, {0, 0}, {0, 0}, {0, 0}, {-37, -38}, {-15, -19}, {-8, 5}, {-6, 7},
    {0, 1}, {6, 7}, {11, 5}, {12, 4}, {33, -20}, {-119, 24}, {-115, 28}, {-111, 32},
    {-107, 36}, {-103, 40}, {-99, 44}, {-95, 48}, {-91, 52}, {-87, 56}, {-83, 60}, {-79, 64},
    {-75, 68}, {-71, 72}, {-67, 76}, {-63, 80}, {-59, 84}, {-55, 88}, {-51, 92}, {-47, 96},
    {-35, -42}, {-27, -25}, {-17, -22}, {-10, -12}, {-5, -6}, {-5, 2}, {-4, 12}, {-1, 10},
    {-1, 13}, {5, 3}, {0, 12}, {33, -11}, {16, 22}, {60, -25}, {-97, 46}, {-92, 51},
    {-87, 56}, {-82, 61}, {-77, 66}, {-72, 71}, {-67, 76}, {-62, 81}, {-57, 86}, {-52, 91},
    {-47, 96}, {-42, 101}, {-37, 106}, {-32, 111}, {-18, -25}, {-11, -13}, {-7, -7}, {-5, -8},
    {-6, 0}, {-4, 3}, {-2, 4}, {0, 11}, {2, 11}, {6, 14}, {12, 17}, {12, 22},
    {18, 25}, {12, 25}, {79, -4}, {-167, 40}, {-165, 44}, {-163, 48}, {-161, 52}, {-159, 56},
    {-157, 60}, {-155, 64}, {-153, 68}, {-151, 72}, {-149, 76}, {-147, 80}, {-145, 84}, {-143, 88},
    {4, -113}, {-5, -97}, {-5, -111}, {-10, -61}, {-7, -76}, {-8, -50}, {-10, -39}, {-11, -19},
    {-10, -10}, {-5, -5}, {-7, 3}, {-3, 7}, {0, 7}, {1, 14}, {4, 27}, {0, 28},
    {4, 30}, {7, 32}, {10, 44}, {24, 35}, {12, 50}, {56, 32}, {96, -10}, {151, -35},
    {124, -23}, {179, -59}, {673, -303}, {396, -172}, {0, 0}, {0, 0}, {0, 0}, {0, 0},
    {0, 0}, {0, 0}, {0, 0}, {0, 0}, {0, 0}, {0, 0}, {0, 0}, {0, 0},
    {0, 0}, {0, 0}, {0, 0}, {0, 0}, {0, 0}, {0, 0}, {0, 0}, {0, 0},
    {0, 0}, {0, 0}, {0, 0}, {0, 0}, {0, 0}, {0, 0}, {0, 0}, {0, 0},
    {0, 0}, {0, 0}, {1, 0}, {2, 0}, {4, 0}, {6, 0}, {9, 0}, {12, 0},
    {16, 0}, {20, 0}, {25, 0}, {30, 0}, {36, 0}, {42, 0}, {49, 0}, {56, 0},
    {64, 0}, {72, 0}, {81, 0}, {90, 0}, {100, 0}, {110, 0}, {121, 0}, {132, 0},
    {144, 0}, {156, 0}, {169, 0}, {182, 0}, {196, 0}, {210, 0}, {225, 0}, {240, 0},
    {256, 0}, {272, 0}, {289, 0}, {306, 0}, {324, 0}, {342, 0}, {361, 0}, {380, 0},
    {400, 0}, {420, 0}, {441, 0}, {462, 0}, {484, 0}, {500, 0}, {500, 0}, {500, 0},
    {500, 0}, {500, 0}, {500, 0}, {500, 0}, {500, 0}, {500, 0}, {500, 0}, {500, 0},
    {500, 0}, {500, 0}, {500, 0}, {500, 0}, {500, 0}, {500, 0}, {500, 0}, {500, 0},
    {0, 0}, {0, 0}, {0, 0}, {1, 0}, {2, 0}, {3, 0}, {4, 0}, {6, 0},
    {8, 0}, {10, 0}, {12, 0}, {15, 0}, {18, 0}, {21, 0}, {24, 0}, {28, 0},
    {32, 0}, {36, 0}, {40, 0}, {45, 0}, {50, 0}, {55, 0}, {60, 0}, {66, 0},
    {72, 0}, {78, 0}, {84, 0}, {91, 0}, {98, 0}, {105, 0}, {112, 0}, {120, 0},
    {128, 0}, {136, 0}, {144, 0}, {153, 0}, {162, 0}, {171, 0}, {180, 0}, {190, 0},
    {200, 0}, {210, 0}, {220, 0}, {231, 0}, {242, 0}, {253, 0}, {264, 0}, {276, 0},
    {288, 0}, {300, 0}, {312, 0}, {325, 0}, {338, 0}, {351, 0}, {364, 0}, {378, 0},
    {392, 0}, {406, 0}, {420, 0}, {435, 0}, {450, 0}, {465, 0}, {480, 0}, {496, 0},
    {0, 0}, {19, 1}, {10, -3}, {7, 13}, {12, 32}, {12, 46}, {-127, 66}, {0, 0},
    {0, 0}, {1, 0}, {13, -7}, {-3, 1}, {-12, 21}, {-23, -5}, {-37, -38}, {0, 0},
    {5, -17}, {-19, -8}, {31, -6}, {5, 6}, {25, 56}, {-40, -2}, {-31, 12}, {-12, 8},
    {40, 30}, {56, 0}, {46, 4}, {60, -44}, {23, 14}, {2, -5}, {-2, 8}, {-1858, 220},
    {0, 0}, {-2, -2}, {-2, -3}, {1, -1}, {1, 1}, {0, 0}, {53, -33}, {87, 18},
    {-69, -35}};
int PST_MG[2][6][64], PST_EG[2][6][64];
static U64 FILE_BB[8], ADJ_FILES[8], PASSED[2][64], SHIELD[2][64];

/**
 * Expands the white a1-first PST parameters into per-color tables and builds pawn masks.
 */
void initEval() {
    for (int type = 0; type < 6; type++)
        for (int sq = 0; sq < 64; sq++) {
            Score white = PARAMS[P_PST + type * 64 + sq], black = PARAMS[P_PST + type * 64 + (sq ^ 56)];
            PST_MG[WHITE][type][sq] = white.mg; PST_EG[WHITE][type][sq] = white.eg;
            PST_MG[BLACK][type][sq] = black.mg; PST_EG[BLACK][type][sq] = black.eg;
        }
    for (int f = 0; f < 8; f++) FILE_BB[f] = 0x0101010101010101ULL << f;
    for (int f = 0; f < 8; f++) ADJ_FILES[f] = (f > 0 ? FILE_BB[f - 1] : 0) | (f < 7 ? FILE_BB[f + 1] : 0);
    for (int sq = 0; sq < 64; sq++) {
        int r = sq / 8, f = sq % 8;
        U64 span = FILE_BB[f] | ADJ_FILES[f];
        U64 above = r < 7 ? ~0ULL << (8 * (r + 1)) : 0, below = (1ULL << (8 * r)) - 1;
        PASSED[WHITE][sq] = span & above;
        PASSED[BLACK][sq] = span & below;
        U64 near = (r < 7 ? 0xFFULL << (8 * (r + 1)) : 0) | (r < 6 ? 0xFFULL << (8 * (r + 2)) : 0);
        U64 nearDown = (r > 0 ? 0xFFULL << (8 * (r - 1)) : 0) | (r > 1 ? 0xFFULL << (8 * (r - 2)) : 0);
        SHIELD[WHITE][sq] = span & near;
        SHIELD[BLACK][sq] = span & nearDown;
    }
}

/**
 * Adds n times a parameter to one side's score and, when tracing, to its white-minus-black coefficient.
 * @param score (Score&) side's running score
 * @param coefs (int*) coefficients to accumulate, or nullptr
 * @param idx (int) parameter index
 * @param c (int) side the term belongs to
 * @param n (int) multiplicity
 */
static void addTerm(Score &score, int *coefs, int idx, int c, int n) {
    score.mg += PARAMS[idx].mg * n; score.eg += PARAMS[idx].eg * n;
    if (coefs) coefs[idx] += c == WHITE ? n : -n;
}

/**
 * Endgame scale for the side ahead: 0 when it cannot win, small for drawish material, half for pure opposite-colored bishops.
 * @param pos (const Position&) position
 * @param strong (int) side the endgame score favors
 * @param nonPawn (const int*) non-pawn material of both sides
 * @return (int) scale out of 64
 */
static int endgameScale(const Position &pos, int strong, const int *nonPawn) {
    int weak = strong ^ 1;
    if (!pos.bb[strong][PAWN]) {
        if (nonPawn[strong] < SEE_VALUE[ROOK]) return 0;
        if (nonPawn[strong] == 2 * SEE_VALUE[KNIGHT] && popcnt(pos.bb[strong][KNIGHT]) == 2 && !pos.bb[weak][PAWN]) return 0;
        if (nonPawn[strong] - nonPawn[weak] <= SEE_VALUE[BISHOP]) return 8;
    }
    if (nonPawn[WHITE] == SEE_VALUE[BISHOP] && nonPawn[BLACK] == SEE_VALUE[BISHOP] && pos.bb[WHITE][BISHOP] && pos.bb[BLACK][BISHOP]) {
        if (squareColor(lsb(pos.bb[WHITE][BISHOP])) != squareColor(lsb(pos.bb[BLACK][BISHOP]))) return 32;
    }
    return 64;
}

/**
 * Computes the pawn-only terms of both sides: doubled and isolated scores and the passed pawn sets.
 * @param pos (const Position&) position
 * @param coefs (int*) per-parameter coefficients to accumulate, or nullptr
 * @return (PawnEntry) entry keyed by the pawn hash
 */
static PawnEntry pawnInfo(const Position &pos, int *coefs) {
    PawnEntry entry{pos.pawnKey, {}, {}};
    for (int c = 0; c < 2; c++) {
        U64 pawns = pos.bb[c][PAWN];
        for (int f = 0; f < 8; f++) {
            int n = popcnt(pawns & FILE_BB[f]);
            if (n > 1) addTerm(entry.score[c], coefs, P_DOUBLED, c, n - 1);
            if (n && !(pawns & ADJ_FILES[f])) addTerm(entry.score[c], coefs, P_ISOLATED, c, n);
        }
        for (U64 passers = pawns; passers;) {
            int sq = poplsb(passers);
            if (!(PASSED[c][sq] & pos.bb[c ^ 1][PAWN])) entry.passed[c] |= bit(sq);
        }
    }
    return entry;
}

/**
 * Scores the position from the eval parameters; optionally records each parameter's white-minus-black count.
 * @param pos (const Position&) position
 * @param pawnTable (PawnEntry*) per-thread pawn cache of PAWN_TABLE entries, or nullptr
 * @param coefs (int*) per-parameter coefficients to accumulate, or nullptr
 * @return (int) centipawns from the side to move's view
 */
int evaluate(const Position &pos, PawnEntry *pawnTable, int *coefs) {
    Score sum[2] = {{pos.mg[WHITE], pos.eg[WHITE]}, {pos.mg[BLACK], pos.eg[BLACK]}};
    auto add = [&](int idx, int c, int n = 1) { addTerm(sum[c], coefs, idx, c, n); };
    if (coefs)
        for (int sq = 0; sq < 64; sq++)
            if (pos.board[sq] != EMPTY) coefs[P_PST + pos.board[sq] % 6 * 64 + (pos.board[sq] < 6 ? sq : sq ^ 56)] += pos.board[sq] < 6 ? 1 : -1;
    U64 occupied = pos.all(), whitePawns = pos.bb[WHITE][PAWN], blackPawns = pos.bb[BLACK][PAWN];
    PawnEntry local, *pawnEntry = &local;
    if (pawnTable && !coefs) {
        pawnEntry = &pawnTable[pos.pawnKey & (PAWN_TABLE - 1)];
        if (pawnEntry->key != pos.pawnKey) *pawnEntry = pawnInfo(pos, nullptr);
    } else local = pawnInfo(pos, coefs);
    for (int c = 0; c < 2; c++) { sum[c].mg += pawnEntry->score[c].mg; sum[c].eg += pawnEntry->score[c].eg; }
    U64 pawnAtt[2] = {((whitePawns << 7) & ~FILE_BB[7]) | ((whitePawns << 9) & ~FILE_BB[0]), ((blackPawns >> 9) & ~FILE_BB[7]) | ((blackPawns >> 7) & ~FILE_BB[0])};
    U64 attBy[2][6] = {};
    int nonPawn[2] = {pos.nonPawnMaterial(WHITE), pos.nonPawnMaterial(BLACK)}, kingSquare[2] = {lsb(pos.bb[WHITE][KING]), lsb(pos.bb[BLACK][KING])};
    for (int c = 0; c < 2; c++) {
        int opp = c ^ 1, oppKing = kingSquare[opp];
        U64 zone = KING_ATTACKS[oppKing] | bit(oppKing), safe = ~pos.occ[c] & ~pawnAtt[opp], pawns = pos.bb[c][PAWN];
        int attackers = 0, weight = 0;
        for (int type = KNIGHT; type <= QUEEN; type++) {
            U64 pieces = pos.bb[c][type];
            while (pieces) {
                int sq = poplsb(pieces);
                U64 attacks = pieceAttacks(type, sq, occupied);
                attBy[c][type] |= attacks;
                add(P_MOB + type * 28 + popcnt(attacks & safe), c);
                add(P_TROPISM + type, c, 7 - distance(sq, oppKing));
                if (attacks & zone) { attackers++; weight += KING_ATTACK_W[type] * popcnt(attacks & zone); }
                if (type == ROOK && !(pawns & FILE_BB[sq % 8])) add(pos.bb[opp][PAWN] & FILE_BB[sq % 8] ? P_ROOK_SEMI : P_ROOK_OPEN, c);
            }
        }
        if (attackers >= 2) add((pos.bb[c][QUEEN] ? P_DANGER_Q : P_DANGER_NOQ) + std::min(weight, 63), c);
        if (popcnt(pos.bb[c][BISHOP]) >= 2) add(P_BISHOP_PAIR, c);
        for (U64 passers = pawnEntry->passed[c]; passers;) {
            int sq = poplsb(passers);
            int relativeRank = c == WHITE ? sq / 8 : 7 - sq / 8, front = c == WHITE ? sq + 8 : sq - 8, promo = c == WHITE ? 56 + sq % 8 : sq % 8;
            add((occupied & bit(front) ? P_PASSED_BLOCKED : P_PASSED) + relativeRank, c);
            if (relativeRank >= 2) {
                add(P_PASSER_KING_OWN, c, distance(kingSquare[c], front) * (relativeRank - 1));
                add(P_PASSER_KING_THEIRS, c, distance(oppKing, front) * (relativeRank - 1));
            }
            if (!nonPawn[opp] && 7 - relativeRank - (relativeRank == 1) < distance(oppKing, promo) - (pos.side == opp)) add(P_UNSTOPPABLE, c);
        }
        int king = kingSquare[c], kingFile = king % 8;
        for (int f = std::max(0, kingFile - 1); f <= std::min(7, kingFile + 1); f++) {
            U64 filePawns = pawns & FILE_BB[f];
            if (!filePawns) add(pos.bb[opp][PAWN] & FILE_BB[f] ? P_SHELTER_SEMI : P_SHELTER_OPEN, c);
            else if (!(filePawns & SHIELD[c][king])) add(P_SHELTER_MISSING, c);
        }
    }
    for (int c = 0; c < 2; c++) {
        int opp = c ^ 1;
        U64 targets = pos.occ[opp] & ~pos.bb[opp][PAWN] & ~pos.bb[opp][KING];
        U64 ourAttacks = pawnAtt[c] | KING_ATTACKS[kingSquare[c]], theirAttacks = pawnAtt[opp] | KING_ATTACKS[kingSquare[opp]];
        for (int type = KNIGHT; type <= QUEEN; type++) ourAttacks |= attBy[c][type], theirAttacks |= attBy[opp][type];
        add(P_THREAT_PAWN, c, popcnt(pawnAtt[c] & targets));
        add(P_THREAT_MINOR, c, popcnt((attBy[c][KNIGHT] | attBy[c][BISHOP]) & (pos.bb[opp][ROOK] | pos.bb[opp][QUEEN])));
        add(P_THREAT_ROOK, c, popcnt(attBy[c][ROOK] & pos.bb[opp][QUEEN]));
        add(P_HANGING, c, popcnt(targets & ourAttacks & ~theirAttacks));
        if (pos.occ[opp] == pos.bb[opp][KING] && nonPawn[c] >= SEE_VALUE[ROOK]) {
            int loserKing = kingSquare[opp], winnerKing = kingSquare[c], f = loserKing % 8, r = loserKing / 8;
            add(P_MOPUP_CENTER, c, std::max(3 - f, f - 4) + std::max(3 - r, r - 4));
            add(P_MOPUP_KINGS, c, 14 - std::abs(f - winnerKing % 8) - std::abs(r - winnerKing / 8));
            if (!pos.bb[c][PAWN] && nonPawn[c] == SEE_VALUE[KNIGHT] + SEE_VALUE[BISHOP] && pos.bb[c][BISHOP]) {
                add(P_MOPUP_CORNER, c, 7 - (!squareColor(lsb(pos.bb[c][BISHOP])) ? std::min(distance(loserKing, 0), distance(loserKing, 63)) : std::min(distance(loserKing, 7), distance(loserKing, 56))));
            }
        }
    }
    add(P_TEMPO, pos.side);
    int gamePhase = std::min(pos.phase, 24), us = pos.side, them = us ^ 1;
    int mgScore = sum[us].mg - sum[them].mg, egScore = sum[us].eg - sum[them].eg;
    return (mgScore * gamePhase + egScore * (24 - gamePhase)) / 24 * endgameScale(pos, egScore > 0 ? us : them, nonPawn) / 64;
}
