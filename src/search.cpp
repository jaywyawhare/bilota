#include "search.h"

#include <algorithm>
#include <climits>
#include <cmath>
#include <cstring>
#include <iostream>
#include <memory>
#include <random>
#include <thread>
#include <type_traits>
#include <vector>

#include "evaluation.h"
#include "syzygy.h"
#include "transposition_table.h"

std::atomic<bool> stopFlag{false};
static Clock::time_point startTime;
static std::atomic<Clock::rep> limitStart{0};
std::atomic<bool> pondering{false};
static SearchLimits limits;
static bool rootInTablebase = false;
static int rootTablebaseScore = 0;
static Move rootTablebaseMove = 0;
static int rootMoveCount = 0;
int multiPv = 1, strengthElo = 0;
long long moveOverhead = 50;
std::atomic<bool> infiniteSearch{false};
bool silent = false;

/**
 * Milliseconds elapsed since a time point, at least 1.
 * @param start (Clock::time_point) start
 * @return (long long) elapsed milliseconds
 */
long long msSince(Clock::time_point start) {
    return std::max<long long>(1, std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - start).count());
}

/**
 * Milliseconds since the time limits started counting: the search start, or the ponderhit that ended pondering.
 * @return (long long) elapsed milliseconds
 */
static long long msSinceLimitStart() {
    return msSince(Clock::time_point(Clock::duration(limitStart.load())));
}

/**
 * Turns a ponder search into a normal one whose time limits count from now.
 */
void ponderHit() {
    limitStart = Clock::now().time_since_epoch().count();
    pondering = false;
}

/**
 * Starts the clock and sets the limits for the next search.
 * @param next (const SearchLimits&) depth, time, node and mate limits, root move filter
 */
void setLimits(const SearchLimits &next) {
    startTime = Clock::now();
    limitStart = startTime.time_since_epoch().count();
    pondering = next.ponder;
    stopFlag = false;
    limits = next;
    limits.depth = std::clamp(limits.depth, 1, MAX_PLY - 1);
    infiniteSearch = limits.infinite;
}

Tunable TUNE[TUNE_COUNT] = {
    {"Razor", 250, 50, 600}, {"RfpDepth", 7, 3, 12}, {"RfpMargin", 80, 30, 200}, {"NmpDiv", 200, 80, 400},
    {"ProbcutMargin", 200, 80, 400}, {"HistPrune", 4096, 1024, 16384}, {"LmpBase", 3, 1, 8}, {"FutBase", 100, 0, 300},
    {"FutMargin", 100, 40, 250}, {"SeeQuiet", 50, 10, 150}, {"SeeNoisy", 100, 30, 250}, {"Singular", 2, 1, 5},
    {"LmrBase", 75, 0, 200}, {"LmrDiv", 225, 120, 400}, {"LmrHist", 12288, 4096, 32768}, {"Bonus", 16, 4, 40},
    {"BonusMax", 1600, 400, 4000}, {"Malus", 20, 4, 40}, {"MalusLin", 32, 0, 128}, {"MalusMax", 2000, 400, 4000},
    {"Aspiration", 25, 8, 60}, {"QsDelta", 200, 50, 400}, {"ThreatOrder", 16, 0, 64}};
static int tuned(int i) { return TUNE[i].value; }

static int REDUCTIONS[64][64];
/**
 * Precomputes late-move reductions by depth and move number from the LmrBase and LmrDiv tunables.
 */
void initReductions() {
    for (int depth = 1; depth < 64; depth++)
        for (int move = 1; move < 64; move++) REDUCTIONS[depth][move] = (int)(tuned(T_LMR_BASE) / 100.0 + std::log(depth) * std::log(move) / (tuned(T_LMR_DIV) / 100.0));
}

/**
 * Scales every entry of a possibly nested array to three quarters, aging history between searches.
 * @param table (T(&)[N]) array to age in place
 */
template <typename T, size_t N> static void age(T (&table)[N]) {
    for (auto &entry : table)
        if constexpr (std::is_arithmetic_v<T>) entry = entry * 3 / 4;
        else age(entry);
}

/**
 * For each piece type, the squares the opponent attacks with a cheaper piece.
 * @param pos (const Position&) position
 * @param threats (U64[6]) filled per moving piece type; pawns and kings get none
 */
static void threatAttacks(const Position &pos, U64 threats[6]) {
    int them = pos.side ^ 1;
    U64 occupied = pos.allPieces(), byPawn = pawnAttackSet(them, pos.pieceBB[them][PAWN]), byMinor = byPawn, byRook;
    for (int type : {KNIGHT, BISHOP})
        for (U64 pieces = pos.pieceBB[them][type]; pieces;) byMinor |= pieceAttacks(type, popLowest(pieces), occupied);
    byRook = byMinor;
    for (U64 pieces = pos.pieceBB[them][ROOK]; pieces;) byRook |= rookAttacks(popLowest(pieces), occupied);
    threats[KNIGHT] = threats[BISHOP] = byPawn;
    threats[ROOK] = byMinor;
    threats[QUEEN] = byRook;
}

/**
 * Moves a history entry toward a bonus, saturating at 16384.
 * @param entry (T&) history entry
 * @param amount (int) signed bonus
 */
template <typename T> static void applyGravity(T &entry, int amount) { entry += amount - entry * std::abs(amount) / 16384; }

constexpr int CORRECTION_SIZE = 1 << 14, CORRECTION_GRAIN = 256, CORRECTION_MAX = CORRECTION_GRAIN * 32;

struct Node { int depth, ply; bool pvNode, improving, noisyTT; };
struct TriedMoves { Move quiets[256], captures[256]; int quietCount = 0, captureCount = 0; };
struct PvLine { int score = 0, length = 0; Move moves[MAX_PLY]; };

struct Searcher {
    int threadId = 0;
    Position root;
    U64 keyHistory[1024 + MAX_PLY];
    int keyCount = 0;
    Move killers[MAX_PLY][2];
    Move excluded[MAX_PLY];
    int butterfly[2][64][64];
    int16_t continuationHistory[12][64][12][64];
    int16_t captureHistory[12][64][6];
    int evalStack[MAX_PLY + 2];
    int stackPiece[MAX_PLY + 2], stackSquare[MAX_PLY + 2];
    Move quietStack[MAX_PLY + 2];
    Move pvTable[MAX_PLY][MAX_PLY];
    int pvLength[MAX_PLY];
    std::atomic<U64> nodes{0}, tablebaseHits{0};
    U64 rootNodes[64][64];
    PawnEntry pawnTable[PAWN_TABLE_SIZE];
    int correction[2][CORRECTION_SIZE];
    int nonPawnCorrection[2][2][CORRECTION_SIZE];
    int pieceCorrection[2][2][CORRECTION_SIZE];
    int cutoffCount[MAX_PLY + 2];
    Move rootSkip[256];
    int rootSkipCount = 0;
    std::vector<PvLine> lastLines;
    Move ponderMove = 0;
    int rootScore = 0;
    int16_t continuationCorrection[12][64][12][64];

    void clearHistory() { memset(butterfly, 0, sizeof(butterfly)); memset(continuationHistory, 0, sizeof(continuationHistory)); memset(captureHistory, 0, sizeof(captureHistory)); memset(correction, 0, sizeof(correction)); memset(nonPawnCorrection, 0, sizeof(nonPawnCorrection)); memset(pieceCorrection, 0, sizeof(pieceCorrection)); memset(continuationCorrection, 0, sizeof(continuationCorrection)); }
    /**
     * Records a move made at a ply for repetition, continuation history and the eval-difference update.
     * @param child (const Position&) position after the move
     * @param pos (const Position&) position before the move
     * @param move (Move) the move, 0 for a null move
     * @param ply (int) ply the move was made at
     */
    void push(const Position &child, const Position &pos, Move move, int ply) {
        transpositionTable.prefetch(child.key);
        keyHistory[keyCount++] = child.key;
        stackPiece[ply + 2] = move ? pos.board[moveFrom(move)] : EMPTY;
        stackSquare[ply + 2] = moveTo(move);
        quietStack[ply + 2] = move && pos.captured(move) < 0 && !movePromo(move) ? move : 0;
    }
    int16_t (*continuationAt(int index))[64] { return stackPiece[index] == EMPTY ? nullptr : continuationHistory[stackPiece[index]][stackSquare[index]]; }
    /**
     * History score of a quiet move: butterfly plus one- and two-ply continuation history.
     * @param pos (const Position&) position
     * @param move (Move) quiet move
     * @param ply (int) distance from root
     * @return (int) combined history
     */
    int quietScore(const Position &pos, Move move, int ply) {
        int piece = pos.board[moveFrom(move)], to = moveTo(move), score = butterfly[pos.side][moveFrom(move)][to];
        if (auto table = continuationAt(ply + 1)) score += table[piece][to];
        if (auto table = continuationAt(ply)) score += table[piece][to];
        return score;
    }
    /**
     * Calls visit(entry, weight) for each correction entry of a node: pawn structure, each side's other pieces, and the last two moves.
     * @param pos (const Position&) position
     * @param ply (int) distance from root
     * @param visit (Visit) callback taking the entry and its weight in halves
     */
    template <typename Visit> void forEachCorrection(const Position &pos, int ply, Visit visit) {
        visit(correction[pos.side][pos.pawnKey & (CORRECTION_SIZE - 1)], 2);
        for (int color : {WHITE, BLACK}) visit(nonPawnCorrection[pos.side][color][pos.nonPawnKey[color] & (CORRECTION_SIZE - 1)], 1);
        for (int group : {0, 1}) visit(pieceCorrection[pos.side][group][pos.pieceKey[group] & (CORRECTION_SIZE - 1)], 1);
        if (stackPiece[ply + 1] != EMPTY && stackPiece[ply] != EMPTY)
            visit(continuationCorrection[stackPiece[ply + 1]][stackSquare[ply + 1]][stackPiece[ply]][stackSquare[ply]], 1);
    }
    /**
     * Static eval adjusted by the correction histories.
     * @param pos (const Position&) position
     * @param ply (int) distance from root
     * @param rawEval (int) uncorrected eval
     * @return (int) corrected eval, kept out of the mate range
     */
    int corrected(const Position &pos, int ply, int rawEval) {
        int sum = 0;
        forEachCorrection(pos, ply, [&](auto &entry, int weight) { sum += entry * weight; });
        return std::clamp(rawEval + sum / (2 * CORRECTION_GRAIN), -MATE_BOUND + 1, MATE_BOUND - 1);
    }
    /**
     * Moves each correction entry toward the gap between search result and static eval.
     * @param pos (const Position&) position
     * @param ply (int) distance from root
     * @param difference (int) search score minus corrected static eval
     * @param depth (int) search depth, the update weight
     */
    void updateCorrection(const Position &pos, int ply, int difference, int depth) {
        int weight = std::min(depth + 1, 16);
        forEachCorrection(pos, ply, [&](auto &entry, int) {
            entry = std::clamp((entry * (256 - weight) + difference * CORRECTION_GRAIN * weight) / 256, -CORRECTION_MAX, CORRECTION_MAX);
        });
    }
    /**
     * Applies a bonus or malus to the capture history of a capture.
     * @param pos (const Position&) position
     * @param move (Move) capture
     * @param amount (int) signed bonus
     */
    void updateCapture(const Position &pos, Move move, int amount) {
        applyGravity(captureHistory[pos.board[moveFrom(move)]][moveTo(move)][pos.captured(move)], amount);
    }
    /**
     * Applies a bonus or malus to every history table a quiet move feeds.
     * @param pos (const Position&) position
     * @param move (Move) quiet move
     * @param ply (int) distance from root
     * @param amount (int) signed bonus
     */
    void updateQuiet(const Position &pos, Move move, int ply, int amount) {
        int piece = pos.board[moveFrom(move)], to = moveTo(move);
        applyGravity(butterfly[pos.side][moveFrom(move)][to], amount);
        if (auto table = continuationAt(ply + 1)) applyGravity(table[piece][to], amount);
        if (auto table = continuationAt(ply)) applyGravity(table[piece][to], amount);
    }

    /**
     * Detects a repetition since the last irreversible move.
     * @param pos (const Position&) current position, whose key is keyHistory[keyCount - 1]
     * @return (bool) true on a repeat
     */
    bool isRepetition(const Position &pos) const {
        for (int i = keyCount - 3; i >= 0 && i >= keyCount - 1 - pos.halfmoves; i -= 2)
            if (keyHistory[i] == pos.key) return true;
        return false;
    }
    /**
     * Counts a node and, on the main thread, aborts when the hard limit passes.
     */
    void countNode() {
        U64 count = nodes.load(std::memory_order_relaxed) + 1;
        nodes.store(count, std::memory_order_relaxed);
        if (threadId == 0 && (count & 255) == 0 && ((limits.nodes && totalNodes() >= limits.nodes) || ((count & 2047) == 0 && limits.hard && !pondering && msSinceLimitStart() >= limits.hard)))
            stopFlag = true;
    }

    /**
     * Assigns ordering scores: TT move, winning captures by victim and capture history, queen promotions, killers, history, losing captures.
     * @param pos (const Position&) position
     * @param moves (MoveList&) moves to score
     * @param ttMove (Move) move from the transposition table
     * @param ply (int) distance from root
     */
    void scoreMoves(const Position &pos, MoveList &moves, Move ttMove, int ply) {
        U64 threats[6] = {};
        bool threatsReady = false;
        for (int i = 0; i < moves.size; i++) {
            Move move = moves.list[i];
            int victim = pos.captured(move);
            if (move == ttMove) moves.score[i] = 10000000;
            else if (victim >= 0) moves.score[i] = (pos.see(move, 0) ? 1000000 : -1000000) + victim * 2048 + captureHistory[pos.board[moveFrom(move)]][moveTo(move)][victim] / 8;
            else if (movePromo(move) == QUEEN) moves.score[i] = 950000;
            else if (move == killers[ply][0]) moves.score[i] = 900000;
            else if (move == killers[ply][1]) moves.score[i] = 890000;
            else {
                if (!threatsReady) { threatAttacks(pos, threats); threatsReady = true; }
                int type = pos.board[moveFrom(move)] % 6;
                bool fromThreatened = threats[type] & squareBit(moveFrom(move)), toThreatened = threats[type] & squareBit(moveTo(move));
                moves.score[i] = quietScore(pos, move, ply) + SEE_VALUE[type] * tuned(T_THREAT_ORDER) * (fromThreatened - toThreatened);
            }
        }
    }
    /**
     * Swaps the hash move into the first slot so it is searched before the other moves are scored.
     * @param moves (MoveList&) generated moves
     * @param ttMove (Move) move from the transposition table
     * @return (int) 1 when the hash move is in the list, else 0
     */
    static int hashMoveFirst(MoveList &moves, Move ttMove) {
        for (int i = 0; ttMove && i < moves.size; i++)
            if (moves.list[i] == ttMove) { std::swap(moves.list[0], moves.list[i]); moves.score[0] = 10000000; return 1; }
        return 0;
    }
    /**
     * Moves the best-scored remaining move into slot i.
     * @param moves (MoveList&) scored moves
     * @param i (int) next slot
     * @return (Move) the selected move
     */
    static Move pickNext(MoveList &moves, int i) {
        long long bestKey = LLONG_MIN;
        for (int j = i; j < moves.size; j++) bestKey = std::max(bestKey, (long long)moves.score[j] * 256 + (255 - j));
        int best = 255 - (int)(bestKey & 255);
        std::swap(moves.list[i], moves.list[best]); std::swap(moves.score[i], moves.score[best]);
        return moves.list[i];
    }
    static int toTT(int score, int ply) { return score >= TB_WIN_BOUND ? score + ply : score <= -TB_WIN_BOUND ? score - ply : score; }
    static int fromTT(int score, int ply) { return score >= TB_WIN_BOUND ? score - ply : score <= -TB_WIN_BOUND ? score + ply : score; }
    /**
     * Whether a stored bound proves the score outside the window.
     * @param flag (int) bound type
     * @param score (int) stored score
     * @param alpha (int) lower bound
     * @param beta (int) upper bound
     * @return (bool) true when the entry cuts
     */
    static bool ttCuts(int flag, int score, int alpha, int beta) {
        return flag == BOUND_EXACT || (flag == BOUND_LOWER && score >= beta) || (flag == BOUND_UPPER && score <= alpha);
    }

    /**
     * Searches winning captures, or all evasions when in check, until the position is quiet.
     * @param pos (const Position&) position
     * @param alpha (int) lower bound
     * @param beta (int) upper bound
     * @param ply (int) distance from root
     * @return (int) score from the side to move's view
     */
    int qsearch(const Position &pos, int alpha, int beta, int ply) {
        countNode();
        if (stopFlag) return 0;
        if (ply >= MAX_PLY - 1) return evaluate(pos, pawnTable);
        Move ttMove = 0; int ttScore, ttDepth, ttFlag, ttEval;
        bool hit = transpositionTable.probe(pos.key, ttMove, ttScore, ttDepth, ttFlag, ttEval);
        if (hit) {
            ttScore = fromTT(ttScore, ply);
            if (ttCuts(ttFlag, ttScore, alpha, beta)) return ttScore;
        }
        bool inCheck = pos.inCheck();
        int standPat = 0, best = -MATE + ply, rawEval = -INF;
        Move bestMove = 0;
        if (!inCheck) {
            rawEval = hit && ttEval > -INF ? ttEval : evaluate(pos, pawnTable);
            standPat = best = corrected(pos, ply, rawEval);
            if (standPat >= beta) {
                if (!hit) transpositionTable.store(pos.key, 0, toTT(standPat, ply), rawEval, 0, BOUND_LOWER);
                return standPat;
            }
            if (standPat > alpha) alpha = standPat;
        }
        MoveList moves; pos.generate(moves, !inCheck);
        scoreMoves(pos, moves, ttMove, ply);
        for (int i = 0; i < moves.size; i++) {
            Move move = pickNext(moves, i);
            int victim = pos.captured(move);
            if (!inCheck && (moves.score[i] < 0 || (!movePromo(move) && victim >= 0 && standPat + SEE_VALUE[victim] + tuned(T_QSEARCH_DELTA) <= alpha))) continue;
            Position child = pos;
            if (!child.make(move)) continue;
            transpositionTable.prefetch(child.key);
            int score = -qsearch(child, -beta, -alpha, ply + 1);
            if (stopFlag) return 0;
            if (score > best) {
                best = score;
                if (score > alpha) { alpha = score; bestMove = move; if (score >= beta) break; }
            }
        }
        transpositionTable.store(pos.key, bestMove, toTT(best, ply), rawEval, 0, best >= beta ? BOUND_LOWER : BOUND_UPPER);
        return best;
    }

    /**
     * Searches the position with the side to move passing, at a depth reduced by the margin over beta.
     * @param pos (const Position&) position
     * @param beta (int) upper bound
     * @param depth (int) remaining depth
     * @param ply (int) distance from root
     * @param staticEval (int) corrected static eval
     * @return (int) null-window score from the side to move's view
     */
    int nullMove(const Position &pos, int beta, int depth, int ply, int staticEval) {
        Position child = pos; child.makeNullMove();
        int nullReduction = 3 + depth / 4 + std::min(3, (staticEval - beta) / tuned(T_NULL_MOVE_DIV));
        push(child, pos, 0, ply);
        int score = -negamax(child, -beta, -beta + 1, depth - 1 - nullReduction, ply + 1, false);
        keyCount--;
        return score;
    }
    /**
     * ProbCut: a good capture that beats beta by a margin in qsearch and a shallow search proves a cutoff.
     * @param pos (const Position&) position
     * @param beta (int) upper bound
     * @param depth (int) remaining depth
     * @param ply (int) distance from root
     * @param staticEval (int) corrected static eval
     * @param ttMove (Move) move from the transposition table
     * @return (int) the cutoff score, or -INF when no capture proves one
     */
    int probCut(const Position &pos, int beta, int depth, int ply, int staticEval, Move ttMove) {
        int probCutBeta = beta + tuned(T_PROBCUT_MARGIN);
        MoveList captures; pos.generate(captures, true);
        scoreMoves(pos, captures, ttMove, ply);
        for (int i = 0; i < captures.size; i++) {
            Move move = pickNext(captures, i);
            if (pos.captured(move) < 0 && !movePromo(move)) continue;
            if (!pos.see(move, probCutBeta - staticEval)) continue;
            Position child = pos;
            if (!child.make(move)) continue;
            push(child, pos, move, ply);
            int score = -qsearch(child, -probCutBeta, -probCutBeta + 1, ply + 1);
            if (score >= probCutBeta) score = -negamax(child, -probCutBeta, -probCutBeta + 1, depth - 4, ply + 1, true);
            keyCount--;
            if (stopFlag) return -INF;
            if (score >= probCutBeta) return score;
        }
        return -INF;
    }
    /**
     * Late move reduction for a quiet move before clamping.
     * @param node (const Node&) the searching node
     * @param child (const Position&) position after the move
     * @param move (Move) the move
     * @param legal (int) move number
     * @param historyScore (int) the move's history score
     * @return (int) plies to reduce
     */
    int lmrReduction(const Node &node, const Position &child, Move move, int legal, int historyScore) {
        int reduction = REDUCTIONS[std::min(node.depth, 63)][std::min(legal, 63)];
        if (node.pvNode) reduction--;
        if (!node.improving) reduction++;
        if (node.noisyTT) reduction++;
        if (child.inCheck()) reduction--;
        if (move == killers[node.ply][0] || move == killers[node.ply][1]) reduction--;
        if (cutoffCount[node.ply + 1] > 2) reduction++;
        return reduction - historyScore / tuned(T_LMR_HISTORY);
    }
    /**
     * Rewards the move that caused a beta cutoff and penalizes the moves tried before it.
     * @param node (const Node&) the searching node
     * @param pos (const Position&) position
     * @param move (Move) cutoff move
     * @param quiet (bool) the cutoff move is quiet
     * @param tried (const TriedMoves&) moves tried so far, including move
     */
    void onCutoff(const Node &node, const Position &pos, Move move, bool quiet, const TriedMoves &tried) {
        int depth = node.depth, ply = node.ply;
        int bonus = std::min(depth * depth * tuned(T_BONUS), tuned(T_BONUS_MAX));
        int malus = std::min(depth * depth * tuned(T_MALUS) + tuned(T_MALUS_LINEAR) * depth, tuned(T_MALUS_MAX));
        if (quiet) {
            if (killers[ply][0] != move) { killers[ply][1] = killers[ply][0]; killers[ply][0] = move; }
            for (int j = 0; j < tried.quietCount; j++) updateQuiet(pos, tried.quiets[j], ply, tried.quiets[j] == move ? bonus : -malus * 1024 / (1024 + 45 * j) * 1024 / (1024 + 45 * j));
        }
        for (int j = 0; j < tried.captureCount; j++) updateCapture(pos, tried.captures[j], tried.captures[j] == move ? bonus : -malus);
    }

    /**
     * Score and bound for a tablebase result at a node: wins and losses just inside the mate band, fifty-move spoiled results next to a draw.
     * @param wdl (int) TB_LOSS to TB_WIN for the side to move
     * @param ply (int) distance from root
     * @param score (int&) receives the score
     * @param flag (int&) receives the bound type
     */
    static void tablebaseScore(int wdl, int ply, int &score, int &flag) {
        if (!syzygy50MoveRule) wdl = wdl > 0 ? TB_WIN : wdl < 0 ? TB_LOSS : TB_DRAW;
        score = wdl == TB_WIN ? TB_WIN_SCORE - ply : wdl == TB_LOSS ? -TB_WIN_SCORE + ply : wdl;
        flag = wdl == TB_WIN ? BOUND_LOWER : wdl == TB_LOSS ? BOUND_UPPER : BOUND_EXACT;
    }

    /**
     * Principal variation search with TT, razoring, null move, RFP, ProbCut, LMP, futility, SEE pruning, singular extensions and LMR.
     * @param pos (const Position&) position
     * @param alpha (int) lower bound
     * @param beta (int) upper bound
     * @param depth (int) remaining depth
     * @param ply (int) distance from root
     * @param doNull (bool) null move allowed
     * @return (int) score from the side to move's view
     */
    int negamax(const Position &pos, int alpha, int beta, int depth, int ply, bool doNull) {
        pvLength[ply] = ply;
        bool pvNode = beta - alpha > 1;
        if (ply) {
            if (pos.halfmoves >= 100 || isRepetition(pos)) return 0;
            alpha = std::max(alpha, -MATE + ply);
            beta = std::min(beta, MATE - ply - 1);
            if (alpha >= beta) return alpha;
        }
        bool inCheck = pos.inCheck();
        if (inCheck) depth++;
        if (depth <= 0) return qsearch(pos, alpha, beta, ply);
        countNode();
        if (stopFlag) return 0;
        if (ply >= MAX_PLY - 1) return evaluate(pos, pawnTable);

        Move excludedMove = excluded[ply], ttMove = 0;
        int ttScore = 0, ttDepth = 0, ttFlag = BOUND_NONE, ttEval = -INF;
        bool hit = !excludedMove && transpositionTable.probe(pos.key, ttMove, ttScore, ttDepth, ttFlag, ttEval);
        if (hit) ttScore = fromTT(ttScore, ply);
        if (hit && !pvNode && ttDepth >= depth && ttCuts(ttFlag, ttScore, alpha, beta)) {
            if (ttMove && pos.captured(ttMove) < 0 && !movePromo(ttMove) && ttFlag != BOUND_EXACT) {
                int amount = std::min(depth * depth * tuned(T_BONUS), tuned(T_BONUS_MAX));
                if (ttFlag == BOUND_LOWER && killers[ply][0] != ttMove) { killers[ply][1] = killers[ply][0]; killers[ply][0] = ttMove; }
                updateQuiet(pos, ttMove, ply, ttFlag == BOUND_LOWER ? amount : -amount);
            }
            return ttScore;
        }

        int tablebaseFloor = -INF, tablebaseCeiling = INF;
        if (ply && tablebasePieces && !excludedMove && pos.halfmoves == 0 && !pos.castleRights && depth >= syzygyProbeDepth &&
            popCount(pos.allPieces()) <= std::min(tablebasePieces, syzygyProbeLimit)) {
            int wdl, score, flag;
            if (probeWdl(pos, wdl)) {
                tablebaseHits.fetch_add(1, std::memory_order_relaxed);
                tablebaseScore(wdl, ply, score, flag);
                if (ttCuts(flag, score, alpha, beta)) {
                    transpositionTable.store(pos.key, 0, toTT(score, ply), -INF, std::min(depth + 6, MAX_PLY - 1), flag);
                    return score;
                }
                if (pvNode && flag == BOUND_LOWER) { tablebaseFloor = score; alpha = std::max(alpha, score); }
                if (pvNode && flag == BOUND_UPPER) tablebaseCeiling = score;
            }
        }

        int rawEval = inCheck ? -INF : hit && ttEval > -INF ? ttEval : evaluate(pos, pawnTable);
        int staticEval = inCheck ? -INF : corrected(pos, ply, rawEval);
        evalStack[ply] = staticEval;
        if (Move previous = quietStack[ply + 1]; previous && ply && !inCheck && !excludedMove && evalStack[ply - 1] != -INF)
            applyGravity(butterfly[pos.side ^ 1][moveFrom(previous)][moveTo(previous)], std::clamp(-(staticEval + evalStack[ply - 1]) * 10, -1500, 1500));
        int prevEval = ply >= 2 ? evalStack[ply - 2] : -INF;
        if (prevEval == -INF && ply >= 4) prevEval = evalStack[ply - 4];
        bool improving = !inCheck && (prevEval == -INF || staticEval > prevEval);
        if (!pvNode && !inCheck && !excludedMove) {
            if (depth <= 3 && staticEval + tuned(T_RAZOR) * depth <= alpha) {
                int score = qsearch(pos, alpha, alpha + 1, ply);
                if (stopFlag) return 0;
                if (score <= alpha) return score;
            }
            if (depth <= tuned(T_RFP_DEPTH) && staticEval - tuned(T_RFP_MARGIN) * (depth - improving) >= beta && std::abs(beta) < MATE_BOUND) return (staticEval + beta) / 2;
            if (doNull && depth >= 3 && staticEval >= beta && pos.nonPawnMaterial(pos.side)) {
                int score = nullMove(pos, beta, depth, ply, staticEval);
                if (stopFlag) return 0;
                if (score >= beta) return score >= MATE_BOUND ? beta : score;
            }
        }
        if (!pvNode && !inCheck && !excludedMove && depth >= 5 && std::abs(beta) < MATE_BOUND && !(hit && ttDepth >= depth - 3 && ttScore < beta + tuned(T_PROBCUT_MARGIN))) {
            int score = probCut(pos, beta, depth, ply, staticEval, ttMove);
            if (stopFlag) return 0;
            if (score > -INF) return score;
        }
        if (!ttMove && depth >= 4) depth--;
        Node node{depth, ply, pvNode, improving, ttMove && (pos.captured(ttMove) >= 0 || movePromo(ttMove))};

        MoveList moves; pos.generate(moves, false);
        int hashFirst = hashMoveFirst(moves, ttMove);
        TriedMoves tried;
        cutoffCount[ply + 1] = 0;
        int best = tablebaseFloor, legal = 0, originalAlpha = alpha;
        Move bestMove = 0;
        for (int i = 0; i < moves.size; i++) {
            if (i == hashFirst) scoreMoves(pos, moves, ttMove, ply);
            Move move = i < hashFirst ? moves.list[0] : pickNext(moves, i);
            if (move == excludedMove) continue;
            if (!ply && !limits.searchMoves.empty() && std::find(limits.searchMoves.begin(), limits.searchMoves.end(), move) == limits.searchMoves.end()) continue;
            if (!ply && std::find(rootSkip, rootSkip + rootSkipCount, move) != rootSkip + rootSkipCount) continue;
            bool quiet = pos.captured(move) < 0 && !movePromo(move);
            int historyScore = quiet ? quietScore(pos, move, ply) : 0;
            if (!pvNode && !inCheck && legal && best > -MATE_BOUND) {
                if (quiet && depth <= 4 && historyScore < -tuned(T_HISTORY_PRUNE) * depth) continue;
                if (quiet && depth <= 8 && tried.quietCount >= (tuned(T_LMP_BASE) + depth * depth) / (2 - improving)) continue;
                if (quiet && depth <= 6 && staticEval + tuned(T_FUTILITY_BASE) + tuned(T_FUTILITY_MARGIN) * depth <= alpha) continue;
                if (depth <= 8 && !pos.see(move, quiet ? -tuned(T_SEE_QUIET) * depth : -tuned(T_SEE_NOISY) * depth)) continue;
            }
            int extension = 0;
            if (ply && move == ttMove && !excludedMove && depth >= 8 && ttDepth >= depth - 3 && ttFlag != BOUND_UPPER && std::abs(ttScore) < MATE_BOUND) {
                int singularBeta = ttScore - tuned(T_SINGULAR) * depth;
                excluded[ply] = move;
                int score = negamax(pos, singularBeta - 1, singularBeta, (depth - 1) / 2, ply, false);
                excluded[ply] = 0;
                if (stopFlag) return 0;
                if (score < singularBeta) extension = 1;
                else if (singularBeta >= beta) return singularBeta;
            }
            Position child = pos;
            if (!child.make(move)) continue;
            legal++;
            U64 nodesBefore = nodes.load(std::memory_order_relaxed);
            push(child, pos, move, ply);
            int score, newDepth = depth - 1 + extension;
            if (legal == 1) score = -negamax(child, -beta, -alpha, newDepth, ply + 1, true);
            else {
                int reduction = depth < 3 || inCheck ? 0 : quiet ? std::clamp(lmrReduction(node, child, move, legal, historyScore), -pvNode, newDepth - 1)
                    : pos.captured(move) >= 0 && !movePromo(move) ? std::clamp(REDUCTIONS[std::min(depth, 63)][std::min(legal, 63)] - 1 - pvNode - captureHistory[pos.board[moveFrom(move)]][moveTo(move)][pos.captured(move)] / 4096, 0, newDepth - 1) : 0;
                score = -negamax(child, -alpha - 1, -alpha, newDepth - reduction, ply + 1, true);
                if (score > alpha && reduction) {
                    if (reduction > 0) newDepth += (score > best + 50) - (score < best + 8);
                    score = -negamax(child, -alpha - 1, -alpha, newDepth, ply + 1, true);
                }
                if (score > alpha && score < beta) score = -negamax(child, -beta, -alpha, newDepth, ply + 1, true);
            }
            keyCount--;
            if (!ply) rootNodes[moveFrom(move)][moveTo(move)] += nodes.load(std::memory_order_relaxed) - nodesBefore;
            if (stopFlag) return 0;
            if (quiet) tried.quiets[tried.quietCount++] = move;
            else if (pos.captured(move) >= 0) tried.captures[tried.captureCount++] = move;
            if (score > best) {
                best = score;
                if (score > alpha) {
                    alpha = score; bestMove = move;
                    pvTable[ply][ply] = move;
                    for (int j = ply + 1; j < pvLength[ply + 1]; j++) pvTable[ply][j] = pvTable[ply + 1][j];
                    pvLength[ply] = pvLength[ply + 1];
                    if (score >= beta) {
                        cutoffCount[ply]++;
                        onCutoff(node, pos, move, quiet, tried);
                        break;
                    }
                    if (depth >= 2 && depth <= 11 && std::abs(score) < MATE_BOUND) depth--;
                }
            }
        }
        if (!legal) return excludedMove ? alpha : inCheck ? -MATE + ply : 0;
        best = std::min(best, tablebaseCeiling);
        int flag = best >= beta ? BOUND_LOWER : alpha > originalAlpha ? BOUND_EXACT : BOUND_UPPER;
        if (!excludedMove) transpositionTable.store(pos.key, bestMove, toTT(best, ply), rawEval, depth, flag);
        if (!inCheck && !excludedMove && (!bestMove || pos.captured(bestMove) < 0) && std::abs(best) < TB_WIN_BOUND &&
            !(flag == BOUND_LOWER && best <= staticEval) && !(flag == BOUND_UPPER && best >= staticEval))
            updateCorrection(pos, ply, best - staticEval, depth);
        return best;
    }

    /**
     * Soft-limit multiplier from best-move stability, score drop, the best move's share of nodes and the gap between score and static eval.
     * @param best (Move) best move of this iteration
     * @param prevBest (Move) best move of the previous iteration
     * @param score (int) score of this iteration
     * @param prevScore (int) score of the previous iteration
     * @param stability (int&) iterations the best move has held, updated
     * @param depth (int) depth just completed
     * @param rootEval (int) corrected static eval of the root, -INF in check
     * @return (double) multiplier, 1 when scaling is off
     */
    double timeScale(Move best, Move prevBest, int score, int prevScore, int &stability, int depth, int rootEval) {
        static const double STABILITY[5] = {2.5, 1.2, 0.9, 0.8, 0.75};
        stability = best == prevBest ? std::min(stability + 1, 4) : 0;
        if (!limits.scale) return 1.0;
        double drop = prevBest ? std::clamp(1.0 + (prevScore - score) / 100.0, 1.0, 1.5) : 1.0;
        double share = (double)rootNodes[moveFrom(best)][moveTo(best)] / std::max<U64>(1, nodes.load(std::memory_order_relaxed));
        double complexity = rootEval == -INF || std::abs(score) >= MATE_BOUND ? 125 : std::min(std::abs(score - rootEval) * std::log(depth), 250.0);
        return STABILITY[stability] * drop * std::max(0.5, (1.5 - share) * 1.35) * (0.7 + 0.5 * complexity / 250);
    }

    /**
     * Searches the root to a depth inside an aspiration window that widens until the score fits.
     * @param depth (int) depth
     * @param center (int) score the window is centred on
     * @return (int) root score, the principal variation in pvTable[0]
     */
    int searchRoot(int depth, int center) {
        int delta = tuned(T_ASPIRATION), alpha = -INF, beta = INF, result;
        if (depth >= 5) { alpha = std::max(-INF, center - delta); beta = std::min(INF, center + delta); }
        for (;;) {
            result = negamax(root, alpha, beta, depth, 0, true);
            if (stopFlag) break;
            if (result <= alpha) { beta = (alpha + beta) / 2; alpha = std::max(-INF, result - delta); }
            else if (result >= beta) beta = std::min(INF, result + delta);
            else break;
            delta += delta / 2;
        }
        return result;
    }

    /**
     * Searches the next best root moves after the first line, sorts all lines and reports them when the depth completes.
     * @param depth (int) depth
     * @param firstScore (int) score of the first line, whose PV is in pvTable[0]
     * @param pvLines (std::vector<PvLine>&) lines from the last completed depth, replaced by this depth's
     * @param best (Move&) best move, set to the top line
     * @param score (int&) best score, set to the top line
     */
    void searchMoreLines(int depth, int firstScore, std::vector<PvLine> &pvLines, Move &best, int &score) {
        std::vector<PvLine> found(1);
        auto keep = [&](PvLine &line, int lineScore) { line.score = lineScore; line.length = pvLength[0]; std::copy(pvTable[0], pvTable[0] + pvLength[0], line.moves); };
        keep(found[0], firstScore);
        for (int i = 1; i < (int)pvLines.size() && found.back().length; i++) {
            rootSkip[rootSkipCount++] = found.back().moves[0];
            int result = searchRoot(depth, pvLines[i].length ? pvLines[i].score : firstScore);
            if (stopFlag || !pvLength[0]) break;
            found.emplace_back();
            keep(found.back(), result);
        }
        rootSkipCount = 0;
        if (stopFlag) return;
        std::stable_sort(found.begin(), found.end(), [](const PvLine &a, const PvLine &b) { return a.score > b.score; });
        for (int i = 0; i < (int)found.size(); i++) {
            pvLines[i] = found[i];
            if (!silent) report(depth, found[i].score, i + 1, found[i].moves, found[i].length);
        }
        if (found[0].length) { best = found[0].moves[0]; ponderMove = found[0].length > 1 ? found[0].moves[1] : 0; score = found[0].score; }
        lastLines = found;
    }

    /**
     * Iterative deepening with aspiration windows; helper threads start at staggered depths.
     * @param main (bool) main thread, which reports and enforces the soft limit
     * @return (Move) best move of the last completed iteration
     */
    Move iterate(bool main) {
        nodes = 0;
        tablebaseHits = 0;
        memset(killers, 0, sizeof(killers));
        memset(excluded, 0, sizeof(excluded));
        stackPiece[0] = stackPiece[1] = EMPTY;
        quietStack[0] = quietStack[1] = 0;
        memset(rootNodes, 0, sizeof(rootNodes));
        age(butterfly); age(continuationHistory); age(captureHistory);
        Move best = 0, prevBest = 0;
        int score = 0, prevScore = 0, stability = 0, rootEval = root.inCheck() ? -INF : corrected(root, 0, evaluate(root, pawnTable));
        lastLines.clear();
        ponderMove = 0;
        int lines = main ? std::min(strengthElo ? std::max(multiPv, 4) : multiPv, rootMoveCount) : 1;
        std::vector<PvLine> pvLines(std::max(lines, 1));
        for (int depth = 1 + (threadId & 1); depth <= limits.depth; depth++) {
            int result = searchRoot(depth, score);
            if (stopFlag && best) break;
            if (!stopFlag || !best) {
                if (pvLength[0] > 0) { best = pvTable[0][0]; ponderMove = pvLength[0] > 1 ? pvTable[0][1] : 0; }
                score = result;
            }
            if (lines > 1 && !stopFlag) searchMoreLines(depth, score, pvLines, best, score);
            else if (main && !silent) report(depth, score, 0, pvTable[0], pvLength[0]);
            if (stopFlag) break;
            if (main && limits.mate && score >= MATE - 2 * limits.mate + 1) break;
            if (main && limits.soft && !pondering && msSinceLimitStart() >= limits.soft * timeScale(best, prevBest, score, prevScore, stability, depth, rootEval)) break;
            prevBest = best;
            prevScore = score;
        }
        if (rootInTablebase && rootTablebaseScore == TB_WIN_SCORE && score < MATE_BOUND && best != rootTablebaseMove) { best = rootTablebaseMove; ponderMove = 0; }
        rootScore = score;
        return best;
    }

    void report(int depth, int score, int line, const Move *pv, int length);
};

static std::vector<std::unique_ptr<Searcher>> workers;
int numThreads = 1;

/**
 * Sums nodes searched by all threads.
 * @return (U64) node count
 */
U64 totalNodes() {
    U64 count = 0;
    for (auto &worker : workers) count += worker->nodes.load(std::memory_order_relaxed);
    return count;
}

/**
 * Sums successful tablebase probes over all threads.
 * @return (U64) probe count
 */
static U64 totalTablebaseHits() {
    U64 count = 0;
    for (auto &worker : workers) count += worker->tablebaseHits.load(std::memory_order_relaxed);
    return count;
}

/**
 * Prints a UCI info line for a finished iteration.
 * @param depth (int) depth
 * @param score (int) score from the side to move's view
 * @param line (int) MultiPV line number, 0 when only one line is searched
 * @param pv (const Move*) principal variation
 * @param length (int) moves in the principal variation
 */
void Searcher::report(int depth, int score, int line, const Move *pv, int length) {
    U64 total = totalNodes();
    long long elapsed = msSince(startTime);
    if (rootInTablebase && std::abs(score) < TB_WIN_BOUND) score = rootTablebaseScore;
    std::cout << "info depth " << depth;
    if (line) std::cout << " multipv " << line;
    std::cout << " score ";
    if (std::abs(score) >= MATE_BOUND) std::cout << "mate " << (score > 0 ? (MATE - score + 1) / 2 : -(MATE + score) / 2);
    else std::cout << "cp " << score;
    std::cout << " nodes " << total << " nps " << total * 1000 / elapsed << " tbhits " << totalTablebaseHits() << " time " << elapsed << " hashfull " << transpositionTable.hashfull() << " pv";
    for (int i = 0; i < length; i++) std::cout << ' ' << moveToUci(pv[i]);
    std::cout << std::endl;
}
/**
 * Grows or shrinks the worker pool to numThreads.
 */
static void ensureWorkers() {
    while ((int)workers.size() < numThreads) { workers.emplace_back(new Searcher()); workers.back()->threadId = (int)workers.size() - 1; workers.back()->clearHistory(); }
    workers.resize(numThreads);
}

/**
 * Narrows the root moves to those that keep the tablebase result and sets the score to report and the fastest winning move.
 * @param pos (const Position&) root position
 */
static void filterTablebaseRoot(const Position &pos) {
    MoveList kept;
    rootInTablebase = tablebasePieces && !pos.castleRights && popCount(pos.allPieces()) <= std::min(tablebasePieces, syzygyProbeLimit) &&
                      probeRoot(pos, kept, rootTablebaseScore);
    if (!rootInTablebase) return;
    std::vector<Move> moves;
    for (int i = 0; i < kept.size; i++)
        if (limits.searchMoves.empty() || std::find(limits.searchMoves.begin(), limits.searchMoves.end(), kept.list[i]) != limits.searchMoves.end()) moves.push_back(kept.list[i]);
    if (moves.empty()) { rootInTablebase = false; return; }
    limits.searchMoves = moves;
    rootTablebaseMove = moves[0];
}

/**
 * Node budget per move that plays at about the given Elo, interpolated in log2 nodes between measured points.
 * @param elo (int) target Elo
 * @return (U64) nodes to search
 */
U64 nodesForElo(int elo) {
    static const double POINTS[][2] = {{1320, 9.0}, {1500, 12.2}, {2000, 14.3}, {2500, 16.5}, {2900, 18.6}};
    elo = std::clamp(elo, 1320, 2900);
    int i = 0;
    while (i < 3 && elo > POINTS[i + 1][0]) i++;
    double fraction = (elo - POINTS[i][0]) / (POINTS[i + 1][0] - POINTS[i][0]);
    return (U64)std::pow(2.0, POINTS[i][1] + fraction * (POINTS[i + 1][1] - POINTS[i][1]));
}

/**
 * Picks among the searched lines by score plus random noise that grows as the target Elo falls.
 * @param lines (const std::vector<PvLine>&) root lines, best first
 * @param best (Move) move to play when no lines were searched
 * @param ponder (Move&) set to the reply expected after the chosen move
 * @return (Move) move to play
 */
static Move weakenedMove(const std::vector<PvLine> &lines, Move best, Move &ponder) {
    static std::mt19937 random((unsigned)Clock::now().time_since_epoch().count());
    int noise = (2900 - std::clamp(strengthElo, 1320, 2900)) / 10, bestValue = -INF;
    for (const PvLine &line : lines) {
        int value = line.score + (noise ? (int)(random() % (noise + 1)) : 0);
        if (line.length && value > bestValue) { bestValue = value; best = line.moves[0]; ponder = line.length > 1 ? line.moves[1] : 0; }
    }
    return best;
}

/**
 * Runs a Lazy SMP search on a game position under the current limits.
 * @param game (const Game&) position and move history
 * @param print (bool) print the bestmove line
 * @return (Move) chosen move, a legal fallback when the search found none
 */
Move runSearch(const Game &game, bool print) {
    ensureWorkers();
    transpositionTable.age();
    filterTablebaseRoot(game.pos);
    MoveList rootMoves = legalMoves(game.pos);
    rootMoveCount = 0;
    for (int i = 0; i < rootMoves.size; i++)
        rootMoveCount += limits.searchMoves.empty() || std::find(limits.searchMoves.begin(), limits.searchMoves.end(), rootMoves.list[i]) != limits.searchMoves.end();
    for (auto &worker : workers) {
        worker->root = game.pos;
        worker->keyCount = 0;
        for (U64 key : game.history) worker->keyHistory[worker->keyCount++] = key;
    }
    std::vector<SearchThread> helpers;
    for (int i = 1; i < numThreads; i++) helpers.emplace_back([i] { workers[i]->iterate(false); });
    Move best = workers[0]->iterate(true);
    while ((infiniteSearch || pondering) && !stopFlag) std::this_thread::sleep_for(std::chrono::milliseconds(1));
    stopFlag = true;
    for (auto &helper : helpers) helper.join();
    Move ponder = workers[0]->ponderMove;
    if (strengthElo) best = weakenedMove(workers[0]->lastLines, best, ponder);
    if (!best) {
        MoveList moves = legalMoves(game.pos);
        if (moves.size) best = moves.list[0];
        ponder = 0;
    }
    if (print) {
        std::cout << "bestmove " << moveToUci(best);
        if (ponder) std::cout << " ponder " << moveToUci(ponder);
        std::cout << std::endl;
    }
    return best;
}

/**
 * Score of the best line from the main thread's last completed iteration.
 * @return (int) centipawns for the side to move
 */
int lastScore() { return workers[0]->rootScore; }

/**
 * Runs work on a thread with a stack deep enough for a full-depth search, or inline when no thread can start.
 * @param work (std::function<void()>) code to run
 */
SearchThread::SearchThread(std::function<void()> work) {
    pthread_attr_t attr;
    pthread_attr_init(&attr);
    pthread_attr_setstacksize(&attr, 32 << 20);
    auto *task = new std::function<void()>(std::move(work));
    auto start = [](void *arg) -> void * { std::unique_ptr<std::function<void()>>(static_cast<std::function<void()> *>(arg))->operator()(); return nullptr; };
    running = !pthread_create(&handle, &attr, start, task);
    pthread_attr_destroy(&attr);
    if (!running) { (*task)(); delete task; }
}

/**
 * Waits for the thread to finish.
 */
void SearchThread::join() {
    pthread_join(handle, nullptr);
    running = false;
}

/**
 * Clears every thread's history tables for a new game.
 */
void clearSearch() {
    for (auto &worker : workers) worker->clearHistory();
}
