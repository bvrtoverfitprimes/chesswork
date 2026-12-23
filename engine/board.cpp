#include "board.h"

#include <cctype>
#include <sstream>

namespace {

constexpr std::string_view pieceLetters = "pnbrqk";
constexpr std::string_view castlingLetters = "KQkq";

int rightsLostAt(int square) {
    switch (square) {
        case 0: return WhiteLong;
        case 4: return WhiteShort | WhiteLong;
        case 7: return WhiteShort;
        case 56: return BlackLong;
        case 60: return BlackShort | BlackLong;
        case 63: return BlackShort;
        default: return 0;
    }
}

std::string squareName(int square) {
    return {char('a' + square % 8), char('1' + square / 8)};
}

}

std::string Move::text() const {
    std::string text = squareName(from) + squareName(to);
    if (kind == Promotion) text += pieceLetters[promotion];
    return text;
}

Board::Board(const std::string& fen) {
    for (Piece& square : squares) square = Empty;

    std::istringstream stream(fen);
    std::string placement, side, rights, target;
    stream >> placement >> side >> rights >> target >> halfmoves;

    int square = 56;
    for (char c : placement) {
        if (c == '/') square -= 16;
        else if (std::isdigit(c)) square += c - '0';
        else put(std::isupper(c) ? White : Black, Piece(pieceLetters.find(char(std::tolower(c)))), square++);
    }

    turn = side == "b" ? Black : White;
    for (int i = 0; i < 4; ++i)
        if (rights.find(castlingLetters[i]) != std::string::npos) castling |= 1 << i;
    if (target.size() == 2) enPassant = (target[1] - '1') * 8 + target[0] - 'a';
}

void Board::put(Color color, Piece piece, int square) {
    pieces[piece] |= bit(square);
    colors[color] |= bit(square);
    squares[square] = piece;
}

void Board::remove(int square) {
    pieces[squares[square]] ^= bit(square);
    colors[colors[White] & bit(square) ? White : Black] ^= bit(square);
    squares[square] = Empty;
}

Bitboard Board::attackers(int square, Color by, Bitboard occupied) const {
    return colors[by] & ((pawnAttacks[!by][square] & pieces[Pawn])
                       | (knightAttacks[square] & pieces[Knight])
                       | (kingAttacks[square] & pieces[King])
                       | (bishopAttacks(square, occupied) & (pieces[Bishop] | pieces[Queen]))
                       | (rookAttacks(square, occupied) & (pieces[Rook] | pieces[Queen])));
}

void Board::play(Move move) {
    Piece piece = squares[move.from];
    int behind = turn == White ? -8 : 8;

    ++halfmoves;
    if (piece == Pawn || squares[move.to] != Empty) halfmoves = 0;

    if (squares[move.to] != Empty) remove(move.to);
    if (move.kind == EnPassant) remove(move.to + behind);
    remove(move.from);
    put(turn, move.kind == Promotion ? move.promotion : piece, move.to);

    if (move.kind == Castle) {
        bool isShort = move.to > move.from;
        remove(isShort ? move.to + 1 : move.to - 2);
        put(turn, Rook, isShort ? move.to - 1 : move.to + 1);
    }

    enPassant = move.kind == DoublePush ? move.to + behind : noSquare;
    castling &= ~(rightsLostAt(move.from) | rightsLostAt(move.to));
    turn = Color(!turn);
}

MoveList Board::legalMoves() const {
    MoveList list;
    const Color us = turn, them = Color(!turn);
    const Bitboard own = colors[us], enemy = colors[them], all = occupied();
    const int kingSquare = king(us);
    const Bitboard checkers = attackers(kingSquare, them, all);

    for (Bitboard targets = kingAttacks[kingSquare] & ~own; targets;) {
        int to = popLowest(targets);
        if (!attackers(to, them, all ^ bit(kingSquare))) list.add({std::uint8_t(kingSquare), std::uint8_t(to)});
    }
    if (std::popcount(checkers) > 1) return list;

    const Bitboard evasions = checkers ? checkers | between[kingSquare][lowest(checkers)] : ~0ULL;

    Bitboard pinned = 0;
    Bitboard snipers = enemy & ((rookAttacks(kingSquare, enemy) & (pieces[Rook] | pieces[Queen]))
                              | (bishopAttacks(kingSquare, enemy) & (pieces[Bishop] | pieces[Queen])));
    while (snipers) {
        Bitboard blockers = between[kingSquare][popLowest(snipers)] & own;
        if (std::popcount(blockers) == 1) pinned |= blockers;
    }
    auto allowed = [&](int from) { return pinned & bit(from) ? evasions & line[kingSquare][from] : evasions; };

    for (Bitboard movers = own & ~pieces[Pawn] & ~pieces[King]; movers;) {
        int from = popLowest(movers);
        for (Bitboard targets = pieceAttacks(squares[from], from, all) & ~own & allowed(from); targets;)
            list.add({std::uint8_t(from), std::uint8_t(popLowest(targets))});
    }

    const int forward = us == White ? 8 : -8;
    const int startRank = us == White ? 1 : 6;
    for (Bitboard pawns = own & pieces[Pawn]; pawns;) {
        int from = popLowest(pawns);
        auto add = [&](int to, MoveKind kind = Quiet) { list.add({std::uint8_t(from), std::uint8_t(to), kind}); };

        Bitboard targets = pawnAttacks[us][from] & enemy;
        int push = from + forward;
        if (squares[push] == Empty) {
            targets |= bit(push);
            int jump = push + forward;
            if (from / 8 == startRank && squares[jump] == Empty && allowed(from) & bit(jump)) add(jump, DoublePush);
        }
        targets &= allowed(from);
        while (targets) {
            int to = popLowest(targets);
            if (to / 8 != 0 && to / 8 != 7) add(to);
            else for (Piece promotion : {Queen, Rook, Bishop, Knight})
                list.add({std::uint8_t(from), std::uint8_t(to), Promotion, promotion});
        }

        if (enPassant != noSquare && pawnAttacks[us][from] & bit(enPassant)) {
            Bitboard captured = bit(enPassant - forward);
            Bitboard after = (all ^ bit(from) ^ captured) | bit(enPassant);
            if (!(attackers(kingSquare, them, after) & ~captured)) add(enPassant, EnPassant);
        }
    }

    if (!checkers) {
        auto castle = [&](int right, int rookSquare, int step) {
            if (castling & right && !(between[kingSquare][rookSquare] & all)
                && !attackers(kingSquare + step, them, all) && !attackers(kingSquare + 2 * step, them, all))
                list.add({std::uint8_t(kingSquare), std::uint8_t(kingSquare + 2 * step), Castle});
        };
        castle(us == White ? WhiteShort : BlackShort, kingSquare + 3, 1);
        castle(us == White ? WhiteLong : BlackLong, kingSquare - 4, -1);
    }
    return list;
}
