#include "position.h"

#include <cstring>
#include <sstream>

int Position::nonPawnMaterial(int c) const {
    return SEE_VALUE[KNIGHT] * popcnt(bb[c][KNIGHT]) + SEE_VALUE[BISHOP] * popcnt(bb[c][BISHOP]) + SEE_VALUE[ROOK] * popcnt(bb[c][ROOK]) +
           SEE_VALUE[QUEEN] * popcnt(bb[c][QUEEN]);
}

/**
 * Places a piece and updates bitboards, hash and incremental eval.
 * @param sq (int) target square
 * @param piece (int) piece index, type + 6 * color
 */
void Position::addPiece(int sq, int piece) {
    int c = piece / 6, type = piece % 6;
    bb[c][type] |= bit(sq); occ[c] |= bit(sq); board[sq] = piece; key ^= ZOBRIST_PIECE[piece][sq];
    if (type == PAWN) pawnKey ^= ZOBRIST_PIECE[piece][sq];
    mg[c] += PST_MG[c][type][sq]; eg[c] += PST_EG[c][type][sq]; phase += PHASE_WEIGHT[type];
}

/**
 * Removes the piece on a square and updates bitboards, hash and incremental eval.
 * @param sq (int) occupied square
 */
void Position::removePiece(int sq) {
    int piece = board[sq], c = piece / 6, type = piece % 6;
    bb[c][type] &= ~bit(sq); occ[c] &= ~bit(sq); board[sq] = EMPTY; key ^= ZOBRIST_PIECE[piece][sq];
    if (type == PAWN) pawnKey ^= ZOBRIST_PIECE[piece][sq];
    mg[c] -= PST_MG[c][type][sq]; eg[c] -= PST_EG[c][type][sq]; phase -= PHASE_WEIGHT[type];
}

/**
 * Tests whether a side attacks a square, stopping at the first attacker found.
 * @param sq (int) square to test
 * @param by (int) attacking color
 * @return (bool) true when attacked
 */
bool Position::attacked(int sq, int by) const {
    U64 occupied = all();
    return (PAWN_ATTACKS[by ^ 1][sq] & bb[by][PAWN]) || (KNIGHT_ATTACKS[sq] & bb[by][KNIGHT]) || (KING_ATTACKS[sq] & bb[by][KING]) ||
           (bishopAttacks(sq, occupied) & (bb[by][BISHOP] | bb[by][QUEEN])) || (rookAttacks(sq, occupied) & (bb[by][ROOK] | bb[by][QUEEN]));
}

/**
 * Lists pieces of both colors attacking a square under a given occupancy.
 * @param sq (int) target square
 * @param occupied (U64) occupancy
 * @return (U64) attacker squares
 */
U64 Position::attackersTo(int sq, U64 occupied) const {
    return (PAWN_ATTACKS[BLACK][sq] & bb[WHITE][PAWN]) | (PAWN_ATTACKS[WHITE][sq] & bb[BLACK][PAWN]) |
           (KNIGHT_ATTACKS[sq] & (bb[WHITE][KNIGHT] | bb[BLACK][KNIGHT])) | (KING_ATTACKS[sq] & (bb[WHITE][KING] | bb[BLACK][KING])) |
           (bishopAttacks(sq, occupied) & (bb[WHITE][BISHOP] | bb[BLACK][BISHOP] | bb[WHITE][QUEEN] | bb[BLACK][QUEEN])) |
           (rookAttacks(sq, occupied) & (bb[WHITE][ROOK] | bb[BLACK][ROOK] | bb[WHITE][QUEEN] | bb[BLACK][QUEEN]));
}

/**
 * Static exchange evaluation by swap list: whether a move nets at least threshold once both sides recapture with their cheapest pieces.
 * @param m (Move) move to test
 * @param threshold (int) minimum gain in centipawns
 * @return (bool) true when the exchange reaches the threshold
 */
bool Position::see(Move m, int threshold) const {
    if (moveFlag(m) != F_NONE || movePromo(m)) return threshold <= 0;
    int to = moveTo(m), gain[40], depth = 0, onTarget = SEE_VALUE[board[moveFrom(m)] % 6], toMove = side ^ 1;
    gain[0] = board[to] == EMPTY ? 0 : SEE_VALUE[board[to] % 6];
    U64 occupied = all() ^ bit(moveFrom(m)), attackers = attackersTo(to, occupied) & occupied;
    U64 diag = bb[WHITE][BISHOP] | bb[BLACK][BISHOP] | bb[WHITE][QUEEN] | bb[BLACK][QUEEN];
    U64 orth = bb[WHITE][ROOK] | bb[BLACK][ROOK] | bb[WHITE][QUEEN] | bb[BLACK][QUEEN];
    for (U64 mine; (mine = attackers & occ[toMove]); toMove ^= 1) {
        int type = PAWN;
        while (!(mine & bb[toMove][type])) type++;
        if (type == KING && (attackers & occ[toMove ^ 1])) break;
        depth++;
        gain[depth] = onTarget - gain[depth - 1];
        onTarget = SEE_VALUE[type];
        occupied ^= bit(lsb(mine & bb[toMove][type]));
        if (type == PAWN || type == BISHOP || type == QUEEN) attackers |= bishopAttacks(to, occupied) & diag;
        if (type == ROOK || type == QUEEN) attackers |= rookAttacks(to, occupied) & orth;
        attackers &= occupied;
    }
    for (; depth > 0; depth--) gain[depth - 1] = std::min(gain[depth - 1], -gain[depth]);
    return gain[0] >= threshold;
}

/**
 * Loads a position from FEN.
 * @param fen (const std::string&) FEN string
 */
void Position::setFen(const std::string &fen) {
    memset(this, 0, sizeof(*this));
    for (auto &square : board) square = EMPTY;
    std::istringstream ss(fen);
    std::string placement, toMove, castling, epText;
    ss >> placement >> toMove >> castling >> epText >> halfmoves;
    int r = 7, f = 0;
    const std::string pieces = "PNBRQKpnbrqk";
    for (char symbol : placement) {
        if (symbol == '/') { r--; f = 0; }
        else if (isdigit(symbol)) f += symbol - '0';
        else { addPiece(r * 8 + f, (int)pieces.find(symbol)); f++; }
    }
    side = toMove == "b" ? BLACK : WHITE;
    for (char symbol : castling) castle |= symbol == 'K' ? 1 : symbol == 'Q' ? 2 : symbol == 'k' ? 4 : symbol == 'q' ? 8 : 0;
    epSquare = (epText.size() == 2) ? (epText[1] - '1') * 8 + (epText[0] - 'a') : -1;
    key ^= ZOBRIST_CASTLE[castle];
    if (epSquare >= 0) key ^= ZOBRIST_EP[epSquare & 7];
    if (side) key ^= ZOBRIST_SIDE;
}

/**
 * Plays a pseudo-legal move in place.
 * @param m (Move) move to play
 * @return (bool) false when the move leaves the mover's king in check
 */
bool Position::make(Move m) {
    int from = moveFrom(m), to = moveTo(m), promo = movePromo(m), flag = moveFlag(m);
    int us = side, type = board[from] % 6;
    if (epSquare >= 0) { key ^= ZOBRIST_EP[epSquare & 7]; epSquare = -1; }
    halfmoves++;
    if (flag == F_EP) removePiece(to + (us == WHITE ? -8 : 8));
    else if (board[to] != EMPTY) { removePiece(to); halfmoves = 0; }
    movePiece(from, to);
    if (type == PAWN) {
        halfmoves = 0;
        if (promo) { removePiece(to); addPiece(to, promo + 6 * us); }
        if (flag == F_DOUBLE) { epSquare = (from + to) / 2; key ^= ZOBRIST_EP[epSquare & 7]; }
    }
    if (flag == F_CASTLE) to > from ? movePiece(to + 1, to - 1) : movePiece(to - 2, to + 1);
    key ^= ZOBRIST_CASTLE[castle];
    castle &= CASTLE_MASK[from] & CASTLE_MASK[to];
    key ^= ZOBRIST_CASTLE[castle];
    side ^= 1; key ^= ZOBRIST_SIDE;
    return !attacked(lsb(bb[us][KING]), us ^ 1);
}

/**
 * Passes the turn without moving, for null-move pruning.
 */
void Position::makeNull() {
    if (epSquare >= 0) { key ^= ZOBRIST_EP[epSquare & 7]; epSquare = -1; }
    side ^= 1; key ^= ZOBRIST_SIDE; halfmoves = 0;
}

/**
 * Generates pseudo-legal moves for the side to move.
 * @param moves (MoveList&) list to append to
 * @param capsOnly (bool) only captures and queen promotions when true
 */
void Position::generate(MoveList &moves, bool capsOnly) const {
    int us = side, them = us ^ 1;
    U64 occupied = all(), enemy = occ[them], targets = capsOnly ? enemy : ~occ[us];
    int up = us == WHITE ? 8 : -8, promoRank = us == WHITE ? 7 : 0, startRank = us == WHITE ? 1 : 6;
    auto addPromos = [&](int from, int to) {
        moves.add(encodeMove(from, to, QUEEN));
        if (!capsOnly) { moves.add(encodeMove(from, to, KNIGHT)); moves.add(encodeMove(from, to, ROOK)); moves.add(encodeMove(from, to, BISHOP)); }
    };
    U64 pawns = bb[us][PAWN];
    while (pawns) {
        int f = poplsb(pawns), to = f + up;
        if (!(occupied & bit(to))) {
            if (to / 8 == promoRank) addPromos(f, to);
            else if (!capsOnly) {
                moves.add(encodeMove(f, to));
                if (f / 8 == startRank && !(occupied & bit(to + up))) moves.add(encodeMove(f, to + up, 0, F_DOUBLE));
            }
        }
        U64 attacks = PAWN_ATTACKS[us][f] & enemy;
        while (attacks) {
            int target = poplsb(attacks);
            if (target / 8 == promoRank) addPromos(f, target);
            else moves.add(encodeMove(f, target));
        }
        if (epSquare >= 0 && (PAWN_ATTACKS[us][f] & bit(epSquare))) moves.add(encodeMove(f, epSquare, 0, F_EP));
    }
    for (int type = KNIGHT; type <= KING; type++) {
        U64 pieces = bb[us][type];
        while (pieces) {
            int f = poplsb(pieces);
            U64 attacks = pieceAttacks(type, f, occupied) & targets;
            while (attacks) moves.add(encodeMove(f, poplsb(attacks)));
        }
    }
    if (capsOnly) return;
    int king = us == WHITE ? 4 : 60, back = king - 4;
    if ((castle & (1 << 2 * us)) && !(occupied & (0x60ULL << back)) && !attacked(king, them) && !attacked(king + 1, them)) moves.add(encodeMove(king, king + 2, 0, F_CASTLE));
    if ((castle & (2 << 2 * us)) && !(occupied & (0xEULL << back)) && !attacked(king, them) && !attacked(king - 1, them)) moves.add(encodeMove(king, king - 2, 0, F_CASTLE));
}

/**
 * Formats a move in UCI long algebraic notation.
 * @param m (Move) move, 0 for none
 * @return (std::string) e.g. "e2e4" or "e7e8q"
 */
std::string moveStr(Move m) {
    if (!m) return "0000";
    std::string text;
    text += char('a' + moveFrom(m) % 8); text += char('1' + moveFrom(m) / 8);
    text += char('a' + moveTo(m) % 8); text += char('1' + moveTo(m) / 8);
    if (movePromo(m)) text += " nbrq"[movePromo(m)];
    return text;
}

/**
 * Lists the legal moves of a position.
 * @param pos (const Position&) position
 * @return (MoveList) legal moves in generation order
 */
MoveList legalMoves(const Position &pos) {
    MoveList pseudo, legal;
    pos.generate(pseudo, false);
    for (int i = 0; i < pseudo.size; i++) {
        Position child = pos;
        if (child.make(pseudo.move[i])) legal.add(pseudo.move[i]);
    }
    return legal;
}

/**
 * Counts leaf nodes of the legal move tree.
 * @param pos (const Position&) root position
 * @param depth (int) depth, at least 1
 * @return (U64) leaf count
 */
U64 perft(const Position &pos, int depth) {
    MoveList moves = legalMoves(pos);
    if (depth == 1) return moves.size;
    U64 n = 0;
    for (int i = 0; i < moves.size; i++) {
        Position child = pos;
        child.make(moves.move[i]);
        n += perft(child, depth - 1);
    }
    return n;
}
