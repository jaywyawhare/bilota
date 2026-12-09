#include "search.h"

#include <cmath>
#include <cstring>
#include <iostream>
#include <memory>
#include <thread>
#include <type_traits>
#include <vector>

#include "eval.h"
#include "tt.h"

std::atomic<bool> stopFlag{false};
static Clock::time_point startTime;
static long long softLimit = 0, hardLimit = 0;
long long moveOverhead = 50;
static int maxDepth = MAXPLY - 1;
bool infiniteSearch = false, silent = false;
static bool scaleTime = false;

/**
 * Milliseconds elapsed since a time point, at least 1.
 * @param start (Clock::time_point) start
 * @return (long long) elapsed milliseconds
 */
long long msSince(Clock::time_point start) {
    return std::max<long long>(1, std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - start).count());
}

/**
 * Starts the clock and sets the limits for the next search.
 * @param depth (int) maximum depth
 * @param soft (long long) ms after which no new iteration starts, 0 for none
 * @param hard (long long) ms after which the search aborts, 0 for none
 * @param infinite (bool) hold bestmove until stop
 * @param scale (bool) let move stability, score drops and node share stretch or shrink the soft limit
 */
void setLimits(int depth, long long soft, long long hard, bool infinite, bool scale) {
    startTime = Clock::now();
    stopFlag = false;
    maxDepth = std::min(depth, MAXPLY - 1);
    softLimit = soft;
    hardLimit = hard;
    infiniteSearch = infinite;
    scaleTime = scale;
}

Tunable TUNE[NTUNE] = {
    {"Razor", 250, 50, 600}, {"RfpDepth", 7, 3, 12}, {"RfpMargin", 80, 30, 200}, {"NmpDiv", 200, 80, 400},
    {"ProbcutMargin", 200, 80, 400}, {"HistPrune", 4096, 1024, 16384}, {"LmpBase", 3, 1, 8}, {"FutBase", 100, 0, 300},
    {"FutMargin", 100, 40, 250}, {"SeeQuiet", 50, 10, 150}, {"SeeNoisy", 100, 30, 250}, {"Singular", 2, 1, 5},
    {"LmrBase", 75, 0, 200}, {"LmrDiv", 225, 120, 400}, {"LmrHist", 12288, 4096, 32768}, {"Bonus", 16, 4, 40},
    {"BonusMax", 1600, 400, 4000}, {"Malus", 20, 4, 40}, {"MalusLin", 32, 0, 128}, {"MalusMax", 2000, 400, 4000},
    {"Aspiration", 25, 8, 60}, {"QsDelta", 200, 50, 400}};
static int tuned(int i) { return TUNE[i].value; }

static int LMR[64][64];
/**
 * Precomputes late-move reductions by depth and move number from the LmrBase and LmrDiv tunables.
 */
void initLMR() {
    for (int depth = 1; depth < 64; depth++)
        for (int m = 1; m < 64; m++) LMR[depth][m] = (int)(tuned(T_LMR_BASE) / 100.0 + std::log(depth) * std::log(m) / (tuned(T_LMR_DIV) / 100.0));
}

/**
 * Halves every entry of a possibly nested array, aging history between searches.
 * @param table (T(&)[N]) array to halve in place
 */
template <typename T, size_t N> static void halve(T (&table)[N]) {
    for (auto &entry : table)
        if constexpr (std::is_arithmetic_v<T>) entry /= 2;
        else halve(entry);
}

constexpr int CORR_SIZE = 1 << 14, CORR_GRAIN = 256, CORR_MAX = CORR_GRAIN * 32;

struct Searcher {
    int id = 0;
    Position root;
    U64 keyHistory[1024 + MAXPLY];
    int keyCount = 0;
    Move killers[MAXPLY][2];
    Move excluded[MAXPLY];
    int butterfly[2][64][64];
    int16_t contHist[12][64][12][64];
    int16_t capHist[12][64][6];
    int evalStack[MAXPLY + 2];
    int stackPiece[MAXPLY + 2], stackSquare[MAXPLY + 2];
    Move pvTable[MAXPLY][MAXPLY];
    int pvLen[MAXPLY];
    std::atomic<U64> nodes{0};
    U64 rootNodes[64][64];
    PawnEntry pawnTable[PAWN_TABLE];
    int correction[2][CORR_SIZE];

    void clearHistory() { memset(butterfly, 0, sizeof(butterfly)); memset(contHist, 0, sizeof(contHist)); memset(capHist, 0, sizeof(capHist)); memset(correction, 0, sizeof(correction)); }
    void push(const Position &child, int piece, int to, int ply) { keyHistory[keyCount++] = child.key; stackPiece[ply + 2] = piece; stackSquare[ply + 2] = to; }
    int16_t (*contHistAt(int idx))[64] { return stackPiece[idx] == EMPTY ? nullptr : contHist[stackPiece[idx]][stackSquare[idx]]; }
    /**
     * History score of a quiet move: butterfly plus one- and two-ply continuation history.
     * @param pos (const Position&) position
     * @param m (Move) quiet move
     * @param ply (int) distance from root
     * @return (int) combined history
     */
    int quietScore(const Position &pos, Move m, int ply) {
        int piece = pos.board[moveFrom(m)], to = moveTo(m), score = butterfly[pos.side][moveFrom(m)][to];
        if (auto c = contHistAt(ply + 1)) score += c[piece][to];
        if (auto c = contHistAt(ply)) score += c[piece][to];
        return score;
    }
    /**
     * Static eval adjusted by the pawn-structure correction history.
     * @param pos (const Position&) position
     * @param raw (int) uncorrected eval
     * @return (int) corrected eval, kept out of the mate range
     */
    int corrected(const Position &pos, int raw) {
        return std::clamp(raw + correction[pos.side][pos.pawnKey & (CORR_SIZE - 1)] / CORR_GRAIN, -MATE_BOUND + 1, MATE_BOUND - 1);
    }
    /**
     * Moves the correction entry toward the gap between search result and static eval.
     * @param pos (const Position&) position
     * @param diff (int) search score minus corrected static eval
     * @param depth (int) search depth, the update weight
     */
    void updateCorrection(const Position &pos, int diff, int depth) {
        int &entry = correction[pos.side][pos.pawnKey & (CORR_SIZE - 1)], weight = std::min(depth + 1, 16);
        entry = std::clamp((entry * (256 - weight) + diff * CORR_GRAIN * weight) / 256, -CORR_MAX, CORR_MAX);
    }
    /**
     * Applies a bonus or malus to the capture history of a capture.
     * @param pos (const Position&) position
     * @param m (Move) capture
     * @param amount (int) signed bonus
     */
    void updateCapture(const Position &pos, Move m, int amount) {
        int16_t &h = capHist[pos.board[moveFrom(m)]][moveTo(m)][pos.captured(m)];
        h += amount - h * std::abs(amount) / 16384;
    }
    /**
     * Applies a bonus or malus to every history table a quiet move feeds.
     * @param pos (const Position&) position
     * @param m (Move) quiet move
     * @param ply (int) distance from root
     * @param amount (int) signed bonus
     */
    void updateQuiet(const Position &pos, Move m, int ply, int amount) {
        auto applyGravity = [amount](auto &h) { h += amount - h * std::abs(amount) / 16384; };
        int piece = pos.board[moveFrom(m)], to = moveTo(m);
        applyGravity(butterfly[pos.side][moveFrom(m)][to]);
        if (auto c = contHistAt(ply + 1)) applyGravity(c[piece][to]);
        if (auto c = contHistAt(ply)) applyGravity(c[piece][to]);
    }

    /**
     * Detects a repetition since the last irreversible move.
     * @param pos (const Position&) current position, whose key is keys[nkeys - 1]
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
        U64 n = nodes.load(std::memory_order_relaxed) + 1;
        nodes.store(n, std::memory_order_relaxed);
        if (id == 0 && (n & 2047) == 0 && hardLimit && msSince(startTime) >= hardLimit) stopFlag = true;
    }

    /**
     * Assigns ordering scores: TT move, winning captures by victim and capture history, queen promotions, killers, history, losing captures.
     * @param pos (const Position&) position
     * @param moves (MoveList&) moves to score
     * @param ttMove (Move) move from the transposition table
     * @param ply (int) distance from root
     */
    void scoreMoves(const Position &pos, MoveList &moves, Move ttMove, int ply) {
        for (int i = 0; i < moves.size; i++) {
            Move m = moves.move[i];
            int victim = pos.captured(m);
            if (m == ttMove) moves.score[i] = 10000000;
            else if (victim >= 0) moves.score[i] = (pos.see(m, 0) ? 1000000 : -1000000) + victim * 2048 + capHist[pos.board[moveFrom(m)]][moveTo(m)][victim] / 8;
            else if (movePromo(m) == QUEEN) moves.score[i] = 950000;
            else if (m == killers[ply][0]) moves.score[i] = 900000;
            else if (m == killers[ply][1]) moves.score[i] = 890000;
            else moves.score[i] = quietScore(pos, m, ply);
        }
    }
    /**
     * Moves the best-scored remaining move into slot i.
     * @param moves (MoveList&) scored moves
     * @param i (int) next slot
     * @return (Move) the selected move
     */
    static Move pickNext(MoveList &moves, int i) {
        int best = i;
        for (int j = i + 1; j < moves.size; j++) if (moves.score[j] > moves.score[best]) best = j;
        std::swap(moves.move[i], moves.move[best]); std::swap(moves.score[i], moves.score[best]);
        return moves.move[i];
    }
    static int toTT(int score, int ply) { return score >= MATE_BOUND ? score + ply : score <= -MATE_BOUND ? score - ply : score; }
    static int fromTT(int score, int ply) { return score >= MATE_BOUND ? score - ply : score <= -MATE_BOUND ? score + ply : score; }
    /**
     * Whether a stored bound proves the score outside the window.
     * @param flag (int) bound type
     * @param score (int) stored score
     * @param alpha (int) lower bound
     * @param beta (int) upper bound
     * @return (bool) true when the entry cuts
     */
    static bool ttCuts(int flag, int score, int alpha, int beta) {
        return flag == TT_EXACT || (flag == TT_LOWER && score >= beta) || (flag == TT_UPPER && score <= alpha);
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
        if (ply >= MAXPLY - 1) return evaluate(pos, pawnTable);
        Move ttMove = 0; int ttScore, ttDepth, ttFlag, ttEval;
        bool hit = tt.probe(pos.key, ttMove, ttScore, ttDepth, ttFlag, ttEval);
        if (hit) {
            ttScore = fromTT(ttScore, ply);
            if (ttCuts(ttFlag, ttScore, alpha, beta)) return ttScore;
        }
        bool inCheck = pos.inCheck();
        int stand = 0, best = -MATE + ply;
        if (!inCheck) {
            stand = best = corrected(pos, hit && ttEval > -INF ? ttEval : evaluate(pos, pawnTable));
            if (stand >= beta) return stand;
            if (stand > alpha) alpha = stand;
        }
        MoveList moves; pos.generate(moves, !inCheck);
        scoreMoves(pos, moves, ttMove, ply);
        for (int i = 0; i < moves.size; i++) {
            Move m = pickNext(moves, i);
            int victim = pos.captured(m);
            if (!inCheck && (moves.score[i] < 0 || (!movePromo(m) && victim >= 0 && stand + SEE_VALUE[victim] + tuned(T_QS_DELTA) <= alpha))) continue;
            Position child = pos;
            if (!child.make(m)) continue;
            int score = -qsearch(child, -beta, -alpha, ply + 1);
            if (stopFlag) return 0;
            if (score > best) {
                best = score;
                if (score > alpha) { alpha = score; if (score >= beta) break; }
            }
        }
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
        Position child = pos; child.makeNull();
        int nullReduction = 3 + depth / 4 + std::min(3, (staticEval - beta) / tuned(T_NMP_DIV));
        push(child, EMPTY, 0, ply);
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
        MoveList caps; pos.generate(caps, true);
        scoreMoves(pos, caps, ttMove, ply);
        for (int i = 0; i < caps.size; i++) {
            Move m = pickNext(caps, i);
            if (pos.captured(m) < 0 && !movePromo(m)) continue;
            if (!pos.see(m, probCutBeta - staticEval)) continue;
            Position child = pos;
            if (!child.make(m)) continue;
            push(child, pos.board[moveFrom(m)], moveTo(m), ply);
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
     * @param child (const Position&) position after the move
     * @param m (Move) the move
     * @param depth (int) remaining depth
     * @param legal (int) move number
     * @param ply (int) distance from root
     * @param historyScore (int) the move's history score
     * @param pvNode (bool) node is on the principal variation
     * @param improving (bool) static eval rose since two plies ago
     * @return (int) plies to reduce
     */
    int lmrReduction(const Position &child, Move m, int depth, int legal, int ply, int historyScore, bool pvNode, bool improving) {
        int reduction = LMR[std::min(depth, 63)][std::min(legal, 63)];
        if (pvNode) reduction--;
        if (!improving) reduction++;
        if (child.inCheck()) reduction--;
        if (m == killers[ply][0] || m == killers[ply][1]) reduction--;
        return reduction - historyScore / tuned(T_LMR_HIST);
    }
    /**
     * Rewards the move that caused a beta cutoff and penalizes the moves tried before it.
     * @param pos (const Position&) position
     * @param m (Move) cutoff move
     * @param quiet (bool) the cutoff move is quiet
     * @param quiets (const Move*) quiet moves tried, including m when quiet
     * @param quietCount (int) number of quiets
     * @param caps (const Move*) captures tried, including m when a capture
     * @param captureCount (int) number of captures
     * @param depth (int) remaining depth
     * @param ply (int) distance from root
     */
    void onCutoff(const Position &pos, Move m, bool quiet, const Move *quiets, int quietCount, const Move *caps, int captureCount, int depth, int ply) {
        int bonus = std::min(depth * depth * tuned(T_BONUS), tuned(T_BONUS_MAX));
        int malus = std::min(depth * depth * tuned(T_MALUS) + tuned(T_MALUS_LIN) * depth, tuned(T_MALUS_MAX));
        if (quiet) {
            if (killers[ply][0] != m) { killers[ply][1] = killers[ply][0]; killers[ply][0] = m; }
            for (int j = 0; j < quietCount; j++) updateQuiet(pos, quiets[j], ply, quiets[j] == m ? bonus : -malus);
        }
        for (int j = 0; j < captureCount; j++) updateCapture(pos, caps[j], caps[j] == m ? bonus : -malus);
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
        pvLen[ply] = ply;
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
        if (ply >= MAXPLY - 1) return evaluate(pos, pawnTable);

        Move excludedMove = excluded[ply], ttMove = 0;
        int ttScore = 0, ttDepth = 0, ttFlag = TT_NONE, ttEval = -INF;
        bool hit = !excludedMove && tt.probe(pos.key, ttMove, ttScore, ttDepth, ttFlag, ttEval);
        if (hit) ttScore = fromTT(ttScore, ply);
        if (hit && !pvNode && ttDepth >= depth && ttCuts(ttFlag, ttScore, alpha, beta)) return ttScore;

        int rawEval = inCheck ? -INF : hit && ttEval > -INF ? ttEval : evaluate(pos, pawnTable);
        int staticEval = inCheck ? -INF : corrected(pos, rawEval);
        evalStack[ply] = staticEval;
        int prevEval = ply >= 2 ? evalStack[ply - 2] : -INF;
        if (prevEval == -INF && ply >= 4) prevEval = evalStack[ply - 4];
        bool improving = !inCheck && (prevEval == -INF || staticEval > prevEval);
        if (!pvNode && !inCheck && !excludedMove) {
            if (depth <= 3 && staticEval + tuned(T_RAZOR) * depth <= alpha) {
                int score = qsearch(pos, alpha, alpha + 1, ply);
                if (stopFlag) return 0;
                if (score <= alpha) return score;
            }
            if (depth <= tuned(T_RFP_DEPTH) && staticEval - tuned(T_RFP_MARGIN) * (depth - improving) >= beta && std::abs(beta) < MATE_BOUND) return staticEval;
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

        MoveList moves; pos.generate(moves, false);
        scoreMoves(pos, moves, ttMove, ply);
        Move quiets[256], caps[256]; int quietCount = 0, captureCount = 0;
        int best = -INF, legal = 0, origAlpha = alpha;
        Move bestMove = 0;
        for (int i = 0; i < moves.size; i++) {
            Move m = pickNext(moves, i);
            if (m == excludedMove) continue;
            bool quiet = pos.captured(m) < 0 && !movePromo(m);
            int historyScore = quiet ? quietScore(pos, m, ply) : 0;
            if (!pvNode && !inCheck && legal && best > -MATE_BOUND) {
                if (quiet && depth <= 4 && historyScore < -tuned(T_HIST_PRUNE) * depth) continue;
                if (quiet && depth <= 8 && quietCount >= (tuned(T_LMP_BASE) + depth * depth) / (2 - improving)) continue;
                if (quiet && depth <= 6 && staticEval + tuned(T_FUT_BASE) + tuned(T_FUT_MARGIN) * depth <= alpha) continue;
                if (depth <= 8 && !pos.see(m, quiet ? -tuned(T_SEE_QUIET) * depth : -tuned(T_SEE_NOISY) * depth)) continue;
            }
            int extension = 0;
            if (ply && m == ttMove && !excludedMove && depth >= 8 && ttDepth >= depth - 3 && ttFlag != TT_UPPER && std::abs(ttScore) < MATE_BOUND) {
                int singularBeta = ttScore - tuned(T_SINGULAR) * depth;
                excluded[ply] = m;
                int score = negamax(pos, singularBeta - 1, singularBeta, (depth - 1) / 2, ply, false);
                excluded[ply] = 0;
                if (stopFlag) return 0;
                if (score < singularBeta) extension = 1;
                else if (singularBeta >= beta) return singularBeta;
            }
            Position child = pos;
            if (!child.make(m)) continue;
            legal++;
            U64 nodesBefore = nodes.load(std::memory_order_relaxed);
            push(child, pos.board[moveFrom(m)], moveTo(m), ply);
            int score, newDepth = depth - 1 + extension;
            if (legal == 1) score = -negamax(child, -beta, -alpha, newDepth, ply + 1, true);
            else {
                int reduction = depth >= 3 && quiet && !inCheck ? std::clamp(lmrReduction(child, m, depth, legal, ply, historyScore, pvNode, improving), 0, newDepth - 1) : 0;
                score = -negamax(child, -alpha - 1, -alpha, newDepth - reduction, ply + 1, true);
                if (score > alpha && reduction > 0) score = -negamax(child, -alpha - 1, -alpha, newDepth, ply + 1, true);
                if (score > alpha && score < beta) score = -negamax(child, -beta, -alpha, newDepth, ply + 1, true);
            }
            keyCount--;
            if (!ply) rootNodes[moveFrom(m)][moveTo(m)] += nodes.load(std::memory_order_relaxed) - nodesBefore;
            if (stopFlag) return 0;
            if (quiet) quiets[quietCount++] = m;
            else if (pos.captured(m) >= 0) caps[captureCount++] = m;
            if (score > best) {
                best = score;
                if (score > alpha) {
                    alpha = score; bestMove = m;
                    pvTable[ply][ply] = m;
                    for (int j = ply + 1; j < pvLen[ply + 1]; j++) pvTable[ply][j] = pvTable[ply + 1][j];
                    pvLen[ply] = pvLen[ply + 1];
                    if (score >= beta) {
                        onCutoff(pos, m, quiet, quiets, quietCount, caps, captureCount, depth, ply);
                        break;
                    }
                }
            }
        }
        if (!legal) return excludedMove ? alpha : inCheck ? -MATE + ply : 0;
        int flag = best >= beta ? TT_LOWER : alpha > origAlpha ? TT_EXACT : TT_UPPER;
        if (!excludedMove) tt.store(pos.key, bestMove, toTT(best, ply), rawEval, depth, flag);
        if (!inCheck && !excludedMove && (!bestMove || pos.captured(bestMove) < 0) && std::abs(best) < MATE_BOUND &&
            !(flag == TT_LOWER && best <= staticEval) && !(flag == TT_UPPER && best >= staticEval))
            updateCorrection(pos, best - staticEval, depth);
        return best;
    }

    /**
     * Soft-limit multiplier from best-move stability, score drop and the best move's share of nodes.
     * @param best (Move) best move of this iteration
     * @param prevBest (Move) best move of the previous iteration
     * @param score (int) score of this iteration
     * @param prevScore (int) score of the previous iteration
     * @param stability (int&) iterations the best move has held, updated
     * @return (double) multiplier, 1 when scaling is off
     */
    double timeScale(Move best, Move prevBest, int score, int prevScore, int &stability) {
        static const double STABILITY[5] = {2.5, 1.2, 0.9, 0.8, 0.75};
        stability = best == prevBest ? std::min(stability + 1, 4) : 0;
        if (!scaleTime) return 1.0;
        double drop = prevBest ? std::clamp(1.0 + (prevScore - score) / 100.0, 1.0, 1.5) : 1.0;
        double share = (double)rootNodes[moveFrom(best)][moveTo(best)] / std::max<U64>(1, nodes.load(std::memory_order_relaxed));
        return STABILITY[stability] * drop * std::max(0.5, (1.5 - share) * 1.35);
    }

    /**
     * Iterative deepening with aspiration windows; helper threads start at staggered depths.
     * @param main (bool) main thread, which reports and enforces the soft limit
     * @return (Move) best move of the last completed iteration
     */
    Move iterate(bool main) {
        nodes = 0;
        memset(killers, 0, sizeof(killers));
        memset(excluded, 0, sizeof(excluded));
        stackPiece[0] = stackPiece[1] = EMPTY;
        memset(rootNodes, 0, sizeof(rootNodes));
        halve(butterfly); halve(contHist); halve(capHist);
        Move best = 0, prevBest = 0;
        int score = 0, prevScore = 0, stability = 0;
        for (int depth = 1 + (id & 1); depth <= maxDepth; depth++) {
            int delta = tuned(T_ASPIRATION), alpha = -INF, beta = INF, result;
            if (depth >= 5) { alpha = std::max(-INF, score - delta); beta = std::min(INF, score + delta); }
            for (;;) {
                result = negamax(root, alpha, beta, depth, 0, true);
                if (stopFlag) break;
                if (result <= alpha) { beta = (alpha + beta) / 2; alpha = std::max(-INF, result - delta); }
                else if (result >= beta) beta = std::min(INF, result + delta);
                else break;
                delta += delta / 2;
            }
            if (stopFlag && best) break;
            if (!stopFlag || !best) { if (pvLen[0] > 0) best = pvTable[0][0]; score = result; }
            if (main && !silent) report(depth, score);
            if (stopFlag) break;
            if (main && softLimit && msSince(startTime) >= softLimit * timeScale(best, prevBest, score, prevScore, stability)) break;
            prevBest = best;
            prevScore = score;
        }
        return best;
    }

    void report(int depth, int score);
};

static std::vector<std::unique_ptr<Searcher>> workers;
int numThreads = 1;

/**
 * Sums nodes searched by all threads.
 * @return (U64) node count
 */
U64 totalNodes() {
    U64 n = 0;
    for (auto &worker : workers) n += worker->nodes.load(std::memory_order_relaxed);
    return n;
}

/**
 * Prints a UCI info line for a finished iteration.
 * @param depth (int) depth
 * @param score (int) score from the side to move's view
 */
void Searcher::report(int depth, int score) {
    U64 total = totalNodes();
    long long ms = msSince(startTime);
    std::cout << "info depth " << depth << " score ";
    if (std::abs(score) >= MATE_BOUND) std::cout << "mate " << (score > 0 ? (MATE - score + 1) / 2 : -(MATE + score) / 2);
    else std::cout << "cp " << score;
    std::cout << " nodes " << total << " nps " << total * 1000 / ms << " time " << ms << " hashfull " << tt.hashfull() << " pv";
    for (int i = 0; i < pvLen[0]; i++) std::cout << ' ' << moveStr(pvTable[0][i]);
    std::cout << std::endl;
}
/**
 * Grows or shrinks the worker pool to numThreads.
 */
static void ensureWorkers() {
    while ((int)workers.size() < numThreads) { workers.emplace_back(new Searcher()); workers.back()->id = (int)workers.size() - 1; workers.back()->clearHistory(); }
    workers.resize(numThreads);
}

/**
 * Runs a Lazy SMP search on a game position under the current limits.
 * @param game (const Game&) position and move history
 * @param print (bool) print the bestmove line
 * @return (Move) chosen move, a legal fallback when the search found none
 */
Move runSearch(const Game &game, bool print) {
    ensureWorkers();
    tt.age();
    for (auto &worker : workers) {
        worker->root = game.pos;
        worker->keyCount = 0;
        for (U64 key : game.history) worker->keyHistory[worker->keyCount++] = key;
    }
    std::vector<std::thread> helpers;
    for (int i = 1; i < numThreads; i++) helpers.emplace_back([i] { workers[i]->iterate(false); });
    Move best = workers[0]->iterate(true);
    while (infiniteSearch && !stopFlag) std::this_thread::sleep_for(std::chrono::milliseconds(1));
    stopFlag = true;
    for (auto &helper : helpers) helper.join();
    if (!best) {
        MoveList moves = legalMoves(game.pos);
        if (moves.size) best = moves.move[0];
    }
    if (print) std::cout << "bestmove " << moveStr(best) << std::endl;
    return best;
}

/**
 * Clears every thread's history tables for a new game.
 */
void clearSearch() {
    for (auto &worker : workers) worker->clearHistory();
}
