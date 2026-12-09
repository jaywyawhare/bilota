#include "self_test.h"

#include <cctype>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

#include "evaluation.h"
#include "transposition_table.h"

static const char *TEST_FENS[] = {
    START_FEN,
    "r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1",
    "8/2p5/3p4/KP5r/1R3p1k/8/4P1P1/8 w - - 0 1",
    "r1bq1rk1/pp2bppp/2n1pn2/3p4/2PP4/2N1PN2/PP3PPP/R2QKB1R w KQ - 0 8",
    "r3k2r/Pppp1ppp/1b3nbN/nP6/BBP1P3/q4N2/Pp1P2PP/R2Q1RK1 w kq - 0 1",
    "r4rk1/1pp1qppp/p1np1n2/2b1p1B1/2B1P1b1/P1NP1N2/1PP1QPPP/R4RK1 w - - 0 10",
    "rnbqkbnr/ppp1p1pp/8/3pPp2/8/8/PPPP1PPP/RNBQKBNR w KQkq f6 0 3",
    "8/2b5/8/4k3/8/2B5/3K4/8 w - - 0 1",
    "8/8/8/4k3/8/8/3KB3/7N b - - 0 1",
    "6k1/5ppp/8/8/8/8/1Q3PPP/6K1 b - - 0 1",
};

static int failures = 0;

/**
 * Prints one test result and counts failures.
 * @param name (const std::string&) test name
 * @param passed (bool) whether the test passed
 * @param detail (const std::string&) extra text on failure
 */
static void report(const std::string &name, bool passed, const std::string &detail = "") {
    std::cout << (passed ? "ok   " : "FAIL ") << name << (passed || detail.empty() ? "" : ": " + detail) << '\n';
    failures += !passed;
}

/**
 * Mirrors a FEN top to bottom and swaps the colors, so the side to move faces the same position.
 * @param fen (const std::string&) position
 * @return (std::string) mirrored position
 */
static std::string mirrorFen(const std::string &fen) {
    std::istringstream fields(fen);
    std::string placement, toMove, castling, epText, rest;
    fields >> placement >> toMove >> castling >> epText;
    std::getline(fields, rest);
    std::vector<std::string> ranks;
    std::stringstream rankStream(placement);
    for (std::string rank; std::getline(rankStream, rank, '/');) ranks.insert(ranks.begin(), rank);
    std::string mirrored;
    for (const std::string &rank : ranks) {
        if (!mirrored.empty()) mirrored += '/';
        for (char symbol : rank) mirrored += std::isupper(symbol) ? (char)std::tolower(symbol) : (char)std::toupper(symbol);
    }
    for (char &symbol : castling) symbol = std::isupper(symbol) ? (char)std::tolower(symbol) : (char)std::toupper(symbol);
    if (epText != "-") epText[1] = epText[1] == '3' ? '6' : '3';
    return mirrored + (toMove == "w" ? " b " : " w ") + castling + ' ' + epText + rest;
}

/**
 * Checks that every test position and its mirror evaluate the same for the side to move.
 */
static void testEvalSymmetry() {
    for (const char *fen : TEST_FENS) {
        Position pos, mirrored;
        pos.setFen(fen);
        mirrored.setFen(mirrorFen(fen));
        int score = evaluate(pos), mirroredScore = evaluate(mirrored);
        report(std::string("eval symmetry  ") + fen, score == mirroredScore,
               std::to_string(score) + " vs " + std::to_string(mirroredScore));
    }
}

/**
 * Checks the incremental hash keys, piece-square sums and phase against a full recount.
 * @param pos (const Position&) position to check
 * @return (bool) true when every incremental value matches
 */
static bool matchesRecount(const Position &pos) {
    U64 key = 0, pawnKey = 0, nonPawnKey[2] = {}, pieceKey[2] = {};
    int pstMg[2] = {}, pstEg[2] = {}, phase = 0;
    for (int sq = 0; sq < 64; sq++) {
        int piece = pos.board[sq];
        if (piece == EMPTY) continue;
        int color = piece / 6, type = piece % 6;
        key ^= ZOBRIST_PIECE[piece][sq];
        if (type == PAWN) pawnKey ^= ZOBRIST_PIECE[piece][sq];
        else nonPawnKey[color] ^= ZOBRIST_PIECE[piece][sq];
        if (type != PAWN) pieceKey[type >= ROOK && type != KING] ^= ZOBRIST_PIECE[piece][sq];
        if (type == KING) pieceKey[1] ^= ZOBRIST_PIECE[piece][sq];
        pstMg[color] += PST_MG[color][type][sq];
        pstEg[color] += PST_EG[color][type][sq];
        phase += PHASE_WEIGHT[type];
    }
    key ^= ZOBRIST_CASTLE[pos.castleRights];
    if (pos.epSquare >= 0) key ^= ZOBRIST_EP[pos.epSquare & 7];
    if (pos.side) key ^= ZOBRIST_SIDE;
    return key == pos.key && pawnKey == pos.pawnKey && nonPawnKey[WHITE] == pos.nonPawnKey[WHITE] && nonPawnKey[BLACK] == pos.nonPawnKey[BLACK] && pieceKey[0] == pos.pieceKey[0] && pieceKey[1] == pos.pieceKey[1] && phase == pos.phase && pstMg[WHITE] == pos.pstMg[WHITE] &&
           pstMg[BLACK] == pos.pstMg[BLACK] && pstEg[WHITE] == pos.pstEg[WHITE] && pstEg[BLACK] == pos.pstEg[BLACK];
}

/**
 * Plays pseudo-random legal games from every test position and checks the incremental state after each move.
 */
static void testIncrementalState() {
    U64 seed = 12345;
    int checked = 0;
    bool passed = true;
    std::string where;
    for (const char *fen : TEST_FENS) {
        Position pos;
        pos.setFen(fen);
        for (int ply = 0; ply < 200 && passed; ply++) {
            MoveList moves = legalMoves(pos);
            if (!moves.size) break;
            seed = seed * 6364136223846793005ULL + 1442695040888963407ULL;
            Move move = moves.list[(seed >> 33) % moves.size];
            pos.make(move);
            checked++;
            if (!matchesRecount(pos)) { passed = false; where = std::string(fen) + " after " + moveToUci(move); }
        }
    }
    report("incremental hash, piece-square sums and phase over " + std::to_string(checked) + " moves", passed, where);
}

/**
 * Finds a legal move by its UCI text.
 * @param pos (const Position&) position
 * @param text (const std::string&) move such as "e2e4"
 * @return (Move) the move, 0 when not legal
 */
static Move findMove(const Position &pos, const std::string &text) {
    MoveList moves = legalMoves(pos);
    for (int i = 0; i < moves.size; i++)
        if (moveToUci(moves.list[i]) == text) return moves.list[i];
    return 0;
}

/**
 * Checks static exchange evaluation on hand-worked exchanges: the move gains exactly the expected value.
 */
static void testSee() {
    struct Case { const char *fen, *move; int value; };
    static const Case CASES[] = {
        {"4k3/8/8/3p4/8/8/8/3RK3 w - - 0 1", "d1d5", 100},
        {"4k3/8/2p5/3n4/4P3/8/8/4K3 w - - 0 1", "e4d5", 220},
        {"4k3/8/2p5/3p4/8/8/8/3QK3 w - - 0 1", "d1d5", -800},
        {"4k3/8/2p5/3p4/8/8/3R4/3QK3 w - - 0 1", "d2d5", -300},
        {"4k3/8/8/3r4/8/8/8/3QK3 w - - 0 1", "d1d5", 500},
    };
    for (const Case &test : CASES) {
        Position pos;
        pos.setFen(test.fen);
        Move move = findMove(pos, test.move);
        bool passed = move && pos.see(move, test.value) && !pos.see(move, test.value + 1);
        report(std::string("see ") + test.move + " = " + std::to_string(test.value) + "  " + test.fen, passed);
    }
}

/**
 * Checks that the transposition table returns what was stored, including negative scores and depths.
 */
static void testTranspositionTable() {
    TranspositionTable table;
    table.resize(1);
    struct Entry { U64 key; Move move; int score, eval, depth, flag; };
    static const Entry ENTRIES[] = {
        {0x123456789ABCDEF0ULL, encodeMove(12, 28), 37, -15, 9, BOUND_EXACT},
        {0x0FEDCBA987654321ULL, encodeMove(52, 60, QUEEN), -31500, 31000, 1, BOUND_LOWER},
        {0x1111222233334444ULL, encodeMove(4, 6, 0, FLAG_CASTLE), 0, -INF + 1, -1, BOUND_UPPER},
    };
    bool passed = true;
    for (const Entry &entry : ENTRIES) {
        table.store(entry.key, entry.move, entry.score, entry.eval, entry.depth, entry.flag);
        Move move = 0;
        int score = 0, depth = 0, flag = 0, eval = 0;
        passed &= table.probe(entry.key, move, score, depth, flag, eval) && move == entry.move && score == entry.score &&
                  eval == entry.eval && depth == entry.depth && flag == entry.flag;
    }
    Move move = 0;
    int score = 0, depth = 0, flag = 0, eval = 0;
    passed &= !table.probe(0x5555666677778888ULL, move, score, depth, flag, eval);
    report("transposition table store and probe round trip", passed);
}

/**
 * Runs every self-test and prints one line per check.
 * @return (int) number of failed checks
 */
int runSelfTests() {
    testEvalSymmetry();
    testIncrementalState();
    testSee();
    testTranspositionTable();
    return failures;
}
