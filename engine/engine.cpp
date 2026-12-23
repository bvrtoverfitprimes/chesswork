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
    InvasionTerm,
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
    {82, 107}, {82, 107}, {76, 107}, {76, 107}, {55, 125}, {73, 124}, {63, 134}, {45, 128},
    {58, 120}, {69, 117}, {64, 125}, {62, 122}, {62, 132}, {65, 132}, {82, 119}, {78, 120},
    {71, 143}, {82, 138}, {85, 130}, {90, 122}, {78, 143}, {94, 147}, {74, 149}, {94, 149},
    {101, 145}, {112, 165}, {117, 173}, {118, 160}, {103, 163}, {103, 163}, {121, 163}, {121, 163},
    {303, 276}, {306, 306}, {312, 311}, {308, 319}, {314, 320}, {322, 329}, {322, 296}, {321, 308},
    {318, 309}, {330, 302}, {319, 295}, {324, 310}, {329, 326}, {326, 314}, {333, 310}, {330, 318},
    {343, 320}, {334, 313}, {340, 315}, {339, 326}, {321, 327}, {330, 317}, {336, 315}, {349, 314},
    {312, 325}, {339, 328}, {346, 307}, {356, 330}, {238, 300}, {314, 343}, {249, 344}, {338, 338},
    {323, 342}, {341, 317}, {323, 335}, {329, 321}, {350, 316}, {343, 321}, {345, 317}, {333, 325},
    {342, 327}, {351, 324}, {339, 329}, {337, 332}, {342, 327}, {342, 324}, {335, 334}, {338, 340},
    {336, 325}, {328, 341}, {336, 336}, {339, 344}, {327, 349}, {340, 338}, {340, 343}, {342, 338},
    {308, 352}, {304, 355}, {323, 343}, {312, 350}, {322, 347}, {304, 348}, {280, 361}, {299, 356},
    {476, 543}, {472, 549}, {485, 547}, {486, 547}, {446, 556}, {465, 552}, {474, 557}, {471, 557},
    {449, 566}, {457, 571}, {459, 572}, {460, 571}, {450, 581}, {460, 592}, {453, 592}, {453, 588},
    {466, 584}, {470, 589}, {487, 583}, {483, 582}, {476, 582}, {486, 579}, {494, 579}, {499, 574},
    {486, 580}, {478, 583}, {496, 580}, {506, 576}, {496, 579}, {473, 590}, {477, 589}, {469, 592},
    {993, 991}, {975, 999}, {970, 1012}, {983, 997}, {985, 984}, {982, 990}, {979, 1001}, {975, 1023},
    {978, 1014}, {983, 1010}, {976, 1032}, {971, 1031}, {978, 1020}, {973, 1030}, {961, 1053}, {956, 1064},
    {983, 1014}, {965, 1051}, {965, 1054}, {955, 1073}, {968, 1033}, {982, 1035}, {967, 1057}, {958, 1057},
    {968, 1044}, {962, 1039}, {974, 1038}, {953, 1052}, {986, 1021}, {998, 999}, {1025, 983}, {991, 1010},
    {25, -39}, {13, -22}, {-26, -12}, {-41, -12}, {5, -21}, {-8, -11}, {-36, -3}, {-63, 3},
    {-16, -14}, {-20, -2}, {-37, 1}, {-65, 7}, {-40, -6}, {-38, 6}, {-63, 15}, {-74, 15},
    {-24, -9}, {-67, 26}, {-69, 30}, {-71, 27}, {-105, 18}, {-58, 38}, {-58, 41}, {-86, 41},
    {-125, -28}, {-79, 45}, {-86, 47}, {-94, 46}, {-183, -148}, {-51, 3}, {-50, 24}, {-115, 38},
    {-39, -147}, {-26, -43}, {-16, 10}, {-8, 34}, {-1, 47}, {5, 61}, {12, 69}, {18, 77},
    {22, 74}, {30, 10}, {36, 12}, {42, 14}, {48, 16}, {54, 18}, {60, 20}, {66, 22},
    {72, 24}, {78, 26}, {84, 28}, {90, 30}, {96, 32}, {102, 34}, {108, 36}, {114, 38},
    {120, 40}, {126, 42}, {132, 44}, {138, 46}, {-36, -47}, {-21, -18}, {-12, 3}, {-5, 16},
    {-2, 25}, {2, 32}, {4, 36}, {5, 40}, {7, 42}, {7, 44}, {10, 44}, {16, 40},
    {11, 43}, {10, 36}, {54, 18}, {60, 20}, {66, 22}, {72, 24}, {78, 26}, {84, 28},
    {90, 30}, {96, 32}, {102, 34}, {108, 36}, {114, 38}, {120, 40}, {126, 42}, {132, 44},
    {-61, -90}, {-37, -51}, {-14, 5}, {-11, 30}, {-10, 47}, {-8, 62}, {-9, 73}, {-6, 77},
    {-5, 81}, {-2, 83}, {0, 86}, {2, 90}, {6, 92}, {12, 91}, {4, 94}, {27, 54},
    {30, 60}, {33, 66}, {36, 72}, {39, 78}, {42, 84}, {45, 90}, {48, 96}, {51, 102},
    {54, 108}, {57, 114}, {60, 120}, {63, 126}, {-27, -27}, {-27, -27}, {-7, -57}, {-1, -40},
    {3, 17}, {7, 11}, {9, 24}, {9, 48}, {10, 63}, {10, 75}, {11, 89}, {12, 99},
    {13, 103}, {14, 108}, {13, 115}, {13, 119}, {14, 119}, {12, 125}, {12, 123}, {17, 114},
    {15, 113}, {32, 86}, {26, 89}, {49, 52}, {52, 44}, {55, 14}, {45, 40}, {51, -17},
    {0, 0}, {2, 60}, {2, 57}, {0, 48}, {-5, 47}, {-4, 40}, {-2, 31}, {-9, 28},
    {0, 0}, {-1, 43}, {-1, 34}, {-6, 36}, {-3, 34}, {-7, 31}, {-5, 28}, {-4, 27},
    {0, 0}, {-11, 78}, {-14, 78}, {-6, 73}, {-8, 76}, {-8, 76}, {-5, 79}, {-10, 80},
    {0, 0}, {19, 116}, {14, 122}, {10, 134}, {11, 133}, {8, 147}, {12, 145}, {2, 160},
    {0, 0}, {17, 35}, {11, 38}, {3, 55}, {-1, 58}, {-4, 50}, {-7, 40}, {-8, 32},
    {0, 0}, {-5, 28}, {14, 27}, {-1, 38}, {-3, 41}, {-3, 40}, {-3, 37}, {-5, 32},
    {0, 0}, {-8, 75}, {-12, 62}, {-9, 75}, {-9, 79}, {-12, 82}, {-15, 83}, {-22, 81},
    {0, 0}, {0, 0}, {30, 161}, {15, 171}, {15, 159}, {12, 142}, {8, 125}, {1, 112},
    {13, 11}, {27, 61}, {-5, -8}, {-14, -15}, {-15, -13}, {-2, -2}, {0, -10}, {0, 0},
    {0, 0}, {12, 17}, {10, 13}, {13, 17}, {21, 31}, {76, 43}, {0, 0}, {0, 0},
    {3, 0}, {4, 5}, {6, 10}, {15, 19}, {42, 57}, {66, 129}, {0, 0}, {0, 0},
    {-3, 12}, {-2, 26}, {3, 42}, {24, 74}, {55, 119}, {75, 151}, {0, 0}, {0, 0},
    {-3, 6}, {-3, 3}, {2, 3}, {-2, 14}, {-3, 24}, {99, 46}, {0, 0}, {0, 0},
    {-69, 31}, {-59, 24}, {-67, 35}, {-44, 57}, {-26, 67}, {-51, 136}, {0, 0}, {0, 0},
    {0, 0}, {-1, -10}, {12, -2}, {18, 2}, {32, 17}, {51, 23}, {0, 0}, {-40, 61},
    {-37, 70}, {-6, 21}, {-13, 1}, {-8, -19}, {-10, -24}, {20, -33}, {3, -34}, {-35, -32},
    {6, -36}, {5, -15}, {-1, 7}, {-4, 37}, {-11, 61}, {-7, 66}, {-16, 76}, {10, 15},
    {16, -61}, {0, 0}, {-2, -5}, {2, 3}, {0, 17}, {-1, 34}, {-16, 44}, {36, 72},
    {0, 0}, {3, 45}, {3, 42}, {2, 37}, {-1, 30}, {-3, 24}, {-5, 18}, {-6, 12},
    {-10, 18}, {-10, -5}, {28, 0}, {20, -2}, {20, 8}, {24, 12}, {4, 11}, {2, 7},
    {0, 0}, {42, 24}, {33, 37}, {47, 32}, {40, -6}, {0, 0}, {-1, 11}, {8, 26},
    {25, 14}, {40, 23}, {35, 25}, {0, 0}, {1, 14}, {4, 12}, {7, 12}, {-21, 14},
    {48, 45}, {0, 0}, {32, 1}, {56, -7}, {100, -15}, {56, 15}, {0, 0}, {0, 0},
    {17, 35}, {22, 18}, {17, 22}, {18, 3}, {7, 2}, {0, 0}, {13, 20}, {5, 8},
    {-1, 2}, {-1, 9}, {0, -2}, {-3, 1}, {-9, 3}, {-6, 5}, {-6, -10}, {-7, 13},
    {-7, 4}, {2, 9}, {-2, -8}, {4, 2}, {-14, 0}, {-1, 7}, {-17, -12}, {-1, 10},
    {14, 4}, {5, 4}, {6, -11}, {2, 0}, {-21, -1}, {7, -3}, {4, 1}, {5, -9},
    {2, 1}, {11, 10}, {14, -5}, {-4, -3}, {0, 0}, {5, 4}, {-1, -2}, {2, 1},
    {0, 0}, {4, 9}, {2, -6}, {-1, 4}, {-7, 5}, {-9, 9}, {-5, -13}, {-13, 26},
    {2, -11}, {5, 7}, {-8, -11}, {4, -4}, {-5, -4}, {3, -6}, {0, 0}, {-15, -9},
    {-2, -2}, {11, 11}, {10, -11}, {7, 1}, {0, 0}, {3, -4}, {5, -12}, {4, 2},
    {0, 0}, {14, 8}, {13, 1}, {1, 0}, {0, 0}, {13, 0}, {-3, -1}, {0, 0},
    {0, 0}, {-24, 22}, {0, 0}, {5, -7}, {0, 0}, {-3, 0}, {0, 0}, {-3, -11},
    {0, 0}, {0, 0}, {0, 0}, {0, 0}, {0, 0}, {0, 0}, {0, 0}, {0, 0},
    {0, 0}, {2, 2}, {0, 0}, {8, -26}, {0, 0}, {11, -13}, {0, 0}, {0, 0},
    {0, 0}, {0, 0}, {0, 0}, {0, 0}, {0, 0}, {0, 0}, {0, 0}, {0, 0},
    {0, 0}, {-3, 9}, {0, 0}, {-6, -12}, {0, 0}, {1, -10}, {0, 0}, {7, -4},
    {0, 0}, {0, 0}, {0, 0}, {0, 0}, {0, 0}, {0, 0}, {0, 0}, {0, 0},
    {0, 0}, {1, 1}, {0, 0}, {0, 0}, {0, 0}, {-13, -7}, {0, 0}, {0, 0},
    {0, 0}, {0, 0}, {0, 0}, {0, 0}, {0, 0}, {0, 0}, {0, 0}, {0, 0},
    {0, 0}, {-6, -12}, {0, -12}, {0, -4}, {0, 0}, {7, -4}, {3, -1}, {0, 0},
    {-26, -17}, {-26, -7}, {-20, -4}, {-8, -5}, {-10, 3}, {-19, 12}, {0, 0}, {-8, 8},
    {-23, -6}, {-356, 58}, {-45, -35}, {-22, -26}, {-16, -7}, {-14, 13}, {-1, 29}, {11, 50},
    {20, 71}, {33, 90}, {-357, 30}, {-59, -21}, {-26, -11}, {-12, -4}, {-4, 4}, {5, 20},
    {13, 33}, {24, 52}, {35, 69}, {-58, -3}, {-67, -14}, {-81, 22}, {-63, 32}, {-38, 37},
    {-17, 45}, {6, 54}, {29, 66}, {52, 83}, {-7, -180}, {-168, 8}, {-129, 39}, {-88, 66},
    {-47, 82}, {-11, 99}, {24, 130}, {63, 140}, {89, 191}, {-43, 100}, {12, 58}, {35, 14},
    {42, -6}, {25, -10}, {9, -13}, {-26, -11}, {-29, -13}, {-25, -57}, {-5, -52}, {-5, -29},
    {-1, 20}, {0, 50}, {-13, 60}, {12, 61}, {27, 41}, {0, 0}, {-4, -12}, {0, -19},
    {0, 0}, {-7, 23}, {-4, 9}, {0, 0}, {12, -17}, {-7, -7}, {-5, 6}, {14, 8},
    {3, 20}, {8, 32}, {0, 0}, {9, 65}, {27, 21}, {0, 0}, {-17, 4}, {-46, 12},
    {-49, 8}, {-55, 6}, {-59, 5}, {-57, 4}, {-53, 4}, {0, 0}, {-52, -27}, {-32, -1},
    {-46, 8}, {-46, 10}, {-44, 13}, {-45, 17}, {-43, 18}, {0, 0}, {2, 7}, {-7, -4},
    {-8, 13}, {8, 37}, {0, 0}, {9, -4}, {20, 40}, {17, 38}, {40, 27}, {24, 22},
    {0, 0}, {-11, -20}, {-8, 3}, {4, -1}, {0, 0}, {34, -7}, {18, 2}, {1, 24},
    {14, 13}, {48, 29}, {0, 0}, {0, 0}, {0, 0}, {19, 56}, {16, 73}, {16, 18},
    {-19, -24}, {0, 0}, {16, 40}, {-11, -4}, {-5, 8}, {-1, 18}, {4, 20}, {6, 21},
    {8, 18}, {0, 0}, {11, -9}, {2, 3}, {-3, 7}, {-13, 7}, {-26, -7}, {-2, -2},
    {0, 0}, {0, 0}, {0, 0}
};

constexpr int dangerWeights[DangerCount] = {14, 11, 13, 5, 5, 6, 2, 36, 23, 42, 31, 38, 32, 35, 25, -32, -8, 8, 21, -6, 19};

constexpr int fullPhase = 24;
constexpr int dangerKnee = 200;

constexpr Bitboard fileA = 0x0101010101010101ULL;
constexpr Bitboard darkSquares = 0xAA55AA55AA55AA55ULL;

Bitboard adjacentFiles[64], passedSpan[2][64], supportSpan[2][64], wideRing[64];

constexpr int relative(Color color, int square) { return color == White ? square : square ^ 56; }
constexpr int mirrored(int square) { return square / 8 * 4 + std::min(square % 8, 7 - square % 8); }
constexpr Bitboard forwardOne(Color color, Bitboard b) { return color == White ? b << 8 : b >> 8; }

int distance(int a, int b) {
    return std::max(std::abs(a % 8 - b % 8), std::abs(a / 8 - b / 8));
}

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

    void pieces(Color us) {
        const Color them = !us;
        const Bitboard ownPawns = board.of(us, Pawn), enemyPawns = board.of(them, Pawn);
        const Bitboard useful = ~(pawnControl[them] | (ownPawns & forwardOne(them, all)) | board.of(us, King));
        const int ownKing = board.king(us), enemyKing = board.king(them);

        for (Piece piece : {Knight, Bishop, Rook, Queen}) {
            const int row = piece - Knight;
            Bitboard through = all;
            if (piece == Bishop) through ^= board.of(us, Queen);
            if (piece == Rook) through ^= board.of(us, Queen) | board.of(us, Rook);
            for (Bitboard movers = board.of(us, piece); movers;) {
                const int square = popLowest(movers);
                const Bitboard reach = pieceAttacks(piece, square, through);
                add(us, MobilityTerm + row * 28 + std::popcount(reach & useful));
                add(us, PawnCountTerm + row * 9 + std::popcount(ownPawns));
                add(us, OwnKingTerm + row * 8 + distance(square, ownKing));
                add(us, EnemyKingTerm + row * 8 + distance(square, enemyKing));
                attacksTwice[us] |= attacks[us] & reach;
                attacks[us] |= reach;
                army[us] |= reach;
                (piece <= Bishop ? minorAttacks : piece == Rook ? rookAttacksOf : queenAttacks)[us] |= reach;

                if (piece == Knight) knightReach[us] |= reach;
                if (piece == Bishop) bishopReach[us] |= reach;

                const Bitboard near = reach & kingAttacks[enemyKing], wide = reach & wideRing[enemyKing];
                if (near) endanger(us, AttackerDanger + row);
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
            const Bitboard targets = enemy & board.pieces[piece];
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
        for (Piece piece : {Knight, Bishop, Rook, Queen}) {
            for (Bitboard movers = board.of(them, piece); movers;) {
                const int square = popLowest(movers);
                if (std::popcount(pieceAttacks(piece, square, all) & strained) >= 2) add(us, TiedDefenderTerm + int(piece));
            }
            add(us, ContestedTerm + int(piece), std::popcount(board.of(them, piece) & attacksTwice[us] & ~pawnControl[them]));
        }
        for (Bitboard hidden = pinnedPieces(them); hidden;) add(us, PinnedTerm + int(board.squares[popLowest(hidden)]));
        add(us, KingPawnsTerm + std::popcount(board.of(us, Pawn) & kingAttacks[board.king(us)]));
        add(us, LoneDefenderTerm, std::popcount(officers & attacks[us] & attacks[them] & ~attacksTwice[them]));

        const Bitboard enemyHalf = us == White ? ~0ULL << 32 : ~0ULL >> 32;
        add(us, InvasionTerm, std::popcount(enemyHalf & army[us] & ~pawnControl[them]));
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
            endanger(us, FreeCheckDanger + row, std::min(std::popcount(checks[row] & landing & ~attacks[them]), 3));
            endanger(us, BackedCheckDanger + row, std::min(std::popcount(checks[row] & backed), 3));
        }
        endanger(us, BareDanger, std::popcount(kingAttacks[king] & attacks[us] & ~army[them]));
        if (!board.of(us, Queen)) endanger(us, NoQueenDanger);
        endanger(us, GuardDanger, std::popcount(kingAttacks[king] & minorAttacks[them]));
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

struct CachedScore {
    std::uint64_t key = 0;
    int score = 0;
    Bitboard attacks[2] = {};
};

CachedScore scoreCache[1 << 16];

int evaluate(const Board& board) {
    CachedScore& cached = scoreCache[board.key % std::size(scoreCache)];
    if (cached.key != board.key) {
        Evaluation evaluation(board);
        const int score = evaluation.run();
        cached = {board.key, score, {evaluation.attacks[White], evaluation.attacks[Black]}};
    }
    return cached.score;
}

Bitboard attackedBy(const Board& board, Color color) {
    const CachedScore& cached = scoreCache[board.key % std::size(scoreCache)];
    return cached.key == board.key ? cached.attacks[color] : pawnControlOf(color, board.of(color, Pawn));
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

Limits parseLimits(std::istream& input, Color turn) {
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
        const std::int64_t left = std::max<std::int64_t>(*time - 30, 1);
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
    limits.hard = milliseconds;
    limits.soft = milliseconds / 2;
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

int main() {
    init();
    static Search search;
    Game game;
    std::thread worker;
    auto finish = [&] {
        if (worker.joinable()) worker.join();
    };

    std::string text;
    while (std::getline(std::cin, text)) {
        std::istringstream input(text);
        std::string command;
        input >> command;
        if (command == "uci") std::cout << "id name Birbal 02.01\nid author Himaghna\nuciok" << std::endl;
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
            worker = std::thread([game, limits = parseLimits(input, game.board.turn)] {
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
