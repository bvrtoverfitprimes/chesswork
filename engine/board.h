#pragma once

#include "attacks.h"

#include <string>

enum MoveKind { Quiet, DoublePush, Castle, EnPassant, Promotion };

struct Move {
    std::uint8_t from, to;
    MoveKind kind = Quiet;
    Piece promotion = Empty;

    std::string text() const;
};

struct MoveList {
    Move moves[256];
    int size = 0;

    void add(Move move) { moves[size++] = move; }
    const Move* begin() const { return moves; }
    const Move* end() const { return moves + size; }
};

enum CastlingRight { WhiteShort = 1, WhiteLong = 2, BlackShort = 4, BlackLong = 8 };

constexpr int noSquare = 64;
constexpr const char* startFen = "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1";

struct Board {
    Bitboard pieces[6] = {};
    Bitboard colors[2] = {};
    Piece squares[64];
    Color turn = White;
    int castling = 0;
    int enPassant = noSquare;
    int halfmoves = 0;

    explicit Board(const std::string& fen = startFen);

    Bitboard occupied() const { return colors[White] | colors[Black]; }
    int king(Color color) const { return lowest(pieces[King] & colors[color]); }
    Bitboard attackers(int square, Color by, Bitboard occupied) const;

    void play(Move move);
    MoveList legalMoves() const;

private:
    void put(Color color, Piece piece, int square);
    void remove(int square);
};
