#include "board.h"
#include "search.h"

#include <optional>
#include <thread>

enum Term {
    PlacementTerm,
    MobilityTerm = PlacementTerm + 6 * 32,
    OwnKingTerm = MobilityTerm + 4 * 28,
    EnemyKingTerm = OwnKingTerm + 4 * 8,
    TempoTerm = EnemyKingTerm + 4 * 8,
    BishopPairTerm,
    IsolatedTerm,
    DoubledTerm = IsolatedTerm + 2,
    BackwardTerm,
    SupportedTerm = BackwardTerm + 2,
    PhalanxTerm = SupportedTerm + 8,
    PassedTerm = PhalanxTerm + 8,
    PassedFreeTerm = PassedTerm + 8,
    PassedSafeTerm = PassedFreeTerm + 8,
    PassedSupportedTerm = PassedSafeTerm + 8,
    PassedOwnKingTerm = PassedSupportedTerm + 8,
    PassedEnemyKingTerm = PassedOwnKingTerm + 8,
    RookBehindTerm = PassedEnemyKingTerm + 8,
    CandidateTerm = RookBehindTerm + 2,
    BishopColourTerm = CandidateTerm + 8,
    OpenFileTerm = BishopColourTerm + 9,
    HalfOpenFileTerm,
    OutpostTerm,
    BehindPawnTerm = OutpostTerm + 2,
    PawnThreatTerm = BehindPawnTerm + 2,
    MinorThreatTerm = PawnThreatTerm + 6,
    RookThreatTerm = MinorThreatTerm + 6,
    KingThreatTerm = RookThreatTerm + 6,
    HangingTerm = KingThreatTerm + 6,
    PushThreatTerm = HangingTerm + 6,
    LoneDefenderTerm,
    CoverTerm,
    StormTerm = CoverTerm + 2 * 64,
    StormContactTerm = StormTerm + 7,
    KingFileTerm = StormContactTerm + 7,
    PawnCountTerm = KingFileTerm + 2,
    LateOwnKingTerm = PawnCountTerm + 4 * 9,
    LateEnemyKingTerm = LateOwnKingTerm + 8,
    BlockerTerm = LateEnemyKingTerm + 8,
    JoinedPassersTerm = BlockerTerm + 6,
    HangingTurnTerm = JoinedPassersTerm + 8,
    PushPassedTerm,
    PawnKingTerm,
    PawnEnemyKingTerm = PawnKingTerm + 8,
    TiedDefenderTerm = PawnEnemyKingTerm + 8,
    PinnedTerm = TiedDefenderTerm + 6,
    QueenLineTerm = PinnedTerm + 6,
    RookPairTerm = QueenLineTerm + 2,
    LeverTerm,
    ContestedTerm = LeverTerm + 8,
    BishopLineTerm = ContestedTerm + 6,
    KingPawnsTerm = BishopLineTerm + 8,
    TermCount = KingPawnsTerm + 9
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
    DangerCount
};

constexpr Score weights[TermCount] = {
    {82, 107}, {82, 107}, {76, 107}, {76, 107}, {51, 125}, {68, 125}, {58, 135}, {41, 130},
    {54, 120}, {64, 118}, {60, 126}, {57, 122}, {57, 131}, {59, 134}, {77, 120}, {74, 121},
    {66, 143}, {77, 139}, {80, 131}, {85, 123}, {75, 143}, {87, 151}, {71, 151}, {90, 152},
    {99, 145}, {108, 164}, {116, 173}, {118, 164}, {103, 163}, {103, 163}, {121, 163}, {121, 163},
    {306, 274}, {306, 307}, {313, 311}, {307, 318}, {313, 319}, {321, 327}, {323, 295}, {321, 306},
    {317, 308}, {329, 301}, {319, 294}, {326, 310}, {330, 326}, {327, 315}, {332, 311}, {329, 319},
    {342, 321}, {333, 316}, {340, 317}, {338, 327}, {320, 330}, {328, 319}, {334, 320}, {346, 320},
    {311, 328}, {338, 331}, {343, 312}, {353, 335}, {240, 301}, {314, 346}, {243, 346}, {332, 341},
    {323, 342}, {338, 317}, {322, 334}, {330, 320}, {351, 317}, {343, 321}, {344, 315}, {334, 325},
    {341, 329}, {351, 324}, {340, 328}, {337, 331}, {342, 327}, {342, 326}, {335, 335}, {337, 340},
    {335, 327}, {328, 342}, {337, 336}, {338, 344}, {326, 350}, {338, 342}, {337, 345}, {340, 340},
    {307, 352}, {301, 357}, {322, 347}, {313, 353}, {324, 346}, {301, 351}, {277, 365}, {296, 361},
    {475, 540}, {474, 547}, {485, 545}, {486, 544}, {446, 554}, {465, 549}, {474, 554}, {471, 554},
    {450, 564}, {458, 568}, {460, 571}, {460, 570}, {449, 581}, {459, 589}, {453, 591}, {452, 587},
    {464, 587}, {467, 593}, {485, 589}, {480, 587}, {475, 588}, {484, 584}, {491, 585}, {494, 583},
    {482, 586}, {474, 590}, {491, 588}, {501, 586}, {489, 589}, {467, 599}, {473, 598}, {465, 601},
    {989, 993}, {974, 992}, {968, 1009}, {981, 993}, {981, 987}, {979, 989}, {978, 999}, {973, 1020},
    {976, 1012}, {980, 1007}, {973, 1028}, {969, 1030}, {974, 1022}, {970, 1031}, {957, 1057}, {953, 1066},
    {978, 1020}, {961, 1057}, {959, 1061}, {952, 1079}, {965, 1039}, {976, 1041}, {960, 1066}, {951, 1066},
    {960, 1053}, {957, 1049}, {966, 1052}, {948, 1064}, {979, 1032}, {992, 1008}, {1020, 996}, {989, 1022},
    {23, -40}, {12, -22}, {-28, -11}, {-42, -11}, {6, -22}, {-8, -10}, {-36, -3}, {-63, 2},
    {-19, -14}, {-22, -1}, {-38, 2}, {-62, 8}, {-41, -6}, {-39, 7}, {-61, 15}, {-73, 16},
    {-28, -8}, {-59, 24}, {-71, 32}, {-69, 26}, {-107, 20}, {-61, 41}, {-58, 42}, {-78, 39},
    {-120, -32}, {-80, 45}, {-87, 47}, {-91, 44}, {-188, -151}, {-38, 0}, {-51, 24}, {-103, 33},
    {-39, -149}, {-26, -45}, {-15, 11}, {-8, 35}, {-1, 50}, {5, 65}, {11, 73}, {16, 81},
    {20, 79}, {30, 10}, {36, 12}, {42, 14}, {48, 16}, {54, 18}, {60, 20}, {66, 22},
    {72, 24}, {78, 26}, {84, 28}, {90, 30}, {96, 32}, {102, 34}, {108, 36}, {114, 38},
    {120, 40}, {126, 42}, {132, 44}, {138, 46}, {-33, -47}, {-22, -18}, {-12, 2}, {-6, 15},
    {-3, 24}, {1, 32}, {3, 37}, {4, 42}, {5, 44}, {5, 46}, {6, 48}, {14, 45},
    {11, 47}, {6, 43}, {54, 18}, {60, 20}, {66, 22}, {72, 24}, {78, 26}, {84, 28},
    {90, 30}, {96, 32}, {102, 34}, {108, 36}, {114, 38}, {120, 40}, {126, 42}, {132, 44},
    {-61, -93}, {-38, -50}, {-14, 8}, {-12, 31}, {-11, 48}, {-10, 64}, {-10, 75}, {-7, 80},
    {-6, 83}, {-4, 87}, {-2, 90}, {0, 95}, {4, 99}, {8, 98}, {2, 101}, {27, 54},
    {30, 60}, {33, 66}, {36, 72}, {39, 78}, {42, 84}, {45, 90}, {48, 96}, {51, 102},
    {54, 108}, {57, 114}, {60, 120}, {63, 126}, {-27, -27}, {-31, -28}, {-9, -65}, {-4, -34},
    {-1, 22}, {2, 14}, {4, 22}, {5, 51}, {5, 65}, {6, 78}, {8, 92}, {8, 102},
    {9, 105}, {10, 111}, {8, 120}, {8, 123}, {9, 124}, {6, 134}, {5, 132}, {11, 125},
    {9, 123}, {24, 97}, {21, 99}, {43, 64}, {47, 53}, {51, 20}, {43, 41}, {47, -19},
    {0, 0}, {0, 63}, {0, 60}, {-2, 50}, {-7, 49}, {-7, 42}, {-4, 31}, {-12, 33},
    {0, 0}, {-2, 46}, {-3, 35}, {-7, 38}, {-5, 35}, {-8, 33}, {-5, 29}, {-4, 29},
    {0, 0}, {-14, 82}, {-16, 83}, {-9, 78}, {-10, 81}, {-10, 81}, {-7, 83}, {-12, 84},
    {0, 0}, {12, 128}, {7, 134}, {3, 146}, {4, 146}, {1, 159}, {4, 159}, {-5, 172},
    {0, 0}, {17, 37}, {12, 40}, {3, 58}, {-2, 62}, {-4, 53}, {-7, 43}, {-9, 34},
    {0, 0}, {-5, 29}, {13, 29}, {-2, 41}, {-4, 43}, {-4, 42}, {-4, 39}, {-6, 35},
    {0, 0}, {-12, 81}, {-14, 68}, {-12, 79}, {-13, 82}, {-15, 87}, {-19, 87}, {-24, 86},
    {0, 0}, {0, 0}, {23, 175}, {8, 184}, {7, 172}, {4, 155}, {1, 139}, {-7, 129},
    {14, 11}, {27, 60}, {-5, -8}, {-14, -15}, {-15, -12}, {-2, -3}, {0, -11}, {0, 0},
    {0, 0}, {12, 17}, {10, 13}, {13, 18}, {21, 30}, {74, 42}, {0, 0}, {0, 0},
    {4, 0}, {4, 6}, {6, 9}, {16, 19}, {49, 56}, {69, 131}, {0, 0}, {0, 0},
    {-3, 14}, {-2, 25}, {4, 42}, {24, 74}, {53, 118}, {70, 152}, {0, 0}, {0, 0},
    {-2, 5}, {-3, 2}, {1, 4}, {-3, 13}, {-4, 24}, {99, 45}, {0, 0}, {0, 0},
    {-68, 30}, {-55, 21}, {-63, 33}, {-44, 55}, {-30, 67}, {-61, 139}, {0, 0}, {0, 0},
    {0, 0}, {-2, -10}, {13, -4}, {18, 1}, {32, 16}, {49, 22}, {0, 0}, {-47, 64},
    {-37, 70}, {-7, 22}, {-13, 1}, {-9, -19}, {-11, -25}, {20, -34}, {4, -35}, {-34, -34},
    {4, -35}, {4, -15}, {-3, 8}, {-6, 38}, {-12, 62}, {-9, 67}, {-16, 77}, {9, 14},
    {16, -63}, {0, 0}, {-1, -6}, {3, 3}, {0, 16}, {-1, 34}, {-17, 43}, {36, 72},
    {0, 0}, {3, 47}, {3, 44}, {1, 39}, {-2, 32}, {-5, 24}, {-5, 19}, {-6, 12},
    {-10, 18}, {-12, 7}, {28, 1}, {20, -2}, {20, 9}, {22, 13}, {4, 11}, {2, 7},
    {0, 0}, {42, 22}, {32, 36}, {48, 31}, {39, -5}, {0, 0}, {-1, 12}, {9, 25},
    {25, 14}, {41, 22}, {35, 23}, {0, 0}, {1, 14}, {4, 13}, {8, 11}, {-18, -4},
    {48, 43}, {0, 0}, {31, 0}, {57, -9}, {104, -16}, {56, 12}, {0, 0}, {0, 0},
    {17, 35}, {21, 18}, {18, 23}, {17, 4}, {7, 2}, {0, 0}, {12, 20}, {5, 9},
    {-1, 10}, {0, -1}, {-3, 2}, {-10, 4}, {-6, 6}, {-7, -10}, {-8, 15}, {-8, 6},
    {2, 9}, {0, -11}, {4, 2}, {-19, 6}, {-1, 6}, {-17, -18}, {-1, 11}, {16, 4},
    {6, 4}, {6, -12}, {3, -1}, {-24, 1}, {7, -2}, {3, 2}, {5, -10}, {6, 2},
    {10, 10}, {16, -9}, {-1, -3}, {0, 0}, {4, 4}, {-3, -2}, {3, 2}, {0, 0},
    {4, 9}, {0, -5}, {-1, 4}, {-8, 5}, {-9, 11}, {-11, -12}, {-24, 45}, {8, -14},
    {5, 6}, {-8, -16}, {6, -5}, {-6, -5}, {6, -11}, {0, 0}, {-14, -13}, {-3, -3},
    {12, 13}, {10, -12}, {8, -1}, {0, 0}, {8, -7}, {7, -27}, {8, 4}, {0, 0},
    {18, 9}, {20, -1}, {2, 0}, {0, 0}, {24, 1}, {-3, -1}, {0, 0}, {0, 0},
    {-24, 22}, {0, 0}, {4, -6}, {0, 0}, {-2, 0}, {0, 0}, {-5, -12}, {0, 0},
    {0, 0}, {0, 0}, {0, 0}, {0, 0}, {0, 0}, {0, 0}, {0, 0}, {0, 0},
    {1, 2}, {0, 0}, {10, -32}, {0, 0}, {9, -12}, {0, 0}, {0, 0}, {0, 0},
    {0, 0}, {0, 0}, {0, 0}, {0, 0}, {0, 0}, {0, 0}, {0, 0}, {0, 0},
    {-3, 9}, {0, 0}, {-7, -12}, {0, 0}, {5, -15}, {0, 0}, {8, -4}, {0, 0},
    {0, 0}, {0, 0}, {0, 0}, {0, 0}, {0, 0}, {0, 0}, {0, 0}, {0, 0},
    {0, 3}, {0, 0}, {0, 0}, {0, 0}, {-21, -11}, {0, 0}, {0, 0}, {0, 0},
    {0, 0}, {0, 0}, {0, 0}, {0, 0}, {0, 0}, {0, 0}, {0, 0}, {0, 0},
    {-6, -11}, {1, -12}, {0, -3}, {0, 0}, {7, -4}, {3, -1}, {0, 0}, {-33, -22},
    {-27, -9}, {-20, -3}, {-7, -3}, {-10, 5}, {-22, 20}, {0, 0}, {-7, 9}, {-21, -5},
    {-385, 58}, {-59, -38}, {-28, -28}, {-22, -9}, {-16, 15}, {-2, 32}, {12, 55}, {23, 79},
    {38, 102}, {-389, 33}, {-72, -25}, {-34, -15}, {-18, -7}, {-7, 5}, {4, 21}, {15, 37},
    {27, 60}, {41, 80}, {-85, -11}, {-88, -19}, {-99, 20}, {-75, 32}, {-44, 41}, {-20, 51},
    {7, 65}, {34, 80}, {59, 99}, {-17, -220}, {-208, -1}, {-165, 38}, {-116, 71}, {-69, 97},
    {-24, 118}, {19, 155}, {69, 170}, {110, 234}, {-63, 103}, {2, 59}, {31, 15}, {41, -6},
    {27, -10}, {12, -13}, {-23, -11}, {-25, -14}, {-23, -58}, {-7, -52}, {-7, -30}, {-7, 22},
    {-3, 50}, {-17, 62}, {14, 62}, {27, 43}, {0, 0}, {-6, -13}, {-3, -18}, {0, -1},
    {-9, 27}, {-6, 14}, {0, 0}, {9, -16}, {-7, -6}, {-6, 7}, {13, 8}, {4, 18},
    {11, 34}, {0, 0}, {8, 65}, {25, 22}, {0, 0}, {-25, 5}, {-58, 14}, {-61, 10},
    {-67, 8}, {-71, 7}, {-70, 5}, {-65, 5}, {0, 0}, {-62, -25}, {-41, 0}, {-56, 9},
    {-56, 11}, {-55, 15}, {-56, 19}, {-54, 21}, {0, 0}, {-1, 9}, {-7, -4}, {-13, 17},
    {5, 49}, {0, 0}, {8, -5}, {20, 40}, {16, 39}, {42, 26}, {23, 26}, {0, 0},
    {-12, -20}, {-9, 3}, {5, -3}, {0, 0}, {38, -4}, {18, 2}, {1, 27}, {14, 12},
    {54, 32}, {0, 0}, {0, 0}, {0, 0}, {20, 55}, {16, 74}, {16, 15}, {-18, -35},
    {0, 0}, {18, 43}, {-12, -1}, {-6, 10}, {-3, 19}, {3, 22}, {4, 23}, {8, 20},
    {0, 0}, {16, -10}, {4, 3}, {-5, 7}, {-17, 7}, {-34, -4}, {-3, -3}, {0, 0},
    {0, 0}, {0, 0}
};

constexpr int dangerWeights[DangerCount] = {10, 15, 11, 14, 6, 6, 6, 3, 65, 40, 74, 54, 66, 54, 60, 44, -31, -8, 8, 20, -6, 19};

constexpr int fullPhase = 24;
constexpr int dangerKnee = 200;

constexpr Bitboard fileA = 0x0101010101010101ULL;
constexpr Bitboard darkSquares = 0xAA55AA55AA55AA55ULL;

Bitboard adjacentFiles[64], passedSpan[2][64], supportSpan[2][64], wideRing[64];

constexpr int relative(Color color, int square) { return color == White ? square : square ^ 56; }
constexpr int mirrored(int square) { return square / 8 * 4 + std::min(square % 8, 7 - square % 8); }
constexpr Bitboard forwardOne(Color color, Bitboard b) { return color == White ? b << 8 : b >> 8; }

std::uint8_t distances[64][64];

inline int distance(int a, int b) { return distances[a][b]; }

Bitboard pawnControlOf(Color color, Bitboard pawns) {
    const Bitboard west = pawns & ~fileA, east = pawns & ~(fileA << 7);
    return color == White ? west << 7 | east << 9 : west >> 9 | east >> 7;
}

void initEvaluation() {
    for (int square = 0; square < 64; ++square) {
        for (int piece = Pawn; piece <= King; ++piece) {
            const Score value = weights[PlacementTerm + piece * 32 + mirrored(square)];
            placement[White][piece][square] = value;
            placement[Black][piece][square ^ 56] = Score{} - value;
        }
        const int file = square % 8;
        adjacentFiles[square] = (file > 0 ? fileA << (file - 1) : 0) | (file < 7 ? fileA << (file + 1) : 0);
        const Bitboard files = adjacentFiles[square] | fileA << file;
        for (int other = 0; other < 64; ++other) {
            distances[square][other] = std::uint8_t(std::max(std::abs(file - other % 8), std::abs(square / 8 - other / 8)));
            wideRing[square] |= distance(square, other) == 2 ? bit(other) : 0;
            if (!(files & bit(other))) continue;
            passedSpan[White][square] |= other / 8 > square / 8 ? bit(other) : 0;
            passedSpan[Black][square] |= other / 8 < square / 8 ? bit(other) : 0;
        }
        for (Color color : {White, Black}) supportSpan[color][square] = adjacentFiles[square] & ~passedSpan[color][square];
    }
}

struct PawnEntry {
    std::uint64_t key = 0;
    Score totals[2];
    int danger[2] = {};
    Bitboard passed = 0;
};

PawnEntry pawnTable[1 << 13];

struct Evaluation {
    const Board& board;
    const Bitboard all;
    Score totals[2];
    int danger[2] = {};
    Bitboard army[2] = {}, attacks[2] = {}, attacksTwice[2] = {}, minorAttacks[2] = {}, rookAttacksOf[2] = {}, queenAttacks[2] = {};
    Bitboard pawnControl[2] = {}, bishopReach[2] = {}, knightReach[2] = {};
    Bitboard passed = 0;
    int hunters[2] = {};

    explicit Evaluation(const Board& position) : board(position), all(position.occupied()) {
        for (Color color : {White, Black}) {
            const int king = board.king(color);
            pawnControl[color] = pawnControlOf(color, board.of(color, Pawn));
            army[color] = pawnControl[color];
            attacks[color] = kingAttacks[king] | pawnControl[color];
            attacksTwice[color] = kingAttacks[king] & pawnControl[color];
        }
    }

    void add(Color us, int term, int count = 1) {
        totals[us] += weights[term] * count;
    }

    void endanger(Color us, int term, int count = 1) {
        danger[us] += dangerWeights[term] * count;
    }

    template <Piece piece>
    void pieces(Color us) {
        const Color them = !us;
        const Bitboard ownPawns = board.of(us, Pawn), enemyPawns = board.of(them, Pawn);
        const Bitboard useful = ~(pawnControl[them] | (ownPawns & forwardOne(them, all)) | board.of(us, King));
        const int ownKing = board.king(us), enemyKing = board.king(them), pawnCount = std::popcount(ownPawns);

        const int row = piece - Knight;
        Bitboard through = all;
        if (piece == Bishop) through ^= board.of(us, Queen);
        if (piece == Rook) through ^= board.of(us, Queen) | board.of(us, Rook);
        for (Bitboard movers = board.of(us, piece); movers;) {
            const int square = popLowest(movers);
            const Bitboard reach = pieceAttacks(piece, square, through);
            add(us, MobilityTerm + row * 28 + std::popcount(reach & useful));
            add(us, PawnCountTerm + row * 9 + pawnCount);
            add(us, OwnKingTerm + row * 8 + distance(square, ownKing));
            add(us, EnemyKingTerm + row * 8 + distance(square, enemyKing));
            attacksTwice[us] |= attacks[us] & reach;
            attacks[us] |= reach;
            army[us] |= reach;
            (piece <= Bishop ? minorAttacks : piece == Rook ? rookAttacksOf : queenAttacks)[us] |= reach;

            if (piece == Knight) knightReach[us] |= reach;
            if (piece == Bishop) bishopReach[us] |= reach;

            const Bitboard near = reach & kingAttacks[enemyKing], wide = reach & wideRing[enemyKing];
            if (near) {
                endanger(us, AttackerDanger + row);
                ++hunters[us];
            }
            endanger(us, NearDanger, std::popcount(near));
            endanger(us, WideDanger, std::popcount(wide));

            const Bitboard file = fileA << square % 8;
            if (piece == Rook && !(file & ownPawns)) add(us, file & enemyPawns ? HalfOpenFileTerm : OpenFileTerm);
            if (piece <= Bishop) {
                if (relative(us, square) / 8 >= 3 && pawnControl[us] & bit(square)
                    && !(passedSpan[us][square] & adjacentFiles[square] & enemyPawns)) add(us, OutpostTerm + row);
                if (forwardOne(us, bit(square)) & board.pieces[Pawn]) add(us, BehindPawnTerm + row);
            }
            if (piece == Queen) {
                if (bishopAttacks(square, 0) & board.of(them, Bishop)) add(us, QueenLineTerm);
                if (rookAttacks(square, 0) & board.of(them, Rook)) add(us, QueenLineTerm + 1);
            }
            if (piece == Rook && rookAttacks(square, all) & file & board.of(us, Rook)) add(us, RookPairTerm);
            if (piece == Bishop) {
                const Bitboard walls = bishopAttacks(square, board.pieces[Pawn]);
                add(us, BishopLineTerm + std::min(std::popcount(walls) / 2, 7));
                const Bitboard colour = darkSquares & bit(square) ? darkSquares : ~darkSquares;
                add(us, BishopColourTerm + std::popcount(ownPawns & colour));
            }
        }
    }

    void pieces(Color us) {
        pieces<Knight>(us), pieces<Bishop>(us), pieces<Rook>(us), pieces<Queen>(us);
        if (std::popcount(board.of(us, Bishop)) >= 2) add(us, BishopPairTerm);
    }

    void pawns(Color us) {
        const Color them = !us;
        const Bitboard own = board.of(us, Pawn), enemy = board.of(them, Pawn);
        const Bitboard phalanx = (own & ~fileA) >> 1 | (own & ~(fileA << 7)) << 1;
        const int forward = us == White ? 8 : -8;

        for (Bitboard pawns = own; pawns;) {
            const int square = popLowest(pawns), next = square + forward;
            const int rank = relative(us, square) / 8;
            const Bitboard ahead = passedSpan[us][square] & fileA << square % 8;
            const bool open = !(ahead & enemy);
            const bool supported = pawnControl[us] & bit(square);

            if (!(adjacentFiles[square] & own)) add(us, IsolatedTerm + open);
            else if (std::popcount(pawnAttacks[us][next] & enemy) > std::popcount(pawnAttacks[them][next] & own)) add(us, BackwardTerm + open);
            if (ahead & own) add(us, DoubledTerm);
            add(us, PawnKingTerm + distance(square, board.king(us)));
            add(us, PawnEnemyKingTerm + distance(square, board.king(them)));
            if (pawnAttacks[us][square] & enemy) add(us, LeverTerm + rank);
            if (supported) add(us, SupportedTerm + rank);
            if (phalanx & bit(square)) add(us, PhalanxTerm + rank);
            if (!open || ahead & own) continue;

            const Bitboard guards = passedSpan[us][square] & enemy;
            if (guards) {
                if (std::popcount(supportSpan[us][square] & own) >= std::popcount(guards)) add(us, CandidateTerm + rank);
                continue;
            }
            add(us, PassedTerm + rank);
            if (supported) add(us, PassedSupportedTerm + rank);
            passed |= bit(square);
        }
    }

    void passers(Color us) {
        const Color them = !us;
        const int forward = us == White ? 8 : -8;
        for (Bitboard pawns = passed & board.colors[us]; pawns;) {
            const int square = popLowest(pawns), next = square + forward;
            const int rank = relative(us, square) / 8;
            const Bitboard ahead = passedSpan[us][square] & fileA << square % 8;
            if (!(all & bit(next))) add(us, PassedFreeTerm + rank);
            if (!(ahead & (attacks[them] | all))) add(us, PassedSafeTerm + rank);
            if (const Bitboard blocker = bit(next) & board.colors[them]) add(us, BlockerTerm + int(board.squares[lowest(blocker)]));
            if (passed & board.colors[us] & adjacentFiles[square] & (0xFFULL << square / 8 * 8 | 0xFFULL << next / 8 * 8))
                add(us, JoinedPassersTerm + rank);
            if (rank < 3) continue;
            if (rank >= 5) {
                add(us, LateOwnKingTerm + distance(board.king(us), next));
                add(us, LateEnemyKingTerm + distance(board.king(them), next));
                if (us == board.turn && !((all | attacks[them]) & bit(next))) add(us, PushPassedTerm);
            }
            add(us, PassedOwnKingTerm + distance(board.king(us), next));
            add(us, PassedEnemyKingTerm + distance(board.king(them), next));
            const Bitboard behind = rookAttacks(square, all) & passedSpan[them][square] & fileA << square % 8 & board.pieces[Rook];
            if (behind) add(us, RookBehindTerm + bool(behind & board.colors[them]));
        }
    }

    void shelter(Color us) {
        const Color them = !us;
        const int king = board.king(us), file = king % 8, side = file < 4 ? 1 : -1;
        const Bitboard ownPawns = board.of(us, Pawn), enemyPawns = board.of(them, Pawn);
        int pattern = 0;
        for (int i = 0; i < 6; ++i) {
            const int coverFile = file + side * (i % 3 - 1), coverRank = king / 8 + (us == White ? 1 : -1) * (1 + i / 3);
            if (setup::onBoard(coverFile, coverRank) && ownPawns & bit(coverRank * 8 + coverFile)) pattern |= 1 << i;
        }
        add(us, CoverTerm + (file == 0 || file == 7) * 64 + pattern);

        const Bitboard wing = adjacentFiles[king] | fileA << file;
        for (Bitboard stormers = enemyPawns & passedSpan[us][king]; stormers;) {
            const int square = popLowest(stormers), steps = std::abs(square / 8 - king / 8) - 1;
            add(us, (pawnAttacks[them][square] & ownPawns & wing ? StormContactTerm : StormTerm) + steps);
        }
        for (int near = std::max(file - 1, 0); near <= std::min(file + 1, 7); ++near)
            if (!(fileA << near & passedSpan[us][king] & ownPawns)) endanger(them, ShelterDanger);
        const Bitboard column = fileA << king % 8;
        if (!(column & board.of(us, Pawn))) add(us, KingFileTerm + !(column & board.of(them, Pawn)));
    }

    void threats(Color us) {
        const Color them = !us;
        const Bitboard enemy = board.colors[them] & ~board.of(them, King);
        const Bitboard loose = enemy & attacks[us] & ~attacks[them];
        const Bitboard free = ~all & ~pawnControl[them];
        const Bitboard pushes = pawnControlOf(us, forwardOne(us, board.of(us, Pawn)) & free & (pawnControl[us] | ~attacks[them]));
        const Bitboard officers = enemy & ~board.pieces[Pawn];

        for (Piece piece : {Pawn, Knight, Bishop, Rook, Queen}) {
            const Bitboard targets = enemy & board.pieces[piece] & attacks[us];
            if (!targets) continue;
            if (piece != Pawn) add(us, PawnThreatTerm + int(piece), std::popcount(targets & pawnControl[us]));
            add(us, MinorThreatTerm + int(piece), std::popcount(targets & minorAttacks[us]));
            add(us, RookThreatTerm + int(piece), std::popcount(targets & rookAttacksOf[us]));
            add(us, KingThreatTerm + int(piece), std::popcount(targets & kingAttacks[board.king(us)] & ~attacks[them]));
            add(us, HangingTerm + int(piece), std::popcount(targets & loose));
        }
        add(us, PushThreatTerm, std::popcount(pushes & officers & ~pawnControl[us]));
        if (us == board.turn) add(us, HangingTurnTerm, std::popcount(officers & (loose | pawnControl[us])));
        const Bitboard strained = officers & attacks[us] & attacks[them] & ~attacksTwice[them];
        const int strainCount = std::popcount(strained);
        for (Piece piece : {Knight, Bishop, Rook, Queen}) {
            for (Bitboard movers = strainCount >= 2 ? board.of(them, piece) : 0; movers;) {
                const int square = popLowest(movers);
                if (std::popcount(pieceAttacks(piece, square, all) & strained) >= 2) add(us, TiedDefenderTerm + int(piece));
            }
            add(us, ContestedTerm + int(piece), std::popcount(board.of(them, piece) & attacksTwice[us] & ~pawnControl[them]));
        }
        for (Bitboard hidden = pinnedPieces(them); hidden;) add(us, PinnedTerm + int(board.squares[popLowest(hidden)]));
        add(us, KingPawnsTerm + std::popcount(board.of(us, Pawn) & kingAttacks[board.king(us)]));
        add(us, LoneDefenderTerm, strainCount);

        add(us, TempoTerm, us == board.turn);
    }

    Bitboard pinnedPieces(Color owner) const {
        const int king = board.king(owner);
        const Bitboard rivals = board.colors[!owner], own = board.colors[owner];
        Bitboard found = 0;
        Bitboard far = rivals & ((rookAttacks(king, rivals) & (board.pieces[Rook] | board.pieces[Queen]))
                               | (bishopAttacks(king, rivals) & (board.pieces[Bishop] | board.pieces[Queen])));
        while (far) {
            const Bitboard blockers = between[king][popLowest(far)] & own;
            if (std::popcount(blockers) == 1) found |= blockers;
        }
        return found;
    }

    void kingDanger(Color us) {
        const Color them = !us;
        const int king = board.king(them);
        const Bitboard straight = rookAttacks(king, all), diagonal = bishopAttacks(king, all);
        const Bitboard landing = ~board.colors[us] & ~pawnControl[them];
        const Bitboard backed = landing & attacks[them] & attacksTwice[us] & ~attacksTwice[them];
        const Bitboard checks[] = {knightReach[us] & knightAttacks[king], bishopReach[us] & diagonal, rookAttacksOf[us] & straight,
                                   queenAttacks[us] & (straight | diagonal)};
        for (int row = 0; row < 4; ++row) {
            if (!(checks[row] & landing)) continue;
            endanger(us, FreeCheckDanger + row, std::min(std::popcount(checks[row] & landing & ~attacks[them]), 3));
            endanger(us, BackedCheckDanger + row, std::min(std::popcount(checks[row] & backed), 3));
        }
        endanger(us, BareDanger, std::popcount(kingAttacks[king] & attacks[us] & ~army[them]));
        if (!board.of(us, Queen)) endanger(us, NoQueenDanger);
        endanger(us, GuardDanger, std::popcount(kingAttacks[king] & minorAttacks[them]));
        endanger(us, PairDanger, hunters[us] * (hunters[us] - 1) / 2);
        endanger(us, BaseDanger);
        endanger(us, EscapeDanger, std::popcount(kingAttacks[king] & ~board.colors[them] & ~attacks[us]));
        endanger(us, TurnDanger, us == board.turn);
        const int peril = std::max(danger[us], 0);
        const int force = peril < dangerKnee ? peril * peril / dangerKnee : 2 * peril - dangerKnee;
        totals[us] += {force, force / 6};
    }

    int weight(Color color) const {
        int total = 0;
        for (Piece piece : {Knight, Bishop, Rook, Queen}) total += material[piece].end() * std::popcount(board.of(color, piece));
        return total;
    }

    bool cannotWin(Color strong) const {
        const Color weak = !strong;
        const Bitboard pawns = board.of(strong, Pawn), bishops = board.of(strong, Bishop);
        if (board.of(strong, Rook) | board.of(strong, Queen)) return false;
        if (!pawns) {
            const int minors = std::popcount(bishops | board.of(strong, Knight));
            return minors <= 1 || (minors == 2 && !bishops && board.colors[weak] == board.of(weak, King));
        }

        const bool onEdge = !(pawns & ~fileA) || !(pawns & ~(fileA << 7));
        if (!onEdge || board.of(strong, Knight) || board.of(weak, Pawn)) return false;
        const int corner = lowest(pawns) % 8 + (strong == White ? 56 : 0);
        const Bitboard cornerColour = darkSquares & bit(corner) ? darkSquares : ~darkSquares;
        return !(bishops & cornerColour) && distance(board.king(weak), corner) <= 1;
    }

    void structure() {
        const std::uint64_t key = board.pawnKey ^ pieceKeys[White][King][board.king(White)] ^ pieceKeys[Black][King][board.king(Black)];
        PawnEntry& entry = pawnTable[key % std::size(pawnTable)];
        const Score before[] = {totals[White], totals[Black]};
        const int dangerBefore[] = {danger[White], danger[Black]};
        if (entry.key == key) {
            for (Color color : {White, Black}) {
                totals[color] += entry.totals[color];
                danger[color] += entry.danger[color];
            }
            passed = entry.passed;
            return;
        }
        for (Color color : {White, Black}) {
            pawns(color);
            shelter(color);
        }
        entry.key = key;
        entry.passed = passed;
        for (Color color : {White, Black}) {
            entry.totals[color] = totals[color] - before[color];
            entry.danger[color] = danger[color] - dangerBefore[color];
        }
    }

    int run() {
        for (Color color : {White, Black}) pieces(color);
        structure();
        for (Color color : {White, Black}) {
            passers(color);
            threats(color);
        }
        for (Color color : {White, Black}) kingDanger(color);
        Score score = totals[White] - totals[Black] + board.placed;

        int end = score.end();
        const Color strong = end > 0 ? White : Black, weak = !strong;
        const int strongWeight = weight(strong), weakWeight = weight(weak);
        int scale = 64;
        const Bitboard strongPawns = board.of(strong, Pawn), bishops = board.pieces[Bishop];
        if (cannotWin(strong)) scale = 0;
        else if (board.colors[weak] == board.of(weak, King) && strongWeight > material[Bishop].end()) {
            const int king = board.king(weak), other = board.king(strong);
            const int file = std::min(king % 8, 7 - king % 8), rank = std::min(king / 8, 7 - king / 8);
            int corner = file + rank;
            if (strongWeight <= material[Knight].end() + material[Bishop].end() && board.of(strong, Knight) && !strongPawns) {
                const bool dark = bishops & darkSquares;
                corner = std::min(distance(king, dark ? 0 : 7), distance(king, dark ? 63 : 56)) * 2;
            }
            const int drive = 400 + 15 * (6 - corner) + 8 * (7 - distance(king, other));
            end += strong == White ? drive : -drive;
        }
        else if (!strongPawns) scale = std::clamp((strongWeight - weakWeight) / 6 - 30, 6, 64);
        else {
            int files = 0;
            for (int file = 0; file < 8; ++file) files += bool(strongPawns & fileA << file);
            scale = std::min(64, 42 + 4 * files + 3 * std::popcount(passed & strongPawns));
            const bool opposite = std::popcount(bishops & board.colors[White]) == 1 && std::popcount(bishops & board.colors[Black]) == 1
                               && std::popcount(bishops & darkSquares) == 1;
            if (opposite) scale -= board.pieces[Knight] | board.pieces[Rook] | board.pieces[Queen] ? 8 : 26;
        }
        if (!scale) return 0;
        end = end * scale / 64;

        const int middle = std::min(board.phase, fullPhase);
        int total = (score.middle() * middle + end * (fullPhase - middle)) / fullPhase;
        return board.turn == White ? total : -total;
    }
};

alignas(64) constexpr unsigned char endgameFile[] = {
#embed "endgame.net"
};

struct EndgameNet {
    static constexpr int width = 64, middle = 32, types = 16;
    static constexpr int touchInputs = 12 * 4 * 64, offsetInputs = 12 * 15 * 15;
    static constexpr int inputs = touchInputs + 2 * offsetInputs;

    struct Verdict {
        float lead, away;
    };

    struct Tail {
        std::int16_t start[width];
        float bias[types][middle];
        float outer[types][middle][4];
        float outerBias[types][4];
    };

    static constexpr std::size_t tableSize = std::size_t(2) * inputs * width, innerSize = std::size_t(types) * middle * 2 * width;
    static_assert(sizeof endgameFile == tableSize + innerSize + sizeof(Tail));

    const std::int8_t* table = reinterpret_cast<const std::int8_t*>(endgameFile);
    std::int16_t inner[types][middle][2 * width];
    Tail tail;

    EndgameNet() {
        std::copy_n(table + tableSize, innerSize, &inner[0][0][0]);
        std::memcpy(&tail, endgameFile + tableSize + innerSize, sizeof tail);
    }

    static int typeOf(const Board& board) {
        const Bitboard* all = board.pieces;
        const Bitboard minors = all[Knight] | all[Bishop];
        auto shared = [&](Bitboard set) { return set & board.colors[White] && set & board.colors[Black]; };
        const bool bare = std::popcount(board.colors[White]) == 1 || std::popcount(board.colors[Black]) == 1;
        if (all[Pawn]) {
            if (all[Queen]) return shared(all[Queen]) ? 9 : 10;
            if (all[Rook]) return shared(all[Rook]) ? 11 : 12;
            const Bitboard owner = board.colors[all[Knight] & board.colors[White] ? White : Black];
            if (!all[Bishop] && std::popcount(all[Knight]) == 2 && !shared(all[Knight]) && !(all[Pawn] & owner)) return 4;
            return shared(minors) ? 13 : minors ? 14 : 15;
        }
        if (all[Queen]) {
            if (all[Rook] && !bare && std::popcount(board.occupied()) == 4) return 2;
            return shared(all[Queen]) ? 6 : bare ? 5 : 7;
        }
        if (all[Rook]) return bare ? 5 : 8;
        if (!bare) return 3;
        return std::popcount(all[Knight]) == 1 && std::popcount(all[Bishop]) == 1 ? 0 : 1;
    }

    void view(const Board& board, Color us, const Bitboard* attacks, std::int16_t* out) const {
        const bool free = !board.pieces[Pawn];
        const int king = board.king(us) ^ (us == White ? 0 : 56);
        const int flip = (us == White ? 0 : 56) ^ (king % 8 > 3 ? 7 : 0) ^ (free && king / 8 > 3 ? 56 : 0);
        const int turned = board.king(us) ^ flip;
        const bool swap = free && turned / 8 > turned % 8;
        auto place = [&](int square) {
            square ^= flip;
            return swap ? square % 8 * 8 + square / 8 : square;
        };
        const int own = place(board.king(us)), enemy = place(board.king(!us));
        const std::int8_t* rows = table + (free ? inputs * width : 0);
        auto take = [&](int input) {
            const std::int8_t* row = rows + input * width;
            for (int i = 0; i < width; ++i) out[i] += row[i];
        };

        std::copy_n(tail.start, width, out);
        for (Color side : {us, !us})
            for (Bitboard men = board.colors[side]; men;) {
                const int from = popLowest(men), square = place(from), code = board.squares[from] + (side == us ? 0 : 6);
                const int touched = int(attacks[!side] >> from & 1) + 2 * int(attacks[side] >> from & 1);
                auto offset = [&](int other) { return code * 225 + (square / 8 - other / 8 + 7) * 15 + square % 8 - other % 8 + 7; };
                take((code * 4 + touched) * 64 + square);
                take(touchInputs + offset(enemy));
                take(touchInputs + offsetInputs + offset(own));
            }
        for (int i = 0; i < width; ++i) out[i] = std::clamp<std::int16_t>(out[i], 0, 127);
    }

    Verdict judge(const Board& board, const Bitboard* attacks) const {
        std::int16_t views[2 * width];
        view(board, board.turn, attacks, views);
        view(board, !board.turn, attacks, views + width);
        const int type = typeOf(board);
        float out[4];
        std::copy_n(tail.outerBias[type], 4, out);
        for (int j = 0; j < middle; ++j) {
            int sum = 0;
            for (int i = 0; i < 2 * width; ++i) sum += inner[type][j][i] * views[i];
            const float value = std::clamp(float(sum) / (127 * 64) + tail.bias[type][j], 0.0f, 1.0f);
            for (int k = 0; k < 4; ++k) out[k] += value * tail.outer[type][j][k];
        }
        const float loss = std::exp(out[0] - out[1]), win = std::exp(out[2] - out[1]);
        return {(win - loss) / (1 + win + loss), std::expm1(std::clamp(out[3], 0.0f, 1.05f) * std::log(101.0f))};
    }
};

const EndgameNet endgameNet;
constexpr int netMen = 7, exactMen = 5, winning = 1500;

bool settled(const Board& board, int score) {
    return std::abs(score) >= winning && std::popcount(board.occupied()) <= exactMen;
}

int endgameScore(const Board& board, const Bitboard* attacks, int score) {
    const auto [lead, away] = endgameNet.judge(board, attacks);
    const float sure = std::abs(lead);
    const float gentle = lead * 150 + ((score > 0) == (lead > 0) ? score * sure : 0);
    if (std::popcount(board.occupied()) > exactMen || sure <= 0.97f) return int(gentle);

    int left = 4 * std::popcount(board.occupied() & ~board.pieces[Pawn] & ~board.pieces[King]);
    for (Bitboard pawns = board.pieces[Pawn]; pawns;) {
        const int square = popLowest(pawns);
        left += 5 + (board.colors[White] & bit(square) ? 7 - square / 8 : square / 8);
    }
    const float trust = std::min((sure - 0.97f) * 100, 1.0f);
    return int(gentle * (1 - trust) + trust * lead * (winning + 15 * (100 - away) + 300 * (33 - left)));
}

struct CachedScore {
    std::uint64_t key = 0;
    int score = 0;
    Bitboard attacks[2] = {};
};

CachedScore scoreCache[1 << 16];

void prepare(std::uint64_t key) { __builtin_prefetch(&scoreCache[key % std::size(scoreCache)]); }

int evaluate(const Board& board) {
    CachedScore& cached = scoreCache[board.key % std::size(scoreCache)];
    if (cached.key != board.key) {
        Evaluation evaluation(board);
        int score = evaluation.run();
        const int men = std::popcount(board.occupied());
        if (men > 2 && men <= netMen) score = endgameScore(board, evaluation.attacks, score);
        cached = {board.key, score, {evaluation.attacks[White], evaluation.attacks[Black]}};
    }
    return cached.score;
}

Bitboard attackedBy(const Board& board, Color color) {
    const CachedScore& cached = scoreCache[board.key % std::size(scoreCache)];
    if (cached.key == board.key) return cached.attacks[color];
    Bitboard reach = pawnControlOf(color, board.of(color, Pawn));
    for (Bitboard movers = board.colors[color] & ~board.pieces[Pawn]; movers;) {
        const int square = popLowest(movers);
        reach |= pieceAttacks(board.squares[square], square, board.occupied());
    }
    return reach;
}

std::uint64_t perft(const Board& board, int depth) {
    if (depth == 0) return 1;
    MoveList moves = board.moves();
    if (depth == 1) return moves.size;
    std::uint64_t nodes = 0;
    for (Move move : moves) {
        Board next = board;
        next.play(move);
        nodes += perft(next, depth - 1);
    }
    return nodes;
}

struct Game {
    Board board;
    std::vector<std::uint64_t> keys = {board.key};

    void set(std::istream& input) {
        std::string word, fen;
        input >> word;
        if (word == "fen")
            while (input >> word && word != "moves") fen += word + ' ';
        else input >> word;

        if (!fen.empty() && !Board::legible(fen)) return;
        board = Board(fen.empty() ? startFen : fen);
        keys = {board.key};
        while (input >> word) {
            if (word == "--") {
                board.playNull();
                keys.push_back(board.key);
                continue;
            }
            for (Move move : board.moves()) {
                if (move.text() != word) continue;
                board.play(move);
                keys.push_back(board.key);
                break;
            }
        }
    }
};

Limits parseLimits(std::istream& input, Color turn, int reserve) {
    Limits limits;
    std::optional<std::int64_t> time;
    std::int64_t increment = 0, movesToGo = 25;
    std::string word;
    while (input >> word) {
        if (word == "depth") input >> limits.depth;
        else if (word == "nodes") input >> limits.nodes;
        else if (word == "movetime") input >> limits.hard;
        else if (word == (turn == White ? "wtime" : "btime")) input >> time.emplace();
        else if (word == (turn == White ? "winc" : "binc")) input >> increment;
        else if (word == "movestogo") input >> movesToGo;
    }
    limits.depth = std::clamp(limits.depth, 1, maxPly - 1);
    if (time) {
        const std::int64_t left = std::max<std::int64_t>(*time - reserve, 1);
        limits.soft = std::min(left / std::clamp<std::int64_t>(movesToGo, 1, 25) + increment * 3 / 4, left / 2);
        limits.hard = std::min(limits.soft * 5, left * 3 / 5);
    }
    return limits;
}

void init() {
    initEvaluation();
    initBoard();
}

#ifdef __EMSCRIPTEN__

#include <emscripten.h>

std::string moveName(const Board& board, Move move) {
    const int from = move.from(), to = move.to();
    const Piece piece = board.squares[from];
    std::string name;
    if (move.kind() == Castle) name = to > from ? "O-O" : "O-O-O";
    else {
        const bool captures = board.captured(move) != Empty;
        if (piece != Pawn) {
            name = char(std::toupper(pieceLetters[piece]));
            bool shared = false, sameFile = false, sameRank = false;
            for (Move other : board.moves()) {
                if (other.to() != to || other.from() == from || board.squares[other.from()] != piece) continue;
                shared = true;
                sameFile |= other.from() % 8 == from % 8;
                sameRank |= other.from() / 8 == from / 8;
            }
            if (shared && (!sameFile || sameRank)) name += squareName(from)[0];
            if (sameFile) name += squareName(from)[1];
        }
        else if (captures) name = squareName(from)[0];
        if (captures) name += 'x';
        name += squareName(to);
        if (move.kind() == Promotion) name += std::string("=") + char(std::toupper(pieceLetters[move.promotion()]));
    }
    Board next = board;
    next.play(move);
    if (next.inCheck()) name += next.moves().size ? '+' : '#';
    return name;
}

std::string result(const Game& game) {
    const Board& board = game.board;
    if (!board.moves().size) return !board.inCheck() ? "1/2-1/2" : board.turn == White ? "0-1" : "1-0";
    const Bitboard minors = board.pieces[Knight] | board.pieces[Bishop], bishops = board.pieces[Bishop];
    const bool onlyMinors = !(board.pieces[Pawn] | board.pieces[Rook] | board.pieces[Queen]);
    const bool oneColour = !(bishops & darkSquares) || !(bishops & ~darkSquares);
    const bool bare = onlyMinors && (std::popcount(minors) <= 1 || (!board.pieces[Knight] && oneColour));
    const bool repeated = std::count(game.keys.begin(), game.keys.end(), board.key) >= 3;
    return bare || repeated || board.halfmoves >= 100 ? "1/2-1/2" : "*";
}

Game load(const char* position) {
    static const bool ready = (init(), true);
    Game game;
    std::istringstream input(position);
    if (ready) game.set(input);
    return game;
}

extern "C" EMSCRIPTEN_KEEPALIVE const char* inspect(const char* position) {
    static std::string answer;
    const Game game = load(position);
    answer.clear();
    for (int square = 0; square < 64; ++square) {
        const Piece piece = game.board.squares[square];
        const bool white = game.board.colors[White] & bit(square);
        answer += piece == Empty ? '.' : white ? char(std::toupper(pieceLetters[piece])) : pieceLetters[piece];
    }
    answer += game.board.turn == White ? "\nw\n" : "\nb\n";
    answer += game.board.inCheck() ? "check\n" : "\n";
    answer += result(game) + '\n';
    for (Move move : game.board.moves()) answer += move.text() + ' ';
    return answer.c_str();
}

extern "C" EMSCRIPTEN_KEEPALIVE const char* nameMove(const char* position, const char* text) {
    static std::string answer;
    const Game game = load(position);
    answer = text;
    for (Move move : game.board.moves())
        if (move.text() == text) answer = moveName(game.board, move);
    return answer.c_str();
}

extern "C" const char* think(const char* position, int milliseconds, int lineCount) {
    static std::string answer;
    const Game game = load(position);
    static Search search;
    search.stopped = false;
    Limits limits;
    limits.soft = milliseconds;
    limits.hard = 3 * milliseconds;
    search.think(game.board, game.keys, limits, lineCount);
    answer = std::to_string(search.depthReached) + '\n';
    for (const Line& line : search.lines) {
        const std::string text = line.text();
        answer += text.substr(0, text.find(" pv")) + ' ' + line.moves[0].text();
        Board board = game.board;
        for (Move move : line.moves) {
            answer += ' ' + moveName(board, move);
            board.play(move);
        }
        answer += '\n';
    }
    return answer.c_str();
}

#else

constexpr int defaultReserve = 30, maxReserve = 5000, maxMegabytes = 16384;

int main() {
    init();
    static Search search;
    Game game;
    int reserve = defaultReserve;
    std::thread worker;
    auto finish = [&] {
        if (worker.joinable()) worker.join();
    };

    std::string text;
    while (std::getline(std::cin, text)) {
        std::istringstream input(text);
        std::string command;
        input >> command;
        if (command == "uci") {
            std::cout << "id name Birbal 02.06\nid author Himaghna\n"
                      << "option name Hash type spin default " << tableMegabytes << " min 1 max " << maxMegabytes << '\n'
                      << "option name Move Overhead type spin default " << defaultReserve << " min 0 max " << maxReserve << '\n'
                      << "uciok" << std::endl;
        }
        else if (command == "setoption") {
            finish();
            std::string word, name;
            input >> word;
            while (input >> word && word != "value") name += word;
            int value = 0;
            if (!(input >> value)) continue;
            std::transform(name.begin(), name.end(), name.begin(), [](unsigned char letter) { return std::tolower(letter); });
            if (name == "hash") search.resize(std::clamp(value, 1, maxMegabytes));
            else if (name == "moveoverhead") reserve = std::clamp(value, 0, maxReserve);
        }
        else if (command == "isready") std::cout << "readyok" << std::endl;
        else if (command == "stop" || command == "quit") {
            search.stopped = true;
            finish();
            if (command == "quit") return 0;
        }
        else if (command == "ucinewgame") {
            finish();
            search.reset();
        }
        else if (command == "position") {
            finish();
            game.set(input);
        }
        else if (command == "go") {
            finish();
            search.stopped = false;
            worker = std::thread([game, limits = parseLimits(input, game.board.turn, reserve)] {
                Move move = search.think(game.board, game.keys, limits);
                std::cout << "bestmove " << (move == noMove ? "0000" : move.text()) << std::endl;
            });
        }
        else if (command == "eval") std::cout << "eval " << evaluate(game.board) << std::endl;
        else if (command == "perft") {
            int depth = 1;
            input >> depth;
            std::cout << "nodes " << perft(game.board, depth) << std::endl;
        }
    }
    finish();
}

#endif
