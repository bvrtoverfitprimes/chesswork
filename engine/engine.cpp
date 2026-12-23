#include "board.h"
#include "search.h"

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
    ShelterTerm,
    StormTerm = ShelterTerm + 2 * 8,
    BlockedStormTerm = StormTerm + 2 * 8,
    KingFileTerm = BlockedStormTerm + 8,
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
    RingDanger = AttackerDanger + 4,
    WeakRingDanger = RingDanger + 1,
    SafeCheckDanger,
    CheckDanger = SafeCheckDanger + 4,
    NoQueenDanger = CheckDanger + 4,
    GuardDanger,
    ShelterDanger,
    BaseDanger,
    EscapeDanger,
    TurnDanger,
    DangerCount
};

constexpr Score weights[TermCount] = {
    {82, 107}, {82, 107}, {76, 107}, {76, 107}, {61, 122}, {80, 123}, {68, 133}, {53, 128},
    {66, 119}, {75, 118}, {71, 125}, {70, 124}, {68, 131}, {71, 131}, {86, 121}, {84, 123},
    {76, 139}, {86, 134}, {88, 128}, {96, 120}, {86, 134}, {99, 143}, {79, 145}, {102, 142},
    {103, 142}, {111, 161}, {121, 169}, {129, 157}, {103, 163}, {103, 163}, {121, 163}, {121, 163},
    {303, 271}, {303, 301}, {312, 304}, {307, 312}, {314, 311}, {324, 322}, {322, 294}, {322, 304},
    {318, 304}, {331, 299}, {319, 296}, {328, 310}, {331, 320}, {324, 312}, {332, 313}, {329, 318},
    {343, 316}, {334, 314}, {345, 316}, {343, 325}, {323, 322}, {339, 313}, {341, 318}, {358, 314},
    {314, 320}, {340, 327}, {351, 307}, {357, 328}, {241, 294}, {331, 331}, {259, 337}, {334, 333},
    {324, 338}, {340, 317}, {322, 333}, {331, 318}, {352, 314}, {343, 320}, {345, 315}, {333, 325},
    {344, 325}, {352, 323}, {341, 329}, {337, 332}, {345, 324}, {343, 324}, {336, 334}, {338, 340},
    {337, 324}, {334, 339}, {340, 332}, {341, 341}, {329, 345}, {337, 336}, {344, 340}, {344, 335},
    {309, 347}, {304, 351}, {326, 340}, {318, 345}, {328, 341}, {303, 345}, {280, 355}, {306, 350},
    {475, 537}, {473, 544}, {484, 542}, {485, 543}, {447, 551}, {468, 547}, {477, 550}, {474, 551},
    {452, 559}, {463, 566}, {466, 565}, {463, 566}, {451, 577}, {463, 585}, {459, 586}, {457, 582},
    {467, 582}, {472, 586}, {491, 582}, {485, 580}, {475, 580}, {488, 577}, {494, 577}, {500, 574},
    {488, 578}, {484, 580}, {501, 577}, {510, 574}, {498, 576}, {481, 585}, {483, 584}, {481, 583},
    {994, 980}, {977, 999}, {970, 1010}, {983, 997}, {984, 986}, {985, 983}, {981, 997}, {977, 1020},
    {983, 1003}, {986, 1003}, {979, 1024}, {974, 1028}, {979, 1016}, {977, 1024}, {964, 1042}, {961, 1052},
    {984, 1008}, {967, 1046}, {967, 1043}, {958, 1066}, {967, 1021}, {980, 1025}, {968, 1045}, {956, 1050},
    {970, 1036}, {964, 1035}, {974, 1032}, {960, 1041}, {993, 1006}, {999, 997}, {1025, 978}, {992, 1003},
    {28, -38}, {23, -21}, {-21, -12}, {-32, -14}, {3, -17}, {-6, -8}, {-34, -1}, {-65, 4},
    {-14, -10}, {-16, -1}, {-46, 4}, {-75, 10}, {-33, -5}, {-34, 2}, {-74, 13}, {-96, 19},
    {-23, -6}, {-68, 22}, {-83, 29}, {-93, 28}, {-109, 19}, {-52, 30}, {-74, 37}, {-105, 36},
    {-128, -24}, {-73, 37}, {-93, 38}, {-93, 34}, {-175, -134}, {-66, 11}, {-55, 20}, {-135, 31},
    {-37, -132}, {-22, -43}, {-12, 7}, {-5, 28}, {2, 40}, {8, 53}, {14, 59}, {19, 64},
    {23, 63}, {30, 10}, {36, 12}, {42, 14}, {48, 16}, {54, 18}, {60, 20}, {66, 22},
    {72, 24}, {78, 26}, {84, 28}, {90, 30}, {96, 32}, {102, 34}, {108, 36}, {114, 38},
    {120, 40}, {126, 42}, {132, 44}, {138, 46}, {-37, -45}, {-22, -15}, {-12, 5}, {-5, 16},
    {-2, 24}, {3, 29}, {6, 31}, {7, 34}, {9, 34}, {10, 35}, {12, 35}, {20, 32},
    {19, 31}, {17, 31}, {54, 18}, {60, 20}, {66, 22}, {72, 24}, {78, 26}, {84, 28},
    {90, 30}, {96, 32}, {102, 34}, {108, 36}, {114, 38}, {120, 40}, {126, 42}, {132, 44},
    {-61, -84}, {-36, -54}, {-12, 0}, {-8, 24}, {-8, 40}, {-6, 55}, {-6, 64}, {-4, 68},
    {-2, 71}, {0, 74}, {4, 76}, {5, 80}, {9, 81}, {15, 81}, {10, 82}, {27, 54},
    {30, 60}, {33, 66}, {36, 72}, {39, 78}, {42, 84}, {45, 90}, {48, 96}, {51, 102},
    {54, 108}, {57, 114}, {60, 120}, {63, 126}, {-27, -27}, {-22, -25}, {-6, -48}, {2, -52},
    {5, 4}, {7, -2}, {9, 8}, {10, 35}, {11, 50}, {13, 60}, {14, 74}, {14, 84},
    {15, 88}, {16, 91}, {15, 100}, {16, 103}, {17, 104}, {16, 111}, {15, 110}, {21, 105},
    {21, 104}, {37, 81}, {28, 90}, {55, 54}, {60, 45}, {63, 20}, {49, 44}, {64, 0},
    {0, 0}, {3, 52}, {5, 50}, {3, 41}, {-3, 40}, {-2, 32}, {1, 23}, {-7, 24},
    {0, 0}, {0, 34}, {1, 27}, {-4, 29}, {0, 27}, {-4, 25}, {-3, 23}, {-2, 25},
    {0, 0}, {-9, 64}, {-10, 67}, {-4, 62}, {-5, 64}, {-5, 64}, {-2, 66}, {-7, 66},
    {0, 0}, {22, 88}, {18, 98}, {14, 108}, {15, 110}, {13, 123}, {15, 125}, {6, 139},
    {0, 0}, {29, 34}, {18, 29}, {7, 45}, {0, 48}, {-4, 43}, {-4, 34}, {-5, 27},
    {0, 0}, {10, 31}, {14, 21}, {0, 32}, {-3, 34}, {-4, 34}, {-2, 30}, {-2, 26},
    {0, 0}, {-7, 70}, {-1, 51}, {-5, 60}, {-6, 64}, {-10, 68}, {-12, 69}, {-16, 69},
    {0, 0}, {0, 0}, {36, 132}, {20, 145}, {18, 130}, {14, 116}, {11, 101}, {8, 91},
    {15, 9}, {28, 60}, {-5, -10}, {-14, -15}, {-14, -17}, {-3, -7}, {-11, -11}, {0, 0},
    {0, 0}, {11, 14}, {9, 10}, {14, 16}, {26, 30}, {71, 42}, {0, 0}, {0, 0},
    {3, 0}, {4, 5}, {7, 10}, {16, 23}, {40, 58}, {64, 126}, {0, 0}, {0, 0},
    {-2, 17}, {-4, 28}, {3, 44}, {26, 76}, {57, 119}, {87, 144}, {0, 0}, {0, 0},
    {-4, 7}, {-3, 3}, {1, 4}, {-4, 14}, {-5, 26}, {107, 41}, {0, 0}, {0, 0},
    {-74, 34}, {-63, 23}, {-63, 33}, {-41, 53}, {-18, 64}, {-27, 125}, {0, 0}, {0, 0},
    {0, 0}, {-1, -7}, {10, -1}, {16, 3}, {29, 15}, {46, 22}, {0, 0}, {-9, 54},
    {-35, 69}, {-7, 19}, {-10, -1}, {-8, -18}, {-10, -23}, {18, -29}, {3, -31}, {-33, -28},
    {-2, -25}, {6, -14}, {3, 6}, {-1, 34}, {-8, 58}, {-4, 63}, {-11, 71}, {9, 14},
    {13, -60}, {0, 0}, {-3, -5}, {2, 0}, {-1, 11}, {-2, 24}, {-22, 55}, {36, 72},
    {0, 0}, {5, 41}, {5, 38}, {4, 33}, {1, 25}, {-1, 18}, {-3, 13}, {-4, 4},
    {-9, 9}, {-12, -8}, {29, 0}, {19, 4}, {20, 5}, {20, 9}, {3, 9}, {3, 7},
    {0, 0}, {40, 25}, {33, 41}, {43, 32}, {39, -7}, {0, 0}, {8, 23}, {8, 15},
    {7, 11}, {38, 24}, {33, 21}, {0, 0}, {7, 27}, {14, 39}, {5, 40}, {-18, 40},
    {50, 40}, {0, 0}, {40, 10}, {65, 17}, {105, 11}, {55, 31}, {0, 0}, {0, 0},
    {15, 18}, {21, 0}, {23, 3}, {22, -7}, {9, 9}, {0, 0}, {14, 17}, {8, 16},
    {0, 2}, {5, -3}, {2, -2}, {-6, 1}, {-5, -4}, {-8, -8}, {-30, 13}, {-8, -10},
    {-13, 1}, {-8, 0}, {4, -4}, {0, -7}, {-4, -11}, {-6, -14}, {-38, 13}, {-61, 26},
    {-24, 10}, {-9, 2}, {-2, 6}, {-23, 0}, {-10, 1}, {-4, 1}, {3, -2}, {-4, -1},
    {-4, -1}, {0, 0}, {-10, -6}, {-6, 5}, {-4, -1}, {-2, 0}, {2, -3}, {2, -1},
    {-7, 3}, {0, 0}, {-16, 19}, {7, -24}, {4, -11}, {1, -1}, {6, -13}, {33, -33},
    {0, 0}, {4, -3}, {-4, -17}, {-249, 45}, {-33, -27}, {-16, -19}, {-10, -8}, {-10, 9},
    {0, 20}, {9, 37}, {15, 56}, {25, 68}, {-225, 41}, {-42, -12}, {-19, -10}, {-6, -7},
    {-2, 0}, {4, 12}, {9, 23}, {17, 40}, {24, 52}, {-49, 14}, {-44, -6}, {-61, 22},
    {-46, 24}, {-25, 23}, {-10, 27}, {6, 34}, {22, 44}, {42, 57}, {-14, -111}, {-111, 18},
    {-77, 36}, {-54, 52}, {-27, 62}, {-1, 66}, {22, 85}, {50, 83}, {60, 118}, {-14, 90},
    {37, 45}, {42, 12}, {44, -5}, {22, -8}, {4, -10}, {-25, -12}, {-41, -8}, {-21, -50},
    {-2, -50}, {0, -29}, {0, 20}, {6, 44}, {-9, 56}, {15, 54}, {24, 38}, {0, 0},
    {-7, -10}, {-1, -14}, {3, -2}, {-6, 24}, {-2, 9}, {0, 0}, {9, -15}, {-7, -5},
    {-5, 6}, {13, 5}, {6, 19}, {6, 29}, {0, 0}, {10, 64}, {29, 20}, {0, 0},
    {-14, 1}, {-28, 7}, {-33, 4}, {-37, 2}, {-41, 2}, {-41, 0}, {-36, 0}, {0, 0},
    {-33, -28}, {-20, -4}, {-34, 5}, {-33, 7}, {-31, 10}, {-31, 14}, {-28, 15}, {0, 0},
    {2, 3}, {-8, -1}, {-13, 8}, {8, 18}, {0, 0}, {5, -3}, {19, 41}, {15, 34},
    {37, 31}, {24, 14}, {0, 0}, {-12, -20}, {-8, -1}, {4, -5}, {0, 0}, {22, -10},
    {17, 0}, {4, 14}, {13, 15}, {40, 24}, {0, 0}, {0, 0}, {0, 0}, {13, 26},
    {22, 42}, {21, 3}, {-14, -11}, {0, 0}, {8, 21}, {-8, -13}, {-4, 1}, {0, 12},
    {6, 17}, {10, 18}, {13, 14}, {0, 0}, {9, -4}, {3, 2}, {-5, 6}, {-11, 6},
    {-11, -9}, {-1, -1}, {0, 0}, {0, 0}, {0, 0}
};

constexpr int dangerWeights[DangerCount] = {11, 12, -4, 8, 9, 7, 60, 18, 76, 69, 19, 7, 32, 7, -26, -7, 9, -22, 0, 24};

constexpr int fullPhase = 24;
constexpr int dangerKnee = 200;

constexpr Bitboard fileA = 0x0101010101010101ULL;
constexpr Bitboard darkSquares = 0xAA55AA55AA55AA55ULL;

Bitboard adjacentFiles[64], passedSpan[2][64], supportSpan[2][64];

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
    Bitboard pawnControl[2] = {}, kingZone[2];
    Bitboard passed = 0;

    explicit Evaluation(const Board& position) : board(position), all(position.occupied()) {
        for (Color color : {White, Black}) {
            const int king = board.king(color);
            const int centre = std::clamp(king / 8, 1, 6) * 8 + std::clamp(king % 8, 1, 6);
            kingZone[color] = kingAttacks[centre] | bit(centre);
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

                if (const Bitboard ring = reach & kingZone[them]) {
                    endanger(us, AttackerDanger + row);
                    endanger(us, RingDanger, std::popcount(ring));
                }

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
            else if (!(supportSpan[us][square] & own) && (pawnControl[them] | enemy) & bit(next)) add(us, BackwardTerm + open);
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
        const int king = board.king(us), middleFile = std::clamp(king % 8, 1, 6);
        const int kingRank = relative(us, king) / 8;
        for (int file = middleFile - 1; file <= middleFile + 1; ++file) {
            const Bitboard column = fileA << file;
            const Bitboard ahead = column & (passedSpan[us][king / 8 * 8 + middleFile] | 0xFFULL << king / 8 * 8);
            const bool side = file == king % 8;
            const Bitboard own = ahead & board.of(us, Pawn), enemy = ahead & board.of(them, Pawn);
            const int ownRank = own ? relative(us, us == White ? lowest(own) : 63 - std::countl_zero(own)) / 8 : 0;
            const int enemyRank = enemy ? relative(us, us == White ? lowest(enemy) : 63 - std::countl_zero(enemy)) / 8 : 0;
            add(us, ShelterTerm + side * 8 + (own ? ownRank - kingRank : 7));
            if (!own) endanger(them, ShelterDanger);
            if (enemy && own && enemyRank == ownRank + 1) add(us, BlockedStormTerm + enemyRank - kingRank);
            else add(us, StormTerm + side * 8 + (enemy ? enemyRank - kingRank : 7));
        }
        const Bitboard column = fileA << king % 8;
        if (!(column & board.of(us, Pawn))) add(us, KingFileTerm + !(column & board.of(them, Pawn)));
    }

    void threats(Color us) {
        const Color them = !us;
        const Bitboard enemy = board.colors[them] & ~board.of(them, King);
        const Bitboard guarded = pawnControl[them] | (attacks[them] & ~attacksTwice[us]);
        const Bitboard loose = enemy & attacks[us] & ~attacks[them];
        const Bitboard free = ~all & ~pawnControl[them];
        const Bitboard pushes = pawnControlOf(us, forwardOne(us, board.of(us, Pawn)) & free & (attacks[us] | ~attacks[them]));
        const Bitboard officers = enemy & ~board.pieces[Pawn];

        for (Piece piece : {Pawn, Knight, Bishop, Rook, Queen}) {
            const Bitboard targets = enemy & board.pieces[piece];
            if (!targets) continue;
            if (piece != Pawn) add(us, PawnThreatTerm + int(piece), std::popcount(targets & pawnControl[us]));
            add(us, MinorThreatTerm + int(piece), std::popcount(targets & minorAttacks[us] & (piece >= Rook ? ~0ULL : ~guarded)));
            add(us, RookThreatTerm + int(piece), std::popcount(targets & rookAttacksOf[us] & (piece == Queen ? ~0ULL : ~guarded)));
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
        const Bitboard weak = army[us] & (~army[them] | (attacksTwice[us] & ~attacksTwice[them]));
        const Bitboard safe = ~board.colors[us] & ~army[them] & (~kingAttacks[king] | attacksTwice[us]);
        const Bitboard through = all ^ board.of(them, Queen);
        const Bitboard straight = rookAttacks(king, through), diagonal = bishopAttacks(king, through);
        Bitboard knights = 0, bishops = 0;
        for (Bitboard b = board.of(us, Knight); b;) knights |= knightAttacks[popLowest(b)];
        bishops = minorAttacks[us];
        const Bitboard checks[] = {knights & knightAttacks[king], bishops & diagonal, rookAttacksOf[us] & straight,
                                   queenAttacks[us] & (straight | diagonal)};
        for (int row = 0; row < 4; ++row) {
            if (checks[row] & safe) endanger(us, SafeCheckDanger + row);
            else if (checks[row] & ~board.colors[us]) endanger(us, CheckDanger + row);
        }
        endanger(us, WeakRingDanger, std::popcount(kingZone[them] & weak));
        if (!board.of(us, Queen)) endanger(us, NoQueenDanger);
        endanger(us, GuardDanger, std::popcount(kingZone[them] & minorAttacks[them]));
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
        if (!pawns) return !bishops && std::popcount(board.of(strong, Knight)) <= 2 && board.colors[weak] == board.of(weak, King);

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
        if (!board.pieces[Pawn] && strongWeight <= material[Bishop].end() && weakWeight <= material[Bishop].end()) scale = 0;
        else if (cannotWin(strong)) scale = 0;
        else if (!board.of(strong, Pawn) && strongWeight - weakWeight <= material[Bishop].end()) scale = 12;
        else if (board.colors[weak] == board.of(weak, King) && strongWeight > material[Bishop].end()) {
            const int king = board.king(weak), other = board.king(strong);
            const int file = std::min(king % 8, 7 - king % 8), rank = std::min(king / 8, 7 - king / 8);
            const int drive = 400 + 15 * (6 - file - rank) + 8 * (7 - distance(king, other));
            end += strong == White ? drive : -drive;
        }
        else if (std::popcount(board.of(White, Bishop)) == 1 && std::popcount(board.of(Black, Bishop)) == 1
                 && std::popcount(board.pieces[Bishop] & darkSquares) == 1)
            scale = strongWeight == material[Bishop].end() && weakWeight == material[Bishop].end() ? 36 : 54;
        else scale = std::min(64, 44 + 6 * std::popcount(board.of(strong, Pawn)));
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
    std::int64_t time = -1, increment = 0, movesToGo = 25;
    std::string word;
    while (input >> word) {
        if (word == "depth") input >> limits.depth;
        else if (word == "nodes") input >> limits.nodes;
        else if (word == "movetime") input >> limits.hard;
        else if (word == (turn == White ? "wtime" : "btime")) input >> time;
        else if (word == (turn == White ? "winc" : "binc")) input >> increment;
        else if (word == "movestogo") input >> movesToGo;
    }
    limits.depth = std::clamp(limits.depth, 1, maxPly - 1);
    if (time >= 0) {
        time = std::max<std::int64_t>(time - 30, 1);
        limits.soft = std::min(time / std::clamp<std::int64_t>(movesToGo, 1, 25) + increment * 3 / 4, time / 2);
        limits.hard = std::min(limits.soft * 5, time * 3 / 5);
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
        if (command == "uci") std::cout << "id name Birbal 02.00\nid author Himaghna\nuciok" << std::endl;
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
