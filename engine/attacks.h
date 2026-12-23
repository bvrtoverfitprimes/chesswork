#pragma once

#include <bit>
#include <cstdint>

using Bitboard = std::uint64_t;

enum Color { White, Black };
enum Piece { Pawn, Knight, Bishop, Rook, Queen, King, Empty };

constexpr Bitboard bit(int square) { return 1ULL << square; }
constexpr int lowest(Bitboard b) { return std::countr_zero(b); }

inline int popLowest(Bitboard& b) {
    int square = lowest(b);
    b &= b - 1;
    return square;
}

struct Magic {
    Bitboard mask;
    Bitboard factor;
    Bitboard* table;
    int shift;

    Bitboard& operator[](Bitboard occupied) const {
        return table[(occupied & mask) * factor >> shift];
    }
};

extern Magic rookMagics[64], bishopMagics[64];
extern Bitboard pawnAttacks[2][64], knightAttacks[64], kingAttacks[64];
extern Bitboard between[64][64], line[64][64];

void initAttacks();

inline Bitboard rookAttacks(int square, Bitboard occupied) { return rookMagics[square][occupied]; }
inline Bitboard bishopAttacks(int square, Bitboard occupied) { return bishopMagics[square][occupied]; }

inline Bitboard pieceAttacks(Piece piece, int square, Bitboard occupied) {
    switch (piece) {
        case Knight: return knightAttacks[square];
        case Bishop: return bishopAttacks(square, occupied);
        case Rook: return rookAttacks(square, occupied);
        case Queen: return bishopAttacks(square, occupied) | rookAttacks(square, occupied);
        default: return kingAttacks[square];
    }
}
