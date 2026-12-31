#pragma once

#include "memory.h"

constexpr int exchangeValue[] = {
    points(pawnWorth),
    points(knightWorth),
    points(bishopWorth),
    points(rookWorth),
    points(queenWorth),
    0,
    0,
};
constexpr int kingRisk = points(20000);

inline int prizeOf(const Board& board, Move move) {
    const int taken = exchangeValue[board.captured(move)];
    return move.kind() == Promotion ? taken + exchangeValue[move.promotion()] - exchangeValue[Pawn] : taken;
}

constexpr int riskOf(Piece piece) { return piece == King ? kingRisk : exchangeValue[piece]; }

inline Bitboard freeAttackers(const Board& board, int square, Color side, Bitboard occupied) {
    Bitboard attackers = board.attackers(square, side, occupied) & occupied;
    if (!attackers) return 0;

    const int king = board.king(side);
    Bitboard snipers = board.rays(king, !side) & occupied;
    while (snipers) {
        const int sniper = popLowest(snipers);
        const Bitboard shield = between[king][sniper] & occupied;
        if (std::popcount(shield) == 1 && !(line[king][sniper] & bit(square))) attackers &= ~shield;
    }
    return attackers;
}

inline bool regains(const Board& board, int square, Color side, Bitboard occupied, int victim, int limit) {
    if (limit < 0) return true;
    if (victim <= limit) return false;
    const Bitboard attackers = freeAttackers(board, square, side, occupied);
    if (!attackers) return false;

    int piece = Pawn;
    while (!(attackers & board.pieces[piece])) ++piece;
    occupied ^= bit(lowest(attackers & board.pieces[piece]));
    return !regains(board, square, !side, occupied, riskOf(Piece(piece)), victim - limit - 1);
}

inline bool earns(const Board& board, Move move, int target) {
    if (move.kind() == Castle) return target <= 0;

    const int from = move.from();
    const int to = move.to();
    Bitboard occupied = (board.occupied() ^ bit(from)) | bit(to);
    if (move.kind() == EnPassant) occupied ^= bit(to + (board.turn == White ? -8 : 8));
    const int risk = move.kind() == Promotion ? exchangeValue[move.promotion()] : riskOf(board.squares[from]);
    return !regains(board, to, !board.turn, occupied, risk, prizeOf(board, move) - target);
}

inline bool mayGain(const Board& board, Bitboard hits, int need) {
    if (board.enPassant != noSquare) return true;
    const Bitboard pawns = board.of(board.turn, Pawn);
    const Bitboard lastStep = board.turn == White ? 0xffULL << 48 : 0xffULL << 8;
    if (pawns & lastStep) return true;
    for (Piece piece : {Queen, Rook, Bishop, Knight, Pawn}) {
        if (hits & board.pieces[piece]) return exchangeValue[piece] >= need;
    }
    return false;
}

class Picker {
public:
    bool loud = false;

    Picker(const Memory& memory, const Board& board, const Board::Sight& sight, const Frame* frame, Move first, bool deep)
        : memory(memory), board(board), sight(sight), frame(frame), first(first), deep(deep) {}

    Move next() {
        if (phase == Remembered) {
            phase = Fresh;
            if (first != noMove) return first;
        }
        if (phase == Fresh) gather();
        while (phase == Noisy) {
            if (index == pool.size) {
                if (!deep) return noMove;
                widen();
                break;
            }
            const Move move = take();
            if (move == first) continue;
            if (!deep || spared == spare || earns(board, move, -points(takeSlack))) return move;

            const int record = memory.noisyRecord(board, move);
            const int loss = exchangeValue[board.squares[move.from()]] - prizeOf(board, move);
            ranks[spared] = record - part(loss, lossWorth);
            pool.moves[spared++] = move;
        }
        if (loud && !quieted) quieten();
        while (index < pool.size) {
            const Move move = take();
            if (move != first) return move;
        }
        return noMove;
    }

private:
    enum Phase { Remembered, Fresh, Noisy, Rest };

    static constexpr int spare = 64;
    static constexpr int capturesFirst = 100000;

    const Memory& memory;
    const Board& board;
    const Board::Sight& sight;
    const Frame* frame;
    const Move first;
    const bool deep;
    Phase phase = Remembered;
    bool quieted = false;
    int index = 0;
    int spared = 0;
    MoveList pool;
    int ranks[256];

    void gather() {
        if (frame->checked) {
            pool = board.moves(true);
            for (int i = 0; i < pool.size; ++i) {
                const Move move = pool.moves[i];
                ranks[i] = board.isNoisy(move) ? capturesFirst + noisyRank(move) : quietRank(move);
            }
            quieted = true;
            phase = Rest;
            return;
        }
        if (mayGain(board, frame->hits, 0)) pool = board.moves<Board::Noisy>(false);
        for (int i = 0; i < pool.size; ++i) ranks[i] = noisyRank(pool.moves[i]);
        phase = Noisy;
    }

    void widen() {
        index = 0;
        pool.size = spared;
        phase = Rest;
        quieted = loud;
        if (loud) return;

        const MoveList calm = board.moves<Board::Calm>(false);
        std::copy(calm.begin(), calm.end(), pool.moves + spared);
        pool.size += calm.size;
        rankCalm();
    }

    void quieten() {
        int kept = index;
        for (int i = index; i < pool.size; ++i) {
            if (!board.isNoisy(pool.moves[i])) continue;
            ranks[kept] = ranks[i];
            pool.moves[kept] = pool.moves[i];
            ++kept;
        }
        pool.size = kept;
        quieted = true;
    }

    int noisyRank(Move move) const {
        const int record = memory.noisyRecord(board, move);
        const int prize = part(prizeOf(board, move), prizeWorth);
        const int cost = part(exchangeValue[board.squares[move.from()]], takerCost);
        return record + prize - cost;
    }

    int quietRank(Move move) const {
        const int place = seat(board.turn, board.squares[move.from()]);
        const int to = move.to();
        const int far = (*frame[-3].follow)[place][to] + (*frame[-4].follow)[place][to];
        return memory.quietRecord(frame, place, move)
             + part(memory.alarms[frame->alarm][place][to], rankAlarm)
             + part(far, rankFar);
    }

    int stake(Piece piece, int square) const {
        if (!(frame->unsafe & bit(square)) || piece == Pawn) return 0;
        const bool chased = pawnAttacks[board.turn][square] & board.of(!board.turn, Pawn);
        const bool guarded = pawnAttacks[!board.turn][square] & board.of(board.turn, Pawn);
        return chased ? exchangeValue[piece] - exchangeValue[Pawn]
             : guarded ? 0
             : exchangeValue[piece] / 2;
    }

    void rankCalm() {
        for (int i = spared; i < pool.size; ++i) {
            const Move move = pool.moves[i];
            const Piece piece = board.squares[move.from()];
            const int rank = quietRank(move);
            const int relief = stake(piece, move.from()) - stake(piece, move.to());
            ranks[i] = rank + part(relief, danger);
            if (sight.squares[piece] & bit(move.to())) ranks[i] += checkWorth;
        }
    }

    int highest() const {
        using Group [[gnu::vector_size(32), gnu::aligned(4)]] = int;
        using Raw [[gnu::vector_size(32), gnu::aligned(4), gnu::may_alias]] = unsigned;
        const Group steps = {255, 254, 253, 252, 251, 250, 249, 248};

        Group most = steps - steps + INT32_MIN;
        Group place = steps - index;
        for (int i = index; i < pool.size; i += 8) {
            Group group = Group(*reinterpret_cast<const Raw*>(ranks + i) << 8) + place;
            if (pool.size - i < 8) group = (place + pool.size > 255) ? group : most;
            most = most > group ? most : group;
            place -= 8;
        }

        int top = INT32_MIN;
        for (int i = 0; i < 8; ++i) top = std::max(top, most[i]);
        return 255 - (top & 255);
    }

    Move take() {
        const int top = highest();
        std::swap(ranks[index], ranks[top]);
        std::swap(pool.moves[index], pool.moves[top]);
        return pool.moves[index++];
    }
};
