#pragma once

#include "board.h"
#include "search.h"

enum Term {
    PlacementTerm,
    MobilityTerm = PlacementTerm + 192,
    TempoTerm = MobilityTerm + 112,
    BishopPairTerm,
    PassedTerm,
    PassedFreeTerm = PassedTerm + 8,
    PassedSafeTerm = PassedFreeTerm + 8,
    PassedOwnKingTerm = PassedSafeTerm + 8,
    PassedEnemyKingTerm = PassedOwnKingTerm + 8,
    PawnThreatTerm = PassedEnemyKingTerm + 8,
    MinorThreatTerm = PawnThreatTerm + 6,
    RookThreatTerm = MinorThreatTerm + 6,
    KingThreatTerm = RookThreatTerm + 6,
    HangingTerm = KingThreatTerm + 6,
    PawnCountTerm = HangingTerm + 6,
    HangingTurnTerm = PawnCountTerm + 36,
    PushPassedTerm,
    PinnedTerm,
    ContestedTerm = PinnedTerm + 6,
    TermCount = ContestedTerm + 6
};

enum Danger {
    PairDanger,
    AttackerDanger,
    NearDanger = AttackerDanger + 4,
    WideDanger,
    BareDanger,
    FreeCheckDanger,
    BackedCheckDanger = FreeCheckDanger + 4,
    NoQueenDanger = BackedCheckDanger + 4,
    GuardDanger,
    ShelterDanger,
    BaseDanger,
    EscapeDanger,
    TurnDanger,
    HostDanger,
    KeeperDanger,
    AirDanger,
    ContactDanger = AirDanger + 4,
    PressDanger,
    CastleDanger,
    RankDanger,
    OppositeDanger = RankDanger + 3,
    BareFileDanger,
    WallDanger,
    StormDanger = WallDanger + 3,
    DangerCount = StormDanger + 5
};


constexpr Score weights[TermCount] = {
    {82, 107}, {82, 107}, {76, 107}, {76, 107}, {40, 125}, {71, 126}, {73, 124}, {51, 129},
    {50, 123}, {63, 120}, {56, 119}, {58, 117}, {57, 136}, {51, 139}, {67, 121}, {66, 115},
    {70, 154}, {76, 143}, {73, 134}, {74, 126}, {87, 153}, {85, 166}, {77, 153}, {86, 149},
    {105, 157}, {110, 164}, {117, 167}, {119, 169}, {103, 163}, {103, 163}, {121, 163}, {121, 163},
    {305, 283}, {285, 307}, {309, 310}, {306, 315}, {307, 321}, {317, 322}, {318, 298}, {325, 308},
    {313, 308}, {330, 304}, {328, 307}, {333, 315}, {325, 324}, {335, 316}, {345, 315}, {343, 322},
    {340, 327}, {343, 318}, {343, 319}, {354, 325}, {322, 327}, {331, 319}, {334, 321}, {351, 316},
    {311, 329}, {335, 328}, {344, 309}, {348, 331}, {245, 306}, {311, 344}, {245, 347}, {327, 339},
    {324, 337}, {340, 319}, {309, 333}, {320, 322}, {344, 315}, {349, 321}, {341, 318}, {333, 327},
    {337, 326}, {354, 325}, {354, 328}, {344, 332}, {338, 329}, {343, 329}, {346, 340}, {353, 342},
    {330, 329}, {331, 344}, {343, 341}, {351, 351}, {322, 348}, {337, 344}, {337, 349}, {340, 342},
    {311, 353}, {308, 358}, {327, 351}, {310, 352}, {324, 346}, {301, 351}, {278, 360}, {291, 358},
    {467, 550}, {477, 556}, {489, 552}, {488, 551}, {445, 557}, {471, 555}, {476, 557}, {471, 556},
    {454, 570}, {467, 571}, {469, 576}, {460, 573}, {454, 588}, {462, 591}, {461, 595}, {457, 591},
    {468, 589}, {471, 594}, {483, 590}, {480, 588}, {475, 588}, {483, 586}, {489, 581}, {493, 578},
    {483, 587}, {474, 592}, {493, 586}, {498, 584}, {488, 592}, {466, 602}, {476, 598}, {463, 599},
    {989, 995}, {976, 996}, {968, 1011}, {974, 998}, {981, 991}, {980, 991}, {978, 1003}, {976, 1018},
    {975, 1014}, {984, 1010}, {984, 1036}, {975, 1035}, {977, 1028}, {974, 1037}, {965, 1061}, {961, 1071},
    {980, 1028}, {963, 1059}, {967, 1069}, {955, 1084}, {967, 1039}, {979, 1040}, {964, 1066}, {953, 1068},
    {965, 1054}, {963, 1049}, {968, 1054}, {949, 1068}, {980, 1036}, {994, 1011}, {1016, 1003}, {987, 1025},
    {23, -49}, {12, -30}, {-27, -15}, {-60, -10}, {7, -36}, {-9, -13}, {-37, 1}, {-59, 4},
    {-29, -20}, {-24, -1}, {-39, 8}, {-59, 13}, {-46, -10}, {-36, 11}, {-61, 17}, {-73, 19},
    {-31, -6}, {-55, 28}, {-66, 30}, {-72, 23}, {-103, 26}, {-59, 38}, {-55, 42}, {-74, 39},
    {-116, -19}, {-80, 48}, {-82, 49}, {-89, 44}, {-186, -145}, {-39, -2}, {-53, 19}, {-103, 34},
    {-43, -143}, {-20, -20}, {-10, 29}, {-6, 55}, {1, 68}, {6, 81}, {11, 86}, {16, 89},
    {18, 88}, {30, 10}, {36, 12}, {42, 14}, {48, 16}, {54, 18}, {60, 20}, {66, 22},
    {72, 24}, {78, 26}, {84, 28}, {90, 30}, {96, 32}, {102, 34}, {108, 36}, {114, 38},
    {120, 40}, {126, 42}, {132, 44}, {138, 46}, {-17, -67}, {-17, -13}, {-9, 9}, {-5, 28},
    {-3, 43}, {1, 50}, {2, 55}, {3, 56}, {4, 58}, {3, 57}, {2, 58}, {3, 54},
    {3, 55}, {10, 47}, {54, 18}, {60, 20}, {66, 22}, {72, 24}, {78, 26}, {84, 28},
    {90, 30}, {96, 32}, {102, 34}, {108, 36}, {114, 38}, {120, 40}, {126, 42}, {132, 44},
    {-78, -32}, {-40, -11}, {-30, 42}, {-23, 68}, {-19, 83}, {-14, 92}, {-13, 102}, {-10, 107},
    {-9, 109}, {-7, 113}, {-5, 115}, {-3, 117}, {-3, 118}, {-2, 118}, {0, 116}, {27, 54},
    {30, 60}, {33, 66}, {36, 72}, {39, 78}, {42, 84}, {45, 90}, {48, 96}, {51, 102},
    {54, 108}, {57, 114}, {60, 120}, {63, 126}, {-27, -27}, {-30, -58}, {-12, -73}, {-16, 32},
    {-16, 75}, {-13, 87}, {-11, 103}, {-9, 111}, {-8, 126}, {-7, 133}, {-6, 139}, {-5, 147},
    {-5, 157}, {-3, 158}, {-4, 166}, {-3, 165}, {-6, 175}, {-4, 177}, {-2, 171}, {-1, 168},
    {-1, 171}, {5, 157}, {11, 145}, {1, 150}, {27, 123}, {31, 100}, {60, 89}, {12, 129},
    {19, 26}, {44, 60}, {0, 0}, {-9, 17}, {-7, 19}, {5, 27}, {21, 77}, {52, 120},
    {80, 163}, {0, 0}, {0, 0}, {-5, 5}, {0, 1}, {1, -5}, {-2, 9}, {-1, 19},
    {99, 50}, {0, 0}, {0, 0}, {-63, 34}, {-51, 20}, {-56, 37}, {-50, 71}, {-27, 121},
    {-39, 185}, {0, 0}, {-43, 61}, {-33, 70}, {-8, 22}, {-11, 4}, {-3, -17}, {-4, -26},
    {10, -38}, {-4, -34}, {-35, -37}, {2, -41}, {-2, -14}, {-9, 16}, {-9, 42}, {-4, 63},
    {-1, 63}, {-9, 73}, {0, 0}, {55, 17}, {62, 33}, {66, 36}, {68, 0}, {0, 0},
    {-1, 11}, {15, 32}, {43, 27}, {63, 36}, {69, 27}, {0, 0}, {-1, 9}, {8, 6},
    {12, 8}, {-26, -8}, {89, 60}, {0, 0}, {9, 5}, {58, -2}, {98, -8}, {79, 25},
    {0, 0}, {0, 0}, {22, 47}, {29, 27}, {20, 34}, {29, 3}, {5, 8}, {0, 0},
    {-357, 60}, {-60, -28}, {-40, -21}, {-31, 0}, {-18, 17}, {-2, 34}, {16, 53}, {35, 76},
    {51, 106}, {-359, 33}, {-78, -26}, {-47, -19}, {-28, -4}, {-16, 14}, {2, 26}, {18, 44},
    {36, 71}, {60, 81}, {-79, -35}, {-95, -10}, {-101, 31}, {-71, 44}, {-46, 59}, {-14, 70},
    {15, 82}, {41, 92}, {73, 104}, {-5, -210}, {-200, 20}, {-154, 63}, {-109, 80}, {-56, 103},
    {-21, 140}, {25, 166}, {76, 185}, {111, 231}, {80, 189}, {34, 105}, {10, -10}, {32, 61},
    {22, 66}, {62, 33}, {38, 25}, {0, 0}, {0, 0}, {16, 62}, {14, 93}, {8, 19},
    {-19, -35}, {0, 0},
};

constexpr int dangerWeights[DangerCount] = {
    63, 14, 16, -26, -6, 7, 51, 92, 615, 314, 437, 340, 359, 265, 417, 103,
    -130, -15, 69, 418, -19, 563, 97, -91, 50, 2, -37, -21, 416, 92, -92, -168,
    -289, -254, -14, 75, 22, 69, 117, 137, 44, -70, -106, -121
};

constexpr int fullPhase = 24;
constexpr int dangerKnee = 200, dangerEnd = 3;

constexpr Bitboard fileA = 0x0101010101010101ULL;
constexpr Bitboard darkSquares = 0xAA55AA55AA55AA55ULL;

Bitboard adjacentFiles[64], passedSpan[2][64], wideRing[64], campZone[2][64];

constexpr int relative(Color color, int square) { return color == White ? square : square ^ 56; }
constexpr int mirrored(int square) { return square / 8 * 4 + std::min(square % 8, 7 - square % 8); }
constexpr Bitboard columns(Bitboard set) {
    set |= set >> 8 | set << 8;
    set |= set >> 16 | set << 16;
    return set | set >> 32 | set << 32;
}
constexpr Bitboard forwardOne(Color color, Bitboard b) { return color == White ? b << 8 : b >> 8; }

std::uint8_t distances[64][64];
Score threatScores[6][64];

inline int distance(int a, int b) { return distances[a][b]; }

Bitboard pawnControlOf(Color color, Bitboard pawns) {
    const Bitboard west = pawns & ~fileA, east = pawns & ~(fileA << 7);
    return color == White ? west << 7 | east << 9 : west >> 9 | east >> 7;
}

void initEvaluation() {
    for (int square = 0; square < 64; ++square) {
        for (int piece = Pawn; piece <= King; ++piece) {
            const Score value = weights[PlacementTerm + piece * 32 + mirrored(square)];
            placement[White][piece][square] = {value.middle(), value.end()};
            placement[Black][piece][square ^ 56] = {-value.middle(), -value.end()};
        }
        const int file = square % 8;
        adjacentFiles[square] = (file > 0 ? fileA << (file - 1) : 0) | (file < 7 ? fileA << (file + 1) : 0);
        const Bitboard files = adjacentFiles[square] | fileA << file;
        for (int other = 0; other < 64; ++other) {
            distances[square][other] = std::uint8_t(std::max(std::abs(file - other % 8), std::abs(square / 8 - other / 8)));
            wideRing[square] |= distance(square, other) == 2 ? bit(other) : 0;
            if (std::abs(other % 8 - std::clamp(file, 2, 5)) <= 2) campZone[other / 8 < 4 ? White : Black][square] |= bit(other);
            if (!(files & bit(other))) continue;
            passedSpan[White][square] |= other / 8 > square / 8 ? bit(other) : 0;
            passedSpan[Black][square] |= other / 8 < square / 8 ? bit(other) : 0;
        }
    }
    for (int piece = Pawn; piece <= Queen; ++piece)
        for (int state = 0; state < 64; ++state) {
            const int terms[] = {PawnThreatTerm, MinorThreatTerm, RookThreatTerm, KingThreatTerm, HangingTerm, ContestedTerm};
            for (int i = 0; i < 6; ++i)
                if (state >> i & 1 && !(piece == Pawn && (i == 0 || i == 5))) threatScores[piece][state] += weights[terms[i] + piece];
        }
}

struct PawnEntry {
    std::uint64_t key = 0;
    Bitboard passed = 0;
    Score totals[2];
    int danger[2] = {};
};

PawnEntry pawnTable[1 << 13];
