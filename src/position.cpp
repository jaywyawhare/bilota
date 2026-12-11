#include "position.h"

#include <cstring>
#include <sstream>

int Position::nonPawnMaterial(int color) const {
    return SEE_VALUE[KNIGHT] * popCount(pieceBB[color][KNIGHT]) + SEE_VALUE[BISHOP] * popCount(pieceBB[color][BISHOP]) + SEE_VALUE[ROOK] * popCount(pieceBB[color][ROOK]) +
           SEE_VALUE[QUEEN] * popCount(pieceBB[color][QUEEN]);
}

/**
 * Places a piece and updates bitboards, hash and incremental eval.
 * @param sq (int) target square
 * @param piece (int) piece index, type + 6 * color
 */
void Position::addPiece(int sq, int piece) {
    int color = piece / 6, type = piece % 6;
    pieceBB[color][type] |= squareBit(sq); colorBB[color] |= squareBit(sq); board[sq] = piece; key ^= ZOBRIST_PIECE[piece][sq];
    if (type == PAWN) pawnKey ^= ZOBRIST_PIECE[piece][sq];
    else nonPawnKey[color] ^= ZOBRIST_PIECE[piece][sq];
    if (type != PAWN) pieceKey[type >= ROOK && type != KING] ^= ZOBRIST_PIECE[piece][sq];
    if (type == KING) pieceKey[1] ^= ZOBRIST_PIECE[piece][sq];
    pstMg[color] += PST_MG[color][type][sq]; pstEg[color] += PST_EG[color][type][sq]; phase += PHASE_WEIGHT[type];
    added[addCount++] = piece * 64 + sq;
    if (addCount == 4) applyFeatures();
}

/**
 * Removes the piece on a square and updates bitboards, hash and incremental eval.
 * @param sq (int) occupied square
 */
void Position::removePiece(int sq) {
    int piece = board[sq], color = piece / 6, type = piece % 6;
    pieceBB[color][type] &= ~squareBit(sq); colorBB[color] &= ~squareBit(sq); board[sq] = EMPTY; key ^= ZOBRIST_PIECE[piece][sq];
    if (type == PAWN) pawnKey ^= ZOBRIST_PIECE[piece][sq];
    else nonPawnKey[color] ^= ZOBRIST_PIECE[piece][sq];
    if (type != PAWN) pieceKey[type >= ROOK && type != KING] ^= ZOBRIST_PIECE[piece][sq];
    if (type == KING) pieceKey[1] ^= ZOBRIST_PIECE[piece][sq];
    pstMg[color] -= PST_MG[color][type][sq]; pstEg[color] -= PST_EG[color][type][sq]; phase -= PHASE_WEIGHT[type];
    uint16_t feature = piece * 64 + sq, *match = std::find(added, added + addCount, feature);
    if (match != added + addCount) *match = added[--addCount];
    else removed[removeCount++] = feature;
}

/**
 * Tests whether a side attacks a square, stopping at the first attacker found.
 * @param sq (int) square to test
 * @param byColor (int) attacking color
 * @return (bool) true when attacked
 */
bool Position::attacked(int sq, int byColor) const {
    U64 occupied = allPieces();
    return (PAWN_ATTACKS[byColor ^ 1][sq] & pieceBB[byColor][PAWN]) || (KNIGHT_ATTACKS[sq] & pieceBB[byColor][KNIGHT]) || (KING_ATTACKS[sq] & pieceBB[byColor][KING]) ||
           (bishopAttacks(sq, occupied) & (pieceBB[byColor][BISHOP] | pieceBB[byColor][QUEEN])) || (rookAttacks(sq, occupied) & (pieceBB[byColor][ROOK] | pieceBB[byColor][QUEEN]));
}

/**
 * Lists pieces of both colors attacking a square under a given occupancy.
 * @param sq (int) target square
 * @param occupied (U64) occupancy
 * @return (U64) attacker squares
 */
U64 Position::attackersTo(int sq, U64 occupied) const {
    return (PAWN_ATTACKS[BLACK][sq] & pieceBB[WHITE][PAWN]) | (PAWN_ATTACKS[WHITE][sq] & pieceBB[BLACK][PAWN]) |
           (KNIGHT_ATTACKS[sq] & (pieceBB[WHITE][KNIGHT] | pieceBB[BLACK][KNIGHT])) | (KING_ATTACKS[sq] & (pieceBB[WHITE][KING] | pieceBB[BLACK][KING])) |
           (bishopAttacks(sq, occupied) & (pieceBB[WHITE][BISHOP] | pieceBB[BLACK][BISHOP] | pieceBB[WHITE][QUEEN] | pieceBB[BLACK][QUEEN])) |
           (rookAttacks(sq, occupied) & (pieceBB[WHITE][ROOK] | pieceBB[BLACK][ROOK] | pieceBB[WHITE][QUEEN] | pieceBB[BLACK][QUEEN]));
}

/**
 * Static exchange evaluation by swap list: whether a move nets at least threshold once both sides recapture with their cheapest pieces.
 * @param move (Move) move to test
 * @param threshold (int) minimum gain in centipawns
 * @return (bool) true when the exchange reaches the threshold
 */
bool Position::see(Move move, int threshold) const {
    if (moveFlag(move) != FLAG_NONE || movePromo(move)) return threshold <= 0;
    int to = moveTo(move), gain[40], depth = 0, onTarget = SEE_VALUE[board[moveFrom(move)] % 6], toMove = side ^ 1;
    gain[0] = board[to] == EMPTY ? 0 : SEE_VALUE[board[to] % 6];
    if (gain[0] < threshold) return false;
    if (gain[0] - onTarget >= threshold) return true;
    U64 occupied = allPieces() ^ squareBit(moveFrom(move)), attackers = attackersTo(to, occupied) & occupied;
    U64 diagonalSliders = pieceBB[WHITE][BISHOP] | pieceBB[BLACK][BISHOP] | pieceBB[WHITE][QUEEN] | pieceBB[BLACK][QUEEN];
    U64 orthogonalSliders = pieceBB[WHITE][ROOK] | pieceBB[BLACK][ROOK] | pieceBB[WHITE][QUEEN] | pieceBB[BLACK][QUEEN];
    for (U64 ourAttackers; (ourAttackers = attackers & colorBB[toMove]); toMove ^= 1) {
        int type = PAWN;
        while (!(ourAttackers & pieceBB[toMove][type])) type++;
        if (type == KING && (attackers & colorBB[toMove ^ 1])) break;
        depth++;
        gain[depth] = onTarget - gain[depth - 1];
        onTarget = SEE_VALUE[type];
        occupied ^= squareBit(lsb(ourAttackers & pieceBB[toMove][type]));
        if (type == PAWN || type == BISHOP || type == QUEEN) attackers |= bishopAttacks(to, occupied) & diagonalSliders;
        if (type == ROOK || type == QUEEN) attackers |= rookAttacks(to, occupied) & orthogonalSliders;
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
    nnueReset(accumulator);
    std::istringstream fields(fen);
    std::string placement, toMove, castling, epText;
    fields >> placement >> toMove >> castling >> epText >> halfmoves;
    int rank = 7, file = 0;
    const std::string pieces = "PNBRQKpnbrqk";
    for (char symbol : placement) {
        if (symbol == '/') { rank--; file = 0; }
        else if (isdigit(symbol)) file += symbol - '0';
        else { addPiece(rank * 8 + file, (int)pieces.find(symbol)); file++; }
    }
    side = toMove == "b" ? BLACK : WHITE;
    for (char symbol : castling) castleRights |= symbol == 'K' ? 1 : symbol == 'Q' ? 2 : symbol == 'k' ? 4 : symbol == 'q' ? 8 : 0;
    epSquare = (epText.size() == 2) ? (epText[1] - '1') * 8 + (epText[0] - 'a') : -1;
    key ^= ZOBRIST_CASTLE[castleRights];
    if (epSquare >= 0) key ^= ZOBRIST_EP[epSquare & 7];
    if (side) key ^= ZOBRIST_SIDE;
    applyFeatures();
}

/**
 * Plays a pseudo-legal move in place.
 * @param move (Move) move to play
 * @return (bool) false when the move leaves the mover's king in check
 */
bool Position::make(Move move) {
    int from = moveFrom(move), to = moveTo(move), promo = movePromo(move), flag = moveFlag(move);
    int us = side, type = board[from] % 6;
    if (epSquare >= 0) { key ^= ZOBRIST_EP[epSquare & 7]; epSquare = -1; }
    halfmoves++;
    if (flag == FLAG_EN_PASSANT) removePiece(to + (us == WHITE ? -8 : 8));
    else if (board[to] != EMPTY) { removePiece(to); halfmoves = 0; }
    movePiece(from, to);
    if (type == PAWN) {
        halfmoves = 0;
        if (promo) { removePiece(to); addPiece(to, promo + 6 * us); }
        if (flag == FLAG_DOUBLE_PUSH) { epSquare = (from + to) / 2; key ^= ZOBRIST_EP[epSquare & 7]; }
    }
    if (flag == FLAG_CASTLE) to > from ? movePiece(to + 1, to - 1) : movePiece(to - 2, to + 1);
    key ^= ZOBRIST_CASTLE[castleRights];
    castleRights &= CASTLE_MASK[from] & CASTLE_MASK[to];
    key ^= ZOBRIST_CASTLE[castleRights];
    side ^= 1; key ^= ZOBRIST_SIDE;
    applyFeatures();
    return !attacked(lsb(pieceBB[us][KING]), us ^ 1);
}

/**
 * Passes the turn without moving, for null-move pruning.
 */
void Position::makeNullMove() {
    if (epSquare >= 0) { key ^= ZOBRIST_EP[epSquare & 7]; epSquare = -1; }
    side ^= 1; key ^= ZOBRIST_SIDE; halfmoves = 0;
}

/**
 * Generates pseudo-legal moves for the side to move.
 * @param moves (MoveList&) list to append to
 * @param capturesOnly (bool) only captures and queen promotions when true
 */
void Position::generate(MoveList &moves, bool capturesOnly) const {
    int us = side, them = us ^ 1;
    U64 occupied = allPieces(), enemy = colorBB[them], targets = capturesOnly ? enemy : ~colorBB[us];
    int forward = us == WHITE ? 8 : -8, promoRank = us == WHITE ? 7 : 0, startRank = us == WHITE ? 1 : 6;
    auto addPromotions = [&](int from, int to) {
        moves.add(encodeMove(from, to, QUEEN));
        if (!capturesOnly) { moves.add(encodeMove(from, to, KNIGHT)); moves.add(encodeMove(from, to, ROOK)); moves.add(encodeMove(from, to, BISHOP)); }
    };
    U64 pawns = pieceBB[us][PAWN];
    while (pawns) {
        int from = popLowest(pawns), to = from + forward;
        if (!(occupied & squareBit(to))) {
            if (to / 8 == promoRank) addPromotions(from, to);
            else if (!capturesOnly) {
                moves.add(encodeMove(from, to));
                if (from / 8 == startRank && !(occupied & squareBit(to + forward))) moves.add(encodeMove(from, to + forward, 0, FLAG_DOUBLE_PUSH));
            }
        }
        U64 attacks = PAWN_ATTACKS[us][from] & enemy;
        while (attacks) {
            int target = popLowest(attacks);
            if (target / 8 == promoRank) addPromotions(from, target);
            else moves.add(encodeMove(from, target));
        }
        if (epSquare >= 0 && (PAWN_ATTACKS[us][from] & squareBit(epSquare))) moves.add(encodeMove(from, epSquare, 0, FLAG_EN_PASSANT));
    }
    for (int type = KNIGHT; type <= KING; type++) {
        U64 pieces = pieceBB[us][type];
        while (pieces) {
            int from = popLowest(pieces);
            U64 attacks = pieceAttacks(type, from, occupied) & targets;
            while (attacks) moves.add(encodeMove(from, popLowest(attacks)));
        }
    }
    if (capturesOnly) return;
    int king = us == WHITE ? 4 : 60, rankBase = king - 4;
    if ((castleRights & (1 << 2 * us)) && !(occupied & (0x60ULL << rankBase)) && !attacked(king, them) && !attacked(king + 1, them)) moves.add(encodeMove(king, king + 2, 0, FLAG_CASTLE));
    if ((castleRights & (2 << 2 * us)) && !(occupied & (0xEULL << rankBase)) && !attacked(king, them) && !attacked(king - 1, them)) moves.add(encodeMove(king, king - 2, 0, FLAG_CASTLE));
}

/**
 * Formats a move in UCI long algebraic notation.
 * @param move (Move) move, 0 for none
 * @return (std::string) e.g. "e2e4" or "e7e8q"
 */
std::string moveToUci(Move move) {
    if (!move) return "0000";
    std::string text;
    text += char('a' + moveFrom(move) % 8); text += char('1' + moveFrom(move) / 8);
    text += char('a' + moveTo(move) % 8); text += char('1' + moveTo(move) / 8);
    if (movePromo(move)) text += " nbrq"[movePromo(move)];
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
        if (child.make(pseudo.list[i])) legal.add(pseudo.list[i]);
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
    U64 nodes = 0;
    for (int i = 0; i < moves.size; i++) {
        Position child = pos;
        child.make(moves.list[i]);
        nodes += perft(child, depth - 1);
    }
    return nodes;
}
