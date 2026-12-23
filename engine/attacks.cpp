#include "attacks.h"

#include <algorithm>
#include <initializer_list>
#include <random>
#include <vector>

Magic rookMagics[64], bishopMagics[64];
Bitboard pawnAttacks[2][64], knightAttacks[64], kingAttacks[64];
Bitboard between[64][64], line[64][64];

namespace {

struct Step { int file, rank; };
using Steps = std::initializer_list<Step>;

constexpr Steps rookSteps = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
constexpr Steps bishopSteps = {{1, 1}, {1, -1}, {-1, 1}, {-1, -1}};
constexpr Steps knightSteps = {{1, 2}, {2, 1}, {2, -1}, {1, -2}, {-1, -2}, {-2, -1}, {-2, 1}, {-1, 2}};

constexpr int rookTableSize = 102400;
constexpr int bishopTableSize = 5248;
Bitboard rookTable[rookTableSize], bishopTable[bishopTableSize];

bool onBoard(int file, int rank) { return file >= 0 && file < 8 && rank >= 0 && rank < 8; }

Bitboard leap(int square, Steps steps) {
    Bitboard attacks = 0;
    for (auto [df, dr] : steps) {
        int file = square % 8 + df, rank = square / 8 + dr;
        if (onBoard(file, rank)) attacks |= bit(rank * 8 + file);
    }
    return attacks;
}

Bitboard slide(int square, Bitboard occupied, Steps steps) {
    Bitboard attacks = 0;
    for (auto [df, dr] : steps) {
        int file = square % 8 + df, rank = square / 8 + dr;
        for (; onBoard(file, rank); file += df, rank += dr) {
            attacks |= bit(rank * 8 + file);
            if (occupied & bit(rank * 8 + file)) break;
        }
    }
    return attacks;
}

Bitboard blockerMask(int square, Steps steps) {
    Bitboard mask = 0;
    for (auto [df, dr] : steps) {
        int file = square % 8 + df, rank = square / 8 + dr;
        for (; onBoard(file + df, rank + dr); file += df, rank += dr) mask |= bit(rank * 8 + file);
    }
    return mask;
}

struct Entry { Bitboard blockers, attacks; };

bool fillTable(const Magic& magic, const std::vector<Entry>& entries) {
    std::fill_n(magic.table, entries.size(), 0);
    for (auto [blockers, attacks] : entries) {
        Bitboard& slot = magic[blockers];
        if (slot && slot != attacks) return false;
        slot = attacks;
    }
    return true;
}

void initMagics(Magic (&magics)[64], Bitboard* table, Steps steps) {
    std::mt19937_64 random(2026);
    for (int square = 0; square < 64; ++square) {
        Magic& magic = magics[square];
        magic.mask = blockerMask(square, steps);
        magic.shift = 64 - std::popcount(magic.mask);
        magic.table = table;

        std::vector<Entry> entries;
        Bitboard blockers = 0;
        do {
            entries.push_back({blockers, slide(square, blockers, steps)});
            blockers = (blockers - magic.mask) & magic.mask;
        } while (blockers);

        do {
            do magic.factor = random() & random() & random();
            while (std::popcount(magic.mask * magic.factor >> 56) < 6);
        } while (!fillTable(magic, entries));
        table += entries.size();
    }
}

}

void initAttacks() {
    initMagics(rookMagics, rookTable, rookSteps);
    initMagics(bishopMagics, bishopTable, bishopSteps);

    for (int a = 0; a < 64; ++a) {
        pawnAttacks[White][a] = leap(a, {{-1, 1}, {1, 1}});
        pawnAttacks[Black][a] = leap(a, {{-1, -1}, {1, -1}});
        knightAttacks[a] = leap(a, knightSteps);
        kingAttacks[a] = leap(a, rookSteps) | leap(a, bishopSteps);
        for (Piece piece : {Bishop, Rook}) {
            for (Bitboard targets = pieceAttacks(piece, a, 0); targets;) {
                int b = popLowest(targets);
                between[a][b] = pieceAttacks(piece, a, bit(b)) & pieceAttacks(piece, b, bit(a));
                line[a][b] = (pieceAttacks(piece, a, 0) & pieceAttacks(piece, b, 0)) | bit(a) | bit(b);
            }
        }
    }
}
