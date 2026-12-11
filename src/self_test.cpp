#include "self_test.h"

#include <algorithm>
#include <cctype>
#include <cstring>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

#include "evaluation.h"
#include "search.h"
#include "syzygy.h"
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
 * Checks the incremental hash keys, piece-square sums, phase and NNUE accumulators against a full recount.
 * @param pos (const Position&) position to check
 * @return (bool) true when every incremental value matches
 */
static bool matchesRecount(const Position &pos) {
    U64 key = 0, pawnKey = 0, nonPawnKey[2] = {}, pieceKey[2] = {};
    int pstMg[2] = {}, pstEg[2] = {}, phase = 0;
    Position fresh = pos;
    nnueReset(fresh.accumulator);
    fresh.addCount = fresh.removeCount = 0;
    for (int sq = 0; sq < 64; sq++) {
        int piece = pos.board[sq];
        if (piece == EMPTY) continue;
        fresh.added[fresh.addCount++] = piece * 64 + sq;
        if (fresh.addCount == 4) fresh.applyFeatures();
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
    fresh.applyFeatures();
    return !memcmp(fresh.accumulator, pos.accumulator, sizeof(pos.accumulator)) && key == pos.key && pawnKey == pos.pawnKey && nonPawnKey[WHITE] == pos.nonPawnKey[WHITE] && nonPawnKey[BLACK] == pos.nonPawnKey[BLACK] && pieceKey[0] == pos.pieceKey[0] && pieceKey[1] == pos.pieceKey[1] && phase == pos.phase && pstMg[WHITE] == pos.pstMg[WHITE] &&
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
    report("incremental hash, piece-square sums, phase and accumulators over " + std::to_string(checked) + " moves", passed, where);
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

static U64 tablebaseSeed = 2024;

/**
 * Next value of the tablebase tests' pseudo-random sequence.
 * @param bound (int) exclusive upper bound
 * @return (int) value in [0, bound)
 */
static int nextRandom(int bound) {
    tablebaseSeed = tablebaseSeed * 6364136223846793005ULL + 1442695040888963407ULL;
    return (int)((tablebaseSeed >> 33) % bound);
}

static int signOf(int value) { return (value > 0) - (value < 0); }
static bool hasNoMoves(const Position &pos) { return !legalMoves(pos).size; }

/**
 * Places the material of a table name such as KRPvKR on pseudo-random squares, colors and side to move picked at random.
 * @param name (const std::string&) table name
 * @param pos (Position&) receives a legal position
 */
static void randomPosition(const std::string &name, Position &pos) {
    for (;;) {
        std::string board(64, '.');
        bool swapColors = nextRandom(2), placed = true, black = false;
        for (char letter : name) {
            if (letter == 'v') { black = true; continue; }
            int sq = nextRandom(64);
            if (board[sq] != '.' || (letter == 'P' && (sq < 8 || sq >= 56))) { placed = false; break; }
            board[sq] = black != swapColors ? (char)std::tolower(letter) : letter;
        }
        if (!placed) continue;
        std::string fen;
        for (int rank = 7; rank >= 0; rank--) {
            for (int file = 0, empty = 0; file < 8; file++) {
                char symbol = board[rank * 8 + file];
                if (symbol == '.') empty++;
                else { if (empty) fen += char('0' + empty); empty = 0; fen += symbol; }
                if (file == 7 && empty) fen += char('0' + empty);
            }
            if (rank) fen += '/';
        }
        pos.setFen(fen + (nextRandom(2) ? " b - - 0 1" : " w - - 0 1"));
        if (!pos.attacked(lsb(pos.pieceBB[pos.side ^ 1][KING]), pos.side)) return;
    }
}

/**
 * Checks probed WDL and DTZ of known positions the loaded tables cover, including en passant and fifty-move spoiled results.
 */
static void testTablebasePositions() {
    struct Case { const char *fen; int wdl; };
    static const Case CASES[] = {
        {"4k3/8/8/8/8/8/8/4K2Q w - - 0 1", TB_WIN}, {"4k3/8/8/8/8/8/8/4K2Q b - - 0 1", TB_LOSS},
        {"8/8/3k4/8/8/3K4/r7/7R w - - 0 1", TB_DRAW}, {"8/8/3k4/8/8/3K4/r7/7R b - - 0 1", TB_DRAW},
        {"8/8/8/4k3/8/8/8/KBN5 w - - 0 1", TB_WIN}, {"8/8/8/4k3/8/8/8/KBN5 b - - 0 1", TB_LOSS},
        {"4k3/8/4K3/4P3/8/8/8/8 w - - 0 1", TB_WIN}, {"4k3/8/4K3/4P3/8/8/8/8 b - - 0 1", TB_LOSS},
        {"8/8/8/3k4/3P4/3K4/8/8 w - - 0 1", TB_DRAW}, {"k7/8/K7/P7/8/8/8/8 w - - 0 1", TB_DRAW},
        {"1K6/1P1k4/8/8/8/8/r7/2R5 w - - 0 1", TB_WIN},
        {"8/8/6K1/k1Pp4/8/8/8/8 w - d6 0 1", TB_WIN}, {"8/8/6K1/k1Pp4/8/8/8/8 w - - 0 1", TB_LOSS},
        {"8/3N1k1N/8/7p/8/8/8/7K w - - 0 1", TB_CURSED_WIN}, {"8/8/3pN3/3k1K2/8/8/N7/8 b - - 0 1", TB_BLESSED_LOSS},
    };
    for (const Case &test : CASES) {
        Position pos;
        pos.setFen(test.fen);
        if (popCount(pos.allPieces()) > tablebasePieces) continue;
        int wdl = 99, dtz = 0;
        bool passed = probeWdl(pos, wdl) && wdl == test.wdl && probeDtz(pos, dtz) && signOf(dtz) == signOf(wdl) &&
                      (std::abs(dtz) > 100) == (std::abs(wdl) == 1);
        report(std::string("tablebase ") + test.fen + " wdl " + std::to_string(test.wdl), passed, "wdl " + std::to_string(wdl) + " dtz " + std::to_string(dtz));
    }
}

/**
 * Checks probed results against one ply of play over pseudo-random positions: the game result equals the best child result, the
 * fifty-move result follows from child DTZ, and DTZ equals the best child DTZ plus one ply, all children probed in their own tables.
 * @param samples (int) positions to check
 * @param names (const std::vector<std::string>&) tables to draw material from
 */
static void testTablebaseConsistency(int samples, const std::vector<std::string> &names) {
    int resultFailures = 0, dtzFailures = 0, counts[5] = {};
    std::string firstFailure;
    for (int sample = 0; sample < samples && !names.empty(); sample++) {
        Position pos;
        randomPosition(names[nextRandom((int)names.size())], pos);
        int wdl, dtz;
        if (!probeWdl(pos, wdl) || !probeDtz(pos, dtz)) { resultFailures++; continue; }
        counts[wdl + 2]++;
        MoveList moves = legalMoves(pos);
        int gameBest = moves.size ? -2 : pos.inCheck() ? -1 : 0, ruleBest = moves.size ? -3 : pos.inCheck() ? TB_LOSS : TB_DRAW, dtzBest = 0xFFFF;
        for (int i = 0; i < moves.size; i++) {
            Position child = pos;
            child.make(moves.list[i]);
            int childWdl = TB_LOSS, childDtz = -1;
            bool mated = hasNoMoves(child) && child.inCheck();
            if (!mated && (!probeWdl(child, childWdl) || !probeDtz(child, childDtz))) { resultFailures++; break; }
            bool zeroing = child.halfmoves == 0;
            int dtzAfter = zeroing ? (childWdl > 0 ? -1 - 100 * (childWdl == 1) : childWdl < 0 ? 1 + 100 * (childWdl == -1) : 0) : mated ? 1 : -childDtz + signOf(-childDtz);
            int fiftyMove = zeroing ? -childWdl : dtzAfter > 0 ? (dtzAfter <= 100 ? TB_WIN : TB_CURSED_WIN) : dtzAfter < 0 ? (-dtzAfter <= 100 ? TB_LOSS : TB_BLESSED_LOSS) : TB_DRAW;
            gameBest = std::max(gameBest, -signOf(childWdl));
            ruleBest = std::max(ruleBest, fiftyMove);
            if (dtzAfter < dtzBest && signOf(dtzAfter) == signOf(wdl)) dtzBest = dtzAfter;
        }
        if (!wdl) dtzBest = 0;
        if (!moves.size) dtzBest = pos.inCheck() ? -1 : 0;
        bool resultOk = signOf(wdl) == gameBest && wdl == ruleBest, dtzOk = std::abs(dtz - dtzBest) <= 1 && signOf(dtz) == signOf(wdl);
        resultFailures += !resultOk;
        dtzFailures += !dtzOk;
        if ((!resultOk || !dtzOk) && firstFailure.empty())
            firstFailure = "wdl " + std::to_string(wdl) + " children " + std::to_string(gameBest) + "/" + std::to_string(ruleBest) + " dtz " + std::to_string(dtz) + " children " + std::to_string(dtzBest);
    }
    std::string spread = " (" + std::to_string(counts[4]) + " wins, " + std::to_string(counts[3]) + " cursed, " + std::to_string(counts[2]) + " draws, " +
                         std::to_string(counts[1]) + " blessed, " + std::to_string(counts[0]) + " losses)";
    report("tablebase WDL matches best child over " + std::to_string(samples) + " random positions of " + (names.size() == 1 ? names[0] : std::to_string(names.size()) + " tables") + spread, !resultFailures, std::to_string(resultFailures) + " failed, " + firstFailure);
    report("tablebase DTZ matches best child plus one ply over " + std::to_string(samples) + " random positions", !dtzFailures, std::to_string(dtzFailures) + " failed, " + firstFailure);
}

/**
 * Plays the slowest kept winning move against the best defence from pseudo-random won positions and checks the win ends in mate within the fifty-move rule.
 * @param lines (int) lines to play
 */
static void testTablebaseLines(int lines) {
    std::vector<std::string> names = tablebaseNames();
    int failed = 0, plies = 0, played = 0;
    std::string where;
    for (int line = 0; line < lines * 20 && played < lines && !names.empty(); line++) {
        Position pos;
        randomPosition(names[nextRandom((int)names.size())], pos);
        int wdl, dtz, score;
        if (!probeWdl(pos, wdl) || wdl != TB_WIN) continue;
        played++;
        int winner = pos.side;
        bool ok = true, mated = false;
        for (int ply = 0; ply < 1000 && ok && !mated; ply++, plies++) {
            MoveList kept;
            ok = probeDtz(pos, dtz) && probeRoot(pos, kept, score) && kept.size && score == (pos.side == winner ? TB_WIN_SCORE : -TB_WIN_SCORE);
            if (!ok) break;
            Position child = pos;
            int childDtz = 0;
            for (int i = 0; i < kept.size && ok; i++) {
                Position next = pos;
                next.make(kept.list[i]);
                int nextDtz = 0;
                if (hasNoMoves(next)) { if (!i || pos.side != winner) { child = next; childDtz = 0; } continue; }
                ok = probeDtz(next, nextDtz) && signOf(nextDtz) == -signOf(dtz);
                if (ok && (!i || (pos.side == winner && std::abs(nextDtz) > std::abs(childDtz)))) { child = next; childDtz = nextDtz; }
            }
            if (!ok) break;
            if (hasNoMoves(child)) { mated = child.inCheck() && pos.side == winner; ok = mated; break; }
            ok = child.halfmoves + std::abs(childDtz) <= 100;
            pos = child;
        }
        if (!ok || !mated) { failed++; if (where.empty()) where = "line " + std::to_string(line) + " at dtz " + std::to_string(dtz); }
    }
    report("tablebase root probe converts " + std::to_string(played) + " won positions to mate by the slowest kept move (" + std::to_string(plies) + " plies)", !failed && played == lines, std::to_string(failed) + " failed " + where);
}

/**
 * Plays known won endgames the loaded tables cover engine against engine at a short movetime and checks the winner mates before the fifty-move rule.
 */
static void testTablebaseConversion() {
    static const char *WINS[] = {"8/8/8/4k3/8/8/8/KBN5 w - - 0 1", "8/8/3k4/8/8/8/8/R3K3 w - - 0 1", "4k3/8/8/8/8/8/8/4K2Q w - - 0 1",
                                 "4k3/8/4K3/4P3/8/8/8/8 b - - 0 1", "1K6/1P1k4/8/8/8/8/r7/2R5 w - - 0 1", "8/8/8/3k4/8/8/3r4/3QK3 w - - 0 1"};
    silent = true;
    for (const char *fen : WINS) {
        Game game;
        game.set(fen);
        if (popCount(game.pos.allPieces()) > tablebasePieces) continue;
        int winner = game.pos.side, plies = 0, wdl;
        bool mated = false;
        if (!probeWdl(game.pos, wdl) || wdl != TB_WIN) winner = game.pos.side ^ 1;
        for (; plies < 300; plies++) {
            if (hasNoMoves(game.pos)) { mated = game.pos.inCheck() && game.pos.side != winner; break; }
            if (game.pos.halfmoves >= 100) break;
            SearchLimits limits;
            limits.soft = limits.hard = 30;
            setLimits(limits);
            Move move = runSearch(game, false);
            if (!move || !game.pos.make(move)) break;
            game.history.push_back(game.pos.key);
        }
        report(std::string("tablebase search mates from ") + fen + " in " + std::to_string(plies) + " plies", mated);
    }
    silent = false;
}

/**
 * Runs every self-test and prints one line per check; the tablebase checks run only when a path is given.
 * @param tablebasePath (const std::string&) tablebase directories, empty to skip those checks
 * @return (int) number of failed checks
 */
int runSelfTests(const std::string &tablebasePath) {
    testEvalSymmetry();
    testIncrementalState();
    testSee();
    testTranspositionTable();
    if (!tablebasePath.empty()) {
        int found = initTablebases(tablebasePath);
        report("tablebases found in " + tablebasePath + ": " + std::to_string(found) + ", up to " + std::to_string(tablebasePieces) + " pieces", found > 0);
        if (found) {
            testTablebasePositions();
            std::vector<std::string> names = tablebaseNames();
            testTablebaseConsistency(20000, names);
            for (const char *table : {"KNNvKP", "KBBvKN", "KBBBPvK", "KBNvKNN"})
                if (std::find(names.begin(), names.end(), table) != names.end()) testTablebaseConsistency(5000, {table});
            testTablebaseLines(100);
            testTablebaseConversion();
        }
    }
    return failures;
}
