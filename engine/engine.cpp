#include "board.h"
#include "search.h"

#include <optional>
#include <thread>
#ifdef __wasm_simd128__
#include <wasm_simd128.h>
#endif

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

alignas(64) constexpr unsigned char polishFile[] = {
#embed "polish.net"
};

struct Polisher {
    static constexpr int width = 128, hidden = 16, hintCount = 12, buckets = 8;

    struct View {
        alignas(32) std::int16_t sum[width];
        Bitboard sets[8];
        std::uint8_t codes[64];
    };

    using Lane [[gnu::vector_size(32), gnu::may_alias]] = std::int16_t;
    static constexpr int lanes = width / 16;

    alignas(32) std::int16_t features[13 * 64][width];
    alignas(32) std::int8_t dense[2 * width / 4][hidden][4];
    alignas(32) float hintWeights[hintCount][hidden], bias[hidden], outer[buckets][hidden];
    float outerBias[buckets];
    View views[2][2];

    void init() {
        const unsigned char* from = polishFile;
        auto take = [&](void* to, std::size_t size) { std::memcpy(to, from, size), from += size; };
        std::int16_t start[width];
        take(start, sizeof start), take(features, sizeof features * 12 / 13);
        for (int row = 0; row < hidden; ++row)
            for (int i = 0; i < 2 * width; ++i) take(&dense[i / 4][row][i % 4], 1);
        take(hintWeights, sizeof hintWeights);
        take(bias, sizeof bias), take(outer, sizeof outer), take(outerBias, sizeof outerBias);
        for (auto& side : views) for (View& view : side) {
            std::copy_n(start, width, view.sum);
            std::memset(view.sets, 0, sizeof view.sets);
            std::fill_n(view.codes, 64, std::uint8_t(12));
        }
    }

    const std::int16_t* look(const Board& board, Color us) {
        const bool turned = board.king(us) % 8 > 3;
        View& view = views[us][turned];
        const int flip = (us == White ? 0 : 56) ^ (turned ? 7 : 0);
        Bitboard changed = 0;
        for (int i = 0; i < 6; ++i) changed |= view.sets[i] ^ board.pieces[i];
        for (int i = 0; i < 2; ++i) changed |= view.sets[6 + i] ^ board.colors[i];
        if (!changed) return view.sum;
        std::copy_n(board.pieces, 6, view.sets);
        std::copy_n(board.colors, 2, view.sets + 6);
        Lane* const stored = reinterpret_cast<Lane*>(view.sum);
        Lane sum[lanes];
        for (int i = 0; i < lanes; ++i) sum[i] = stored[i];
        do {
            const int square = popLowest(changed), seat = square ^ flip, old = view.codes[square];
            const int piece = board.squares[square];
            const int code = piece == Empty ? 12 : piece + 6 * !(board.colors[us] & bit(square));
            const Lane* gone = reinterpret_cast<const Lane*>(features[old * 64 + seat]);
            const Lane* come = reinterpret_cast<const Lane*>(features[code * 64 + seat]);
            for (int i = 0; i < lanes; ++i) sum[i] += come[i] - gone[i];
            view.codes[square] = std::uint8_t(code);
        } while (changed);
        for (int i = 0; i < lanes; ++i) stored[i] = sum[i];
        return view.sum;
    }

    alignas(32) static constexpr float doubtIn[28][16] = {
        {0.40137f, 1.0702f, 0.35927f, -0.23871f, -1.1697f, 0.25522f, -1.2419f, -1.395f, 0.60255f, -1.0731f, -0.34354f, 0.69511f, -0.58972f, -2.3055f, 0.20842f, -0.91119f},
        {-0.72367f, -0.69364f, -1.1515f, -0.34278f, 0.011677f, -1.7547f, -0.58569f, -0.32437f, -0.76388f, 1.676f, 0.38399f, -0.69494f, -0.43222f, -1.1952f, -0.3836f, -0.43972f},
        {-0.12228f, -0.26364f, 0.35306f, -1.2574f, -0.36046f, 1.757f, -1.5685f, 0.82832f, 1.0296f, 0.24939f, -0.29902f, -0.10015f, -0.50823f, 1.0719f, 1.3743f, 0.78239f},
        {0.11501f, 2.7311f, -0.77138f, -0.83669f, 0.29398f, -0.11709f, -0.64974f, -1.294f, 0.17993f, 0.27852f, 0.14004f, 1.4487f, 2.2472f, -0.88643f, -0.38757f, -1.2973f},
        {0.11282f, -1.4434f, 0.67425f, 0.23673f, 0.51314f, 1.8874f, 1.2513f, 2.7701f, -3.2612f, 0.37439f, -0.575f, -1.7202f, -3.2023f, 4.575f, 1.2656f, 2.0305f},
        {0.26648f, 0.33623f, -1.2829f, 0.47587f, 1.7571f, -0.59739f, -2.1308f, 0.77731f, 1.8358f, -0.23902f, 2.1188f, 0.60569f, -0.74247f, -1.2849f, -0.27404f, 0.93013f},
        {-0.72128f, -0.855f, 0.98756f, 1.4109f, -1.0228f, -0.24357f, 0.42959f, -0.84449f, -1.7881f, -1.4175f, -1.408f, -1.1415f, 2.1555f, 0.11563f, -0.59096f, -1.2795f},
        {-0.41287f, -1.4534f, 1.5609f, 0.43889f, 0.781f, 0.50464f, -1.2138f, -0.93812f, -0.58802f, -0.33197f, -0.64175f, -1.0675f, -1.0756f, 1.5862f, 0.13307f, -0.50521f},
        {1.2391f, 1.0491f, 0.68357f, 0.13616f, 2.8687f, 1.8246f, -0.10556f, 0.4022f, -3.1948f, -0.19668f, -2.3852f, 1.0932f, -0.77339f, 0.74414f, 2.0503f, 2.1413f},
        {0.29256f, -1.0144f, 0.4832f, 0.6524f, -1.0681f, 0.33702f, -0.052956f, -0.8077f, 1.503f, -0.23008f, -0.20715f, -0.96497f, -0.32545f, -2.4052f, 0.044083f, -0.45473f},
        {-1.0765f, -0.0053106f, 0.061183f, -0.53262f, -0.70673f, -0.044765f, 0.49841f, -0.45832f, 0.035389f, 0.19412f, -0.48772f, -0.079948f, -0.4273f, -0.0084273f, -0.047234f, -0.46158f},
        {-0.84478f, 1.9804f, -1.2253f, -0.12345f, -0.14523f, -0.58959f, 0.1108f, -1.3288f, -0.29423f, 0.081979f, -0.46258f, 1.3372f, -1.494f, -1.1347f, -0.50027f, -1.0447f},
        {0.51318f, -1.021f, 8.4637f, -0.89771f, 0.059703f, 1.6124f, 1.3321f, -2.7294f, -2.9163f, -1.1601f, -1.265f, -5.74f, 3.8607f, -0.091556f, -0.48509f, -0.20967f},
        {1.0996f, 1.1286f, -0.39456f, 0.43532f, 0.25879f, -0.24786f, 0.82563f, -0.66484f, 1.6059f, 0.28531f, 1.0435f, 0.84724f, -0.5542f, 0.41684f, -0.46777f, -0.23198f},
        {-0.35306f, -1.0672f, 0.55093f, 0.048368f, -0.29822f, 0.66334f, -0.60506f, 0.22095f, 0.30793f, -0.23067f, -0.76628f, -0.60395f, 0.26236f, -0.97637f, 0.54346f, 0.55518f},
        {-1.2815f, 1.4475f, -0.47717f, 0.58613f, 0.37392f, -0.13224f, 0.11703f, -0.64912f, -1.3142f, -0.39485f, 0.34362f, 1.3351f, 0.81054f, -0.029815f, 0.092852f, -1.4409f},
        {1.4801f, -1.162f, 0.19999f, -2.254f, -0.1108f, -0.0099806f, 0.21111f, 0.91571f, 0.81925f, -0.99509f, -0.36687f, -0.83166f, 0.17253f, -0.52512f, 0.88959f, 2.5201f},
        {1.8864f, 0.41462f, -0.96955f, -1.9449f, 1.6587f, -0.083788f, 0.72108f, 1.2266f, 1.3741f, 0.40547f, 0.41664f, 0.69357f, -0.83637f, 0.41035f, -0.034108f, 1.5655f},
        {-0.67849f, 0.23285f, 1.0882f, 0.30952f, -0.059784f, 1.0567f, 0.41073f, 0.52026f, -4.0886f, -1.1953f, -1.7708f, -0.60722f, -1.864f, 5.3089f, 1.534f, -0.084234f},
        {-1.0057f, 1.5381f, 0.46842f, 0.16012f, 1.4307f, 0.58477f, -2.7662f, -0.6102f, 2.1901f, -0.29388f, 0.82175f, 0.69113f, -0.30135f, -4.0617f, -1.127f, 0.18633f},
        {-0.98171f, -0.7167f, 1.3275f, 0.3353f, -1.7726f, 0.17648f, 2.0807f, -1.7381f, -0.0035459f, -1.1743f, 0.22955f, -1.4106f, -1.1819f, 1.4615f, 0.34355f, -1.8859f},
        {-0.37882f, 0.16453f, 0.2102f, 0.24307f, 1.4537f, 0.056083f, -1.5297f, 0.21015f, 1.1263f, -0.35088f, 0.74442f, 0.43316f, 2.3803f, -0.14301f, -0.60483f, 0.034832f},
        {-0.95045f, -1.4537f, 1.4579f, 1.0304f, -1.1536f, -0.85673f, 1.1573f, -0.5901f, 0.2522f, -2.1282f, -1.1529f, -1.4216f, 1.5145f, -0.94021f, 0.26984f, 0.15972f},
        {-3.6606f, 0.38105f, -0.64f, 0.334f, -5.9831f, -0.26682f, -0.53426f, -0.59103f, 0.90178f, -0.62651f, 0.47952f, -0.13024f, -0.14497f, 0.61307f, -2.0534f, -1.9038f},
        {-0.020846f, -0.47824f, 0.14169f, 0.031309f, -0.54547f, 0.31695f, 0.086862f, -0.0079075f, 0.12927f, -0.35295f, -0.37234f, -0.55922f, -0.21768f, -0.04325f, 0.839f, 0.76127f},
        {1.2179f, 0.088918f, 0.064573f, -2.2232f, 0.77736f, -1.0391f, -1.1434f, -3.3206f, -1.5463f, -0.42763f, -3.2654f, 3.2804f, -1.9005f, -0.87255f, 3.117f, -0.52018f},
        {-3.0113f, 0.61674f, 1.2958f, 1.6885f, 0.90166f, -0.84804f, -0.53514f, 0.2185f, 0.75263f, -1.4183f, 0.72106f, 1.9046f, 1.5522f, 1.0683f, 1.5134f, 0.056025f},
        {0.48976f, -0.74745f, 0.58321f, -0.046626f, -0.076781f, 0.90032f, -0.28058f, 0.42577f, 0.18539f, 0.29202f, -0.38676f, -0.36354f, -0.45463f, -0.19506f, 0.0034125f, -0.27525f}};
    alignas(32) static constexpr float doubtBias[16] = {-0.16006f, 0.54566f, -0.21635f, -0.50654f, -2.5873f, 0.073483f, 1.3594f, 0.94476f, 0.82414f, 1.1517f, 1.8525f, -1.9305f, 4.3405f, -1.6837f, -4.2486f, -2.0994f};
    alignas(32) static constexpr float doubtOut[2][16] = {{-6.4598f, 23.308f, -10.318f, 22.667f, -12.386f, 8.4121f, 14.179f, -18.767f, -3.8478f, -15.609f, 10.322f, -34.149f, 14.139f, 8.5695f, -7.4133f, 17.482f},
        {21.663f, -6.0539f, 8.6074f, 32.964f, 9.8374f, 23.679f, 6.1094f, 4.6367f, 13.329f, -13.976f, -10.804f, 8.1425f, -2.0792f, 8.1129f, -31.884f, -17.065f}};
    static constexpr float doubtBase[2] = {60.3f, 53.593f};
    static constexpr float doubtMean[2] = {45.182f, 44.848f};

    float misses[2] = {doubtMean[0], doubtMean[1]};

    int score(const Board& board, const float* hints) {
        alignas(32) std::uint8_t lit[2 * width];
        const Color us = board.turn;
        for (int side : {0, 1}) {
            const std::int16_t* sum = look(board, side ? !us : us);
            std::uint8_t* out = lit + side * width;
#ifdef __AVX2__
            for (int i = 0; i < width; i += 32) {
                const __m256i low = _mm256_load_si256(reinterpret_cast<const __m256i*>(sum + i)), high = _mm256_load_si256(reinterpret_cast<const __m256i*>(sum + i + 16));
                const __m256i top = _mm256_set1_epi16(255), none = _mm256_setzero_si256();
                const __m256i a = _mm256_max_epi16(_mm256_min_epi16(low, top), none), b = _mm256_max_epi16(_mm256_min_epi16(high, top), none);
                const __m256i packed = _mm256_packus_epi16(_mm256_srli_epi16(_mm256_mullo_epi16(a, a), 9), _mm256_srli_epi16(_mm256_mullo_epi16(b, b), 9));
                _mm256_store_si256(reinterpret_cast<__m256i*>(out + i), _mm256_permute4x64_epi64(packed, 0xD8));
            }
#else
            for (int i = 0; i < width; ++i) {
                const std::uint16_t value = std::uint16_t(std::clamp<std::int16_t>(sum[i], 0, 255));
                out[i] = std::uint8_t(std::uint16_t(value * value) >> 9);
            }
#endif
        }
        alignas(32) float deep[hidden];
#ifdef __AVX2__
        __m256i low = _mm256_setzero_si256(), high = low;
        const __m256i ones = _mm256_set1_epi16(1);
        for (int i = 0; i < 2 * width; i += 32)
            for (int live = _mm256_movemask_ps(_mm256_castsi256_ps(_mm256_cmpgt_epi32(_mm256_load_si256(reinterpret_cast<const __m256i*>(lit + i)), _mm256_setzero_si256()))); live; live &= live - 1) {
                const int group = i / 4 + std::countr_zero(unsigned(live));
                int four;
                std::memcpy(&four, lit + group * 4, 4);
                const __m256i input = _mm256_set1_epi32(four), *weights = reinterpret_cast<const __m256i*>(dense[group]);
                low = _mm256_add_epi32(low, _mm256_madd_epi16(_mm256_maddubs_epi16(input, weights[0]), ones));
                high = _mm256_add_epi32(high, _mm256_madd_epi16(_mm256_maddubs_epi16(input, weights[1]), ones));
            }
        const __m256 step = _mm256_set1_ps(512.f / (255 * 255 * 64));
        __m256 first = _mm256_add_ps(_mm256_mul_ps(_mm256_cvtepi32_ps(low), step), _mm256_load_ps(bias));
        __m256 second = _mm256_add_ps(_mm256_mul_ps(_mm256_cvtepi32_ps(high), step), _mm256_load_ps(bias + 8));
        for (int hint = 0; hint < hintCount; ++hint) {
            const __m256 value = _mm256_broadcast_ss(hints + hint);
            first = _mm256_add_ps(first, _mm256_mul_ps(value, _mm256_load_ps(hintWeights[hint])));
            second = _mm256_add_ps(second, _mm256_mul_ps(value, _mm256_load_ps(hintWeights[hint] + 8)));
        }
        _mm256_store_ps(deep, first);
        _mm256_store_ps(deep + 8, second);
#else
        int totals[hidden] = {};
#ifdef __wasm_simd128__
        v128_t sums[hidden / 4] = {};
        for (int group = 0; group < 2 * width / 4; ++group) {
            int four;
            std::memcpy(&four, lit + group * 4, 4);
            if (!four) continue;
            const v128_t input = wasm_u16x8_extend_low_u8x16(wasm_i32x4_splat(four));
            for (int part = 0; part < hidden / 4; ++part) {
                const v128_t scales = wasm_v128_load(dense[group][4 * part]);
                const v128_t low = wasm_i32x4_dot_i16x8(input, wasm_i16x8_extend_low_i8x16(scales));
                const v128_t high = wasm_i32x4_dot_i16x8(input, wasm_i16x8_extend_high_i8x16(scales));
                sums[part] = wasm_i32x4_add(sums[part], wasm_i32x4_add(wasm_i32x4_shuffle(low, high, 0, 2, 4, 6), wasm_i32x4_shuffle(low, high, 1, 3, 5, 7)));
            }
        }
        std::memcpy(totals, sums, sizeof totals);
#else
        for (int i = 0; i < 2 * width; ++i)
            for (int row = 0; row < hidden; ++row) totals[row] += lit[i] * dense[i / 4][row][i % 4];
#endif
        for (int row = 0; row < hidden; ++row) {
            const int total = totals[row];
            deep[row] = float(total) * (512.f / (255 * 255 * 64)) + bias[row];
            for (int hint = 0; hint < hintCount; ++hint) deep[row] += hints[hint] * hintWeights[hint][row];
        }
#endif
        const int bucket = std::min((std::popcount(board.occupied()) - 1) / 4, buckets - 1);
        using Wide [[gnu::vector_size(32)]] = float;
        Wide parts = {};
        for (int half = 0; half < hidden; half += 8) {
            Wide value, scale;
            std::memcpy(&value, deep + half, sizeof value);
            std::memcpy(&scale, outer[bucket] + half, sizeof scale);
            const Wide floor = value > 0.f ? value : Wide{};
            parts += ((floor < 1.f ? floor : Wide{} + 1.f) + value * .01f) * scale;
        }
        Wide inputs[hidden / 8 + 2] = {}, lower[2], upper[2];
        std::memcpy(inputs, deep, sizeof deep);
        for (int half = 0; half < hidden / 8; ++half) {
            const Wide value = inputs[half], floor = value > 0.f ? value : Wide{};
            inputs[half] = (floor < 1.f ? floor : Wide{} + 1.f) + value * .01f;
        }
        std::memcpy(inputs + hidden / 8, hints, 12 * sizeof(float));
        const float* const given = reinterpret_cast<const float*>(inputs);
        const Wide* const rows = reinterpret_cast<const Wide*>(doubtIn);
        const Wide* const starts = reinterpret_cast<const Wide*>(doubtBias);
        const Wide* const ends = reinterpret_cast<const Wide*>(doubtOut);
        lower[0] = starts[0], upper[0] = starts[1], lower[1] = upper[1] = Wide{};
        for (int row = 0; row < hidden + 12; row += 2)
            for (int step : {0, 1}) {
                lower[step] += rows[2 * (row + step)] * given[row + step];
                upper[step] += rows[2 * (row + step) + 1] * given[row + step];
            }
        const Wide left = lower[0] + lower[1], right = upper[0] + upper[1];
        for (int side : {0, 1}) {
            const Wide sum = (left > 0.f ? left : Wide{}) * ends[2 * side] + (right > 0.f ? right : Wide{}) * ends[2 * side + 1];
            misses[side] = doubtBase[side] + sum[0] + sum[1] + sum[2] + sum[3] + sum[4] + sum[5] + sum[6] + sum[7];
        }
        float result = outerBias[bucket];
        for (int i = 0; i < 8; ++i) result += parts[i];
        return int(result * 400);
    }
};

Polisher polisher;

struct Evaluation {
    const Board& board;
    const Bitboard all;
    Score totals[2];
    int danger[2] = {};
    Bitboard army[2] = {}, attacks[2] = {}, attacksTwice[2] = {}, minorAttacks[2] = {}, rookAttacksOf[2] = {}, queenAttacks[2] = {};
    Bitboard pawnControl[2] = {}, bishopReach[2] = {}, knightReach[2] = {};
    Bitboard passed = 0;
    Score passes[2], aims[2], grips[2], forces[2];
    int hunters[2] = {};
    Bitboard pinned[2] = {}, veils[2] = {};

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

    template <Color us, Piece piece>
    void pieces() {
        constexpr Color them = !us;
        const Bitboard ownPawns = board.of(us, Pawn);
        const Bitboard stuck = ownPawns & forwardOne(them, all | pawnControl[them]);
        const Bitboard useful = ~(pawnControl[them] | stuck);
        const int enemyKing = board.king(them);

        const int row = piece - Knight;
        Bitboard through = all;
        if (piece == Bishop) through ^= board.of(us, Queen);
        if (piece == Rook) through ^= board.of(us, Queen) | board.of(us, Rook);
        Score sum;
        int threat = 0, hunting = 0;
        Bitboard once = attacks[us], twice = attacksTwice[us], own = 0;
        auto menace = [&](int term, int count = 1) { threat += dangerWeights[term] * count; };
        for (Bitboard movers = board.of(us, piece); movers;) {
            const int square = popLowest(movers);
            const Bitboard reach = pieceAttacks(piece, square, through);
            const int room = std::popcount(reach & useful);
            sum += weights[MobilityTerm + row * 28 + room];
            twice |= once & reach;
            once |= reach;
            own |= reach;

            const Bitboard near = reach & kingAttacks[enemyKing], wide = reach & wideRing[enemyKing];
            hunting += near != 0;
            menace(NearDanger, std::popcount(near));
            menace(WideDanger, std::popcount(wide));
        }
        grips[us] += sum;
        totals[us] += weights[PawnCountTerm + row * 9 + std::popcount(ownPawns)] * std::popcount(board.of(us, piece));
        danger[us] += threat + hunting * dangerWeights[AttackerDanger + row];
        hunters[us] += hunting;
        attacks[us] = once;
        attacksTwice[us] = twice;
        army[us] |= own;
        (piece <= Bishop ? minorAttacks : piece == Rook ? rookAttacksOf : queenAttacks)[us] |= own;
        if (piece == Knight) knightReach[us] = own;
        if (piece == Bishop) bishopReach[us] = own;
    }

    template <Color us>
    void pieces() {
        pieces<us, Knight>(), pieces<us, Bishop>(), pieces<us, Rook>(), pieces<us, Queen>();
        if (std::popcount(board.of(us, Bishop)) >= 2) totals[us] += weights[BishopPairTerm];
    }

    void pawns(Color us) {
        const Bitboard own = board.of(us, Pawn), enemy = board.of(!us, Pawn);
        for (Bitboard pawns = own; pawns;) {
            const int square = popLowest(pawns);
            if (passedSpan[us][square] & (enemy | (own & fileA << square % 8))) continue;
            add(us, PassedTerm + relative(us, square) / 8);
            passed |= bit(square);
        }
    }

    template <Color us>
    void passers() {
        constexpr Color them = !us;
        const int forward = us == White ? 8 : -8;
        Score sum;
        auto gain = [&](int term) { sum += weights[term]; };
        for (Bitboard pawns = passed & board.colors[us]; pawns;) {
            const int square = popLowest(pawns), next = square + forward;
            const int rank = relative(us, square) / 8;
            const Bitboard ahead = passedSpan[us][square] & fileA << square % 8;
            if (!(all & bit(next))) gain(PassedFreeTerm + rank);
            if (!(ahead & (attacks[them] | all))) gain(PassedSafeTerm + rank);
            if (rank < 3) continue;
            if (rank >= 5) {
                if (us == board.turn && !((all | attacks[them]) & bit(next))) gain(PushPassedTerm);
            }
            gain(PassedOwnKingTerm + distance(board.king(us), next));
            gain(PassedEnemyKingTerm + distance(board.king(them), next));
        }
        passes[us] += sum;
    }

    void shelter(Color us) {
        const Color them = !us;
        const int king = board.king(us), file = king % 8;
        const Bitboard ownPawns = board.of(us, Pawn), enemyPawns = board.of(them, Pawn);
        for (int near = std::max(file - 1, 0); near <= std::min(file + 1, 7); ++near)
        {
            const Bitboard before = passedSpan[us][king] & fileA << near;
            auto steps = [&](Bitboard set) { return us == White ? lowest(set) / 8 - king / 8 : king / 8 - (63 - std::countl_zero(set)) / 8; };
            const int wall = ownPawns & before ? std::min(steps(ownPawns & before), 4) : 0;
            const int storm = enemyPawns & before ? std::min(steps(enemyPawns & before), 5) : 0;
            if (!wall) endanger(them, ShelterDanger);
            else if (wall > 1) endanger(them, WallDanger + wall - 2);
            if (storm) endanger(them, StormDanger + storm - 1);
        }
    }

    template <Color us>
    void threats() {
        constexpr Color them = !us;
        const Bitboard enemy = board.colors[them] & ~board.of(them, King);
        const Bitboard loose = enemy & attacks[us] & ~attacks[them];
        Score sum;
        const Bitboard officers = enemy & ~board.pieces[Pawn];

        const Bitboard close = kingAttacks[board.king(us)] & ~attacks[them], doubled = attacksTwice[us] & ~pawnControl[them];
        for (Bitboard targets = enemy & attacks[us]; targets;) {
            const int square = popLowest(targets);
            auto on = [&](Bitboard set) { return int(set >> square & 1); };
            const int state = on(pawnControl[us]) + 2 * on(minorAttacks[us]) + 4 * on(rookAttacksOf[us]) + 8 * on(close) + 16 * on(loose) + 32 * on(doubled);
            sum += threatScores[board.squares[square]][state];
        }
        if (us == board.turn) sum += weights[HangingTurnTerm] * std::popcount(officers & (loose | pawnControl[us]));
        for (Bitboard hidden = pinned[them]; hidden;) sum += weights[PinnedTerm + int(board.squares[popLowest(hidden)])];
        aims[us] += sum;
        add(us, TempoTerm, us == board.turn);
    }

    void findPins(Color owner) {
        const int king = board.king(owner);
        for (Bitboard far = board.rays(king, !owner); far;) {
            const Bitboard blockers = between[king][popLowest(far)] & all;
            if (std::popcount(blockers) != 1) continue;
            pinned[owner] |= blockers & board.colors[owner];
            veils[!owner] |= blockers & board.colors[!owner];
        }
    }

    template <Color us>
    void kingDanger() {
        constexpr Color them = !us;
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
        endanger(us, PairDanger, hunters[us] * (hunters[us] - 1) / 2);
        endanger(us, BaseDanger);
        endanger(us, EscapeDanger, std::popcount(kingAttacks[king] & ~board.colors[them] & ~attacks[us]));
        endanger(us, TurnDanger, us == board.turn);
        const Bitboard ring = kingAttacks[king], court = campZone[them][king], officers = ~board.pieces[Pawn] & ~board.pieces[King];
        endanger(us, HostDanger, std::popcount(court & officers & board.colors[us]));
        endanger(us, KeeperDanger, std::popcount(court & officers & board.colors[them]));
        const Bitboard open = ~attacks[us] & ~board.colors[them];
        const Bitboard step = ring & open;
        Bitboard air = step;
        for (Bitboard spots = step; spots;) air |= kingAttacks[popLowest(spots)] & open;
        endanger(us, AirDanger + std::min(std::popcount(air & ~bit(king)) / 3, 3));
        endanger(us, ContactDanger, std::popcount(ring & queenAttacks[us] & attacksTwice[us] & ~army[them] & ~board.colors[us]));
        endanger(us, PressDanger, std::popcount(ring & attacksTwice[us]));
        endanger(us, CastleDanger, bool(board.castling >> (them == White ? 0 : 2) & 3));
        if (const int rank = relative(them, king) / 8) endanger(us, RankDanger + std::min(rank, 3) - 1);
        const Bitboard bishops = board.pieces[Bishop];
        endanger(us, OppositeDanger, std::popcount(bishops) == 2 && std::popcount(bishops & board.colors[us]) == 1 && std::popcount(bishops & darkSquares) == 1);
        const Bitboard heavy = board.colors[us] & (board.pieces[Rook] | board.pieces[Queen]);
        endanger(us, BareFileDanger, std::popcount(heavy & (adjacentFiles[king] | fileA << king % 8) & ~columns(board.of(them, Pawn))));
        const int peril = std::max(danger[us], 0) / 8;
        const int force = peril < dangerKnee ? peril * peril / dangerKnee : 2 * peril - dangerKnee;
        forces[us] = {force, force * dangerEnd / 64};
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
        if (entry.key != key) {
            for (Color color : {White, Black}) {
                pawns(color);
                shelter(color);
            }
            entry.key = key;
            entry.passed = passed;
            std::copy_n(totals, 2, entry.totals);
            std::copy_n(danger, 2, entry.danger);
            return;
        }
        passed = entry.passed;
        std::copy_n(entry.totals, 2, totals);
        std::copy_n(entry.danger, 2, danger);
    }

    int run() {
        structure();
        for (Color color : {White, Black}) findPins(color);
        pieces<White>(), pieces<Black>();
        passers<White>(), threats<White>();
        passers<Black>(), threats<Black>();
        kingDanger<White>(), kingDanger<Black>();
        const Score base = totals[White] - totals[Black];
        const Score lead = base + (passes[White] - passes[Black]) + (aims[White] - aims[Black]) + (grips[White] - grips[Black]) + (forces[White] - forces[Black]);
        WideScore placed;
        int phase = 0;
        for (Bitboard men = all; men;) {
            const int square = popLowest(men);
            const Piece piece = board.squares[square];
            placed += placement[board.colors[White] & bit(square) ? White : Black][piece][square];
            phase += phaseWeight[piece];
        }
        const int middleScore = lead.middle() + placed.middle();
        int end = lead.end() + placed.end();
        const Color strong = end > 0 ? White : Black, weak = !strong;
        int scale = 64;
        const Bitboard strongPawns = board.of(strong, Pawn), bishops = board.pieces[Bishop];
        const bool bare = board.colors[weak] == board.of(weak, King);
        if (cannotWin(strong)) scale = 0;
        else if (bare && weight(strong) > material[Bishop].end()) {
            const int king = board.king(weak), other = board.king(strong);
            const int file = std::min(king % 8, 7 - king % 8), rank = std::min(king / 8, 7 - king / 8);
            int corner = file + rank;
            if (weight(strong) <= material[Knight].end() + material[Bishop].end() && board.of(strong, Knight) && !strongPawns) {
                const bool dark = bishops & darkSquares;
                corner = std::min(distance(king, dark ? 0 : 7), distance(king, dark ? 63 : 56)) * 2;
            }
            const int drive = 400 + 15 * (6 - corner) + 8 * (7 - distance(king, other));
            end += strong == White ? drive : -drive;
        }
        else if (!strongPawns) scale = std::clamp((weight(strong) - weight(weak)) / 6 - 30, 6, 64);
        else {
            const int files = std::popcount(columns(strongPawns) & 0xFF);
            scale = std::min(64, 42 + 4 * files + 3 * std::popcount(passed & strongPawns));
            const bool opposite = std::popcount(bishops & board.colors[White]) == 1 && std::popcount(bishops & board.colors[Black]) == 1
                               && std::popcount(bishops & darkSquares) == 1;
            if (opposite) scale -= board.pieces[Knight] | board.pieces[Rook] | board.pieces[Queen] ? 8 : 26;
        }
        if (!scale) return 0;
        const int late = scale;
        end = end * scale / 64;

        const int middle = std::min(phase, fullPhase);
        int total = (middleScore * middle + end * (fullPhase - middle)) / fullPhase;
        const Color us = board.turn, them = !us;
        core = us == White ? total : -total;
        lone = bare;
        if (lone) return core;
        using Whole [[gnu::vector_size(32)]] = std::int32_t;
        using Real [[gnu::vector_size(32)]] = float;
        const Score mine[] = {grips[us], grips[them], passes[us], passes[them], aims[us], aims[them], forces[us], forces[them]};
        const float early = float(middle) / (200 * fullPhase), final = float((fullPhase - middle) * late) / (200 * 64 * fullPhase), sign = us == White ? 1 : -1;
        Whole packed;
        std::memcpy(&packed, mine, sizeof packed);
        const Whole ends = packed << 16 >> 16, middles = (packed - ends) >> 16;
        const Real mixed = __builtin_convertvector(middles, Real) * early + __builtin_convertvector(ends, Real) * final;
        std::memcpy(hints, &mixed, sizeof mixed);
        hints[8] = sign * (float(base.middle() + placed.middle()) * early + float(base.end() + placed.end()) * final);
        hints[9] = early * 200;
        hints[10] = final * 200;
        hints[11] = float(core) / 200;
        for (float& hint : hints) hint = std::min(std::max(hint, -4.f), 4.f);
        return core + polisher.score(board, hints);
    }

    int core = 0;
    bool lone = false;
    alignas(32) float hints[12] = {};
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
        return {(win - loss) / (1 + win + loss), out[3]};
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
    const float plies = std::expm1(std::clamp(away, 0.0f, 1.05f) * std::log(101.0f));
    return int(gentle * (1 - trust) + trust * lead * (winning + 15 * (100 - plies) + 300 * (33 - left)));
}

alignas(64) constexpr unsigned char brainFile[] = {
#embed "brain.net"
};

struct Brain {
    static constexpr int width = 768, areas = 8, first = 16, second = 32, stacks = 8, block = 128, half = width / 2;
    using Lane [[gnu::vector_size(32), gnu::may_alias]] = std::int16_t;
    using Slim [[gnu::vector_size(16), gnu::may_alias]] = std::int8_t;
    using Real [[gnu::vector_size(32), gnu::may_alias]] = float;

    struct Spot {
        alignas(64) std::int16_t sum[2][width];
        alignas(32) std::uint8_t squares[64];
        Bitboard colors[2];
        std::int8_t zone[2];
    };

    struct View {
        alignas(64) std::int16_t sum[width];
        alignas(32) std::uint8_t squares[64];
        Bitboard colors[2];
    };

    alignas(64) std::int16_t start[width], most[width], lift[half];
    alignas(64) std::int8_t features[areas][13 * 64][width];
    alignas(64) std::int8_t dense[stacks][width / 4][first][4];
    alignas(32) float gain[stacks][first], bias[stacks][first], inner[stacks][2 * first][second], innerBias[stacks][second], outer[stacks][second], outerBias[stacks];
    alignas(32) float doubt[stacks][2][second], doubtBias[stacks][2];
    View views[2][2 * areas];
    Spot trail[128];
    float misses[2];

    static int areaOf(int king) {
        const int file = king % 8, rank = king / 8;
        return rank == 0 ? file : rank == 1 ? 4 + file / 2 : rank <= 3 ? 6 : 7;
    }

    void init() {
        const unsigned char* from = brainFile;
        auto take = [&](void* to, std::size_t size) { std::memcpy(to, from, size), from += size; };
        take(start, sizeof start), take(most, sizeof most), take(lift, sizeof lift);
        for (auto& area : features) {
            take(area, sizeof area / 13 * 12);
            for (auto& row : area) for (int at = 0; at < width; at += 32) {
                std::int8_t mixed[32];
                for (int i = 0; i < 16; ++i) mixed[2 * i] = row[at + i], mixed[2 * i + 1] = row[at + 16 + i];
                std::memcpy(row + at, mixed, sizeof mixed);
            }
        }
        take(dense, sizeof dense), take(gain, sizeof gain), take(bias, sizeof bias), take(inner, sizeof inner), take(innerBias, sizeof innerBias);
        take(outer, sizeof outer), take(outerBias, sizeof outerBias), take(doubt, sizeof doubt), take(doubtBias, sizeof doubtBias);
        static_assert(sizeof brainFile == sizeof start + sizeof most + sizeof lift + sizeof features / 13 * 12 + sizeof dense + sizeof gain + sizeof bias + sizeof inner + sizeof innerBias + sizeof outer + sizeof outerBias + sizeof doubt + sizeof doubtBias);
        for (auto& side : views) for (View& view : side) {
            std::copy_n(start, width, view.sum);
            std::fill_n(view.squares, 64, std::uint8_t(Empty));
            view.colors[0] = view.colors[1] = 0;
        }
        for (Spot& spot : trail) spot.zone[0] = spot.zone[1] = -1;
#ifdef __AVX2__
        for (auto& stack : dense) for (int group = 0; group < width / 4; group += 8) {
            std::int8_t mixed[8][first][4];
            constexpr int order[] = {0, 1, 4, 5, 2, 3, 6, 7};
            for (int i = 0; i < 8; ++i) std::memcpy(mixed[i], stack[group + order[i]], sizeof mixed[i]);
            std::memcpy(stack[group], mixed, sizeof mixed);
        }
#endif
    }

    template <class Past>
    static Bitboard difference(const Past& past, const Board& board) {
        const auto* now = reinterpret_cast<const std::uint8_t*>(board.squares);
        Bitboard same = 0;
#ifdef __AVX2__
        for (int i : {0, 32}) same |= Bitboard(std::uint32_t(_mm256_movemask_epi8(_mm256_cmpeq_epi8(_mm256_load_si256(reinterpret_cast<const __m256i*>(past.squares + i)), _mm256_loadu_si256(reinterpret_cast<const __m256i*>(now + i)))))) << i;
#else
        for (int i = 0; i < 64; ++i) same |= Bitboard(past.squares[i] == now[i]) << i;
#endif
        return ~same | (past.colors[0] ^ board.colors[0]) | (past.colors[1] ^ board.colors[1]);
    }

    template <class Past>
    static void remember(Past& past, const Board& board) {
        std::memcpy(past.squares, board.squares, 64);
        past.colors[0] = board.colors[0], past.colors[1] = board.colors[1];
    }

    static Lane evens(Lane pairs) {
#ifdef __AVX2__
        return Lane(_mm256_maddubs_epi16(_mm256_set1_epi16(1), __m256i(pairs)));
#else
        return (pairs << 8) >> 8;
#endif
    }

    static Lane odds(Lane pairs) { return pairs >> 8; }
    static Lane pairsAt(const std::int8_t* row) { return *reinterpret_cast<const Lane*>(row); }

    template <int Comes, int Goes>
    static void step(const std::int16_t* from, std::int16_t* to, const std::int8_t* const* come, const std::int8_t* const* gone) {
        for (int i = 0; i < width; i += 32) {
            Lane low = *reinterpret_cast<const Lane*>(from + i), high = *reinterpret_cast<const Lane*>(from + i + 16);
            for (int k = 0; k < Comes; ++k) {
                const Lane pairs = pairsAt(come[k] + i);
                low += evens(pairs), high += odds(pairs);
            }
            for (int k = 0; k < Goes; ++k) {
                const Lane pairs = pairsAt(gone[k] + i);
                low -= evens(pairs), high -= odds(pairs);
            }
            *reinterpret_cast<Lane*>(to + i) = low, *reinterpret_cast<Lane*>(to + i + 16) = high;
        }
    }

    template <class Past>
    void carry(const Past& past, const std::int16_t* from, std::int16_t* to, const Board& board, Bitboard changed, int us, int flip, int area) const {
        const std::int8_t *come[64], *gone[64];
        int comes = 0, goes = 0;
        for (; changed; changed &= changed - 1) {
            const int square = std::countr_zero(changed), seat = square ^ flip, was = past.squares[square], is = board.squares[square];
            gone[goes] = features[area][(was + 6 * !(past.colors[us] >> square & 1)) * 64 + seat];
            come[comes] = features[area][(is + 6 * !(board.colors[us] >> square & 1)) * 64 + seat];
            goes += was != Empty, comes += is != Empty;
        }
        if (comes == 1 && goes == 1) return step<1, 1>(from, to, come, gone);
        if (comes == 1 && goes == 2) return step<1, 2>(from, to, come, gone);
        if (comes == 2 && goes == 2) return step<2, 2>(from, to, come, gone);
        for (int at = 0; at < width; at += block) {
            Lane sum[block / 16];
            for (int i = 0; i < block / 16; ++i) sum[i] = reinterpret_cast<const Lane*>(from + at)[i];
            for (int k = 0; k < comes; ++k) for (int i = 0; i < block / 16; i += 2) {
                const Lane pairs = pairsAt(come[k] + at + i * 16);
                sum[i] += evens(pairs), sum[i + 1] += odds(pairs);
            }
            for (int k = 0; k < goes; ++k) for (int i = 0; i < block / 16; i += 2) {
                const Lane pairs = pairsAt(gone[k] + at + i * 16);
                sum[i] -= evens(pairs), sum[i + 1] -= odds(pairs);
            }
            for (int i = 0; i < block / 16; ++i) reinterpret_cast<Lane*>(to + at)[i] = sum[i];
        }
    }

    const Spot& follow(const Board& board, int ply) {
        Spot& here = trail[ply];
        Spot* const past[] = {&trail[std::max(ply - 1, 0)], &here, &trail[std::max(ply - 2, 0)]};
        int zone[2], flip[2];
        for (int us : {0, 1}) {
            const int king = board.king(Color(us)), turned = king % 8 > 3;
            flip[us] = (us == White ? 0 : 56) ^ (turned ? 7 : 0);
            zone[us] = areaOf(king ^ flip[us]) + areas * turned;
        }
        Bitboard changed[3];
        int count[3], ready = 0;
        const Spot* source[2] = {};
        int chosen[2];
        for (int us : {0, 1}) {
            int least = 9;
            chosen[us] = -1;
            for (int i = 0; i < 3 && least > 2; ++i) {
                if (past[i]->zone[us] != zone[us]) continue;
                if (!(ready >> i & 1)) changed[i] = difference(*past[i], board), count[i] = std::popcount(changed[i]), ready |= 1 << i;
                if (count[i] < least) least = count[i], chosen[us] = i;
            }
            if (chosen[us] >= 0) source[us] = past[chosen[us]];
        }
        for (int us : {0, 1}) {
            if (source[us]) { advance(board, here, *source[us], changed[chosen[us]], us, flip[us], zone[us]); continue; }
            View& view = views[us][zone[us]];
            carry(view, view.sum, view.sum, board, difference(view, board), us, flip[us], zone[us] % areas);
            remember(view, board);
            std::memcpy(here.sum[us], view.sum, sizeof view.sum);
            here.zone[us] = std::int8_t(zone[us]);
        }
        remember(here, board);
        return here;
    }

    void advance(const Board& board, Spot& here, const Spot& past, Bitboard changed, int us, int flip, int zone) {
        if (changed) carry(past, past.sum[us], here.sum[us], board, changed, us, flip, zone % areas);
        else if (&past != &here) std::memcpy(here.sum[us], past.sum[us], sizeof here.sum[us]);
        here.zone[us] = std::int8_t(zone);
    }

    int score(const Board& board, int ply) {
        alignas(32) std::uint8_t lit[width];
#ifdef __AVX2__
        std::uint64_t live[(width + 255) / 256] = {};
#endif
        const Color us = board.turn;
        const Spot& spot = follow(board, ply);
        const int stack = std::min((std::popcount(board.occupied()) - 1) / 4, stacks - 1);
        for (int side : {0, 1}) {
            const std::int16_t* sum = spot.sum[side ? !us : us];
            std::uint8_t* out = lit + side * half;
#ifdef __AVX2__
            const __m256i none = _mm256_setzero_si256();
            auto row16 = [](const std::int16_t* at) { return _mm256_load_si256(reinterpret_cast<const __m256i*>(at)); };
            auto part = [&](int at) {
                const __m256i a = _mm256_max_epi16(_mm256_min_epi16(row16(sum + at), row16(most + at)), none), b = _mm256_min_epi16(row16(sum + half + at), row16(most + half + at));
                return _mm256_mulhrs_epi16(_mm256_mullo_epi16(a, row16(lift + at)), b);
            };
            for (int from = 0; from < half; from += 128) {
            std::uint64_t some = 0;
            for (int i = from; i < from + 128; i += 32) {
                const __m256i row = _mm256_packus_epi16(part(i), part(i + 16));
                _mm256_store_si256(reinterpret_cast<__m256i*>(out + i), row);
                some |= std::uint64_t(_mm256_movemask_ps(_mm256_castsi256_ps(_mm256_cmpgt_epi32(row, none)))) << (i - from) / 4;
            }
            const int at = side * half + from;
            live[at / 256] |= some << (at / 4 % 64);
            }
#elif defined(__wasm_simd128__)
            auto part = [&](int at) {
                const v128_t a = wasm_i16x8_max(wasm_i16x8_min(wasm_v128_load(sum + at), wasm_v128_load(most + at)), wasm_i16x8_splat(0));
                const v128_t b = wasm_i16x8_max(wasm_i16x8_min(wasm_v128_load(sum + half + at), wasm_v128_load(most + half + at)), wasm_i16x8_splat(0));
                return wasm_i16x8_q15mulr_sat(wasm_i16x8_mul(a, wasm_v128_load(lift + at)), b);
            };
            for (int i = 0; i < half; i += 16) wasm_v128_store(out + i, wasm_u8x16_narrow_i16x8(part(i), part(i + 8)));
#else
            for (int i = 0; i < half; ++i) {
                const int value = std::clamp<std::int16_t>(sum[i], 0, most[i]) * lift[i] * std::clamp<std::int16_t>(sum[half + i], 0, most[half + i]);
                out[i] = std::uint8_t((value + 16384) >> 15);
            }
#endif
        }
        alignas(32) int totals[first] = {};
        const auto* weights = dense[stack];
#ifdef __AVX2__
        __m256i low = _mm256_setzero_si256(), high = low;
        const __m256i ones = _mm256_set1_epi16(1);
        for (int part = 0; part < (width + 255) / 256; ++part)
            for (std::uint64_t left = live[part]; left; left &= left - 1) {
                const int group = part * 64 + std::countr_zero(left);
                int four;
                std::memcpy(&four, lit + group * 4, 4);
                const __m256i input = _mm256_set1_epi32(four), *row = reinterpret_cast<const __m256i*>(weights[group]);
                low = _mm256_add_epi32(low, _mm256_madd_epi16(_mm256_maddubs_epi16(input, row[0]), ones));
                high = _mm256_add_epi32(high, _mm256_madd_epi16(_mm256_maddubs_epi16(input, row[1]), ones));
            }
        _mm256_store_si256(reinterpret_cast<__m256i*>(totals), low), _mm256_store_si256(reinterpret_cast<__m256i*>(totals + 8), high);
#elif defined(__wasm_simd128__)
        v128_t sums[first / 4] = {};
        for (int group = 0; group < width / 4; ++group) {
            int four;
            std::memcpy(&four, lit + group * 4, 4);
            if (!four) continue;
            const v128_t input = wasm_u16x8_extend_low_u8x16(wasm_i32x4_splat(four));
            for (int part = 0; part < first / 4; ++part) {
                const v128_t scales = wasm_v128_load(weights[group][4 * part]);
                const v128_t low = wasm_i32x4_dot_i16x8(input, wasm_i16x8_extend_low_i8x16(scales));
                const v128_t high = wasm_i32x4_dot_i16x8(input, wasm_i16x8_extend_high_i8x16(scales));
                sums[part] = wasm_i32x4_add(sums[part], wasm_i32x4_add(wasm_i32x4_shuffle(low, high, 0, 2, 4, 6), wasm_i32x4_shuffle(low, high, 1, 3, 5, 7)));
            }
        }
        std::memcpy(totals, sums, sizeof totals);
#else
        for (int group = 0; group < width / 4; ++group) {
            int four;
            std::memcpy(&four, lit + group * 4, 4);
            if (four) for (int row = 0; row < first; ++row) for (int k = 0; k < 4; ++k) totals[row] += lit[group * 4 + k] * weights[group][row][k];
        }
#endif
        alignas(32) float ramp[first], bend[first];
        for (int i = 0; i < first; i += 8) {
            using Whole [[gnu::vector_size(32), gnu::may_alias]] = int;
            const Real value = __builtin_convertvector(*reinterpret_cast<const Whole*>(totals + i), Real) * *reinterpret_cast<const Real*>(gain[stack] + i) + *reinterpret_cast<const Real*>(bias[stack] + i);
            const Real one = Real{} + 1.f, capped = value < one ? value : one, near = capped > -one ? capped : -one;
            *reinterpret_cast<Real*>(ramp + i) = (capped > 0.f ? capped : Real{}) + .01f * value;
            *reinterpret_cast<Real*>(bend + i) = near * near;
        }
        Real deep[second / 8], other[second / 8] = {};
        std::memcpy(deep, innerBias[stack], sizeof deep);
        for (int i = 0; i < first; ++i) {
            const Real *up = reinterpret_cast<const Real*>(inner[stack][i]), *side = reinterpret_cast<const Real*>(inner[stack][first + i]);
            for (int k = 0; k < second / 8; ++k) deep[k] += up[k] * ramp[i], other[k] += side[k] * bend[i];
        }
        for (int k = 0; k < second / 8; ++k) deep[k] += other[k];
        Real sum = {}, less = {}, more = {};
        for (int k = 0; k < second / 8; ++k) {
            const Real floor = deep[k] > 0.f ? deep[k] : Real{}, value = (floor < 1.f ? floor : Real{} + 1.f) + deep[k] * .01f;
            sum += value * reinterpret_cast<const Real*>(outer[stack])[k];
            less += value * reinterpret_cast<const Real*>(doubt[stack][0])[k];
            more += value * reinterpret_cast<const Real*>(doubt[stack][1])[k];
        }
        auto total = [](Real row) {
            using Half [[gnu::vector_size(16)]] = float;
            const Half four = __builtin_shufflevector(row, row, 0, 1, 2, 3) + __builtin_shufflevector(row, row, 4, 5, 6, 7);
            return (four[0] + four[2]) + (four[1] + four[3]);
        };
        misses[0] = doubtBias[stack][0] + total(less), misses[1] = doubtBias[stack][1] + total(more);
        return int((outerBias[stack] + total(sum)) * 400);
    }
};

Brain brain;

Page* pages;
std::size_t pageMask;

#ifdef TRAINING
void observe(const Board& board);
#endif

constexpr float usualMiss = 45;

Bitboard reachOf(const Board& board, Color color) {
    Bitboard reach = pawnControlOf(color, board.of(color, Pawn));
    const Bitboard own = board.colors[color], all = board.occupied(), queens = board.pieces[Queen];
    for (Bitboard knights = own & board.pieces[Knight]; knights;) reach |= knightAttacks[popLowest(knights)];
    for (Bitboard sliders = own & (board.pieces[Bishop] | queens); sliders;) reach |= bishopAttacks(popLowest(sliders), all);
    for (Bitboard sliders = own & (board.pieces[Rook] | queens); sliders;) reach |= rookAttacks(popLowest(sliders), all);
    return reach | kingAttacks[board.king(color)];
}

int evaluate(const Board& board, int ply) {
    CachedScore& cached = pages[board.key & pageMask].scoreOf(board.key);
    if (cached.key != board.key) {
#ifdef TRAINING
        observe(board);
#endif
        const int people = std::popcount(board.occupied());
        if (people > netMen) {
            const Bitboard reach[] = {reachOf(board, White), reachOf(board, Black)};
            const int score = brain.score(board, ply);
            auto ratio = [&](int side) { return std::int16_t(std::clamp(64 * 100 * brain.misses[side] / usualMiss, 0.f, 512.f)); };
            cached = {board.key, score, {ratio(0), ratio(1)}, {reach[White], reach[Black]}};
            return score;
        }
        Evaluation evaluation(board);
        polisher.misses[0] = Polisher::doubtMean[0], polisher.misses[1] = Polisher::doubtMean[1];
        int score = evaluation.run();
        auto ratio = [&](int side) { return std::int16_t(std::clamp(64 * polisher.misses[side] / Polisher::doubtMean[side], 0.f, 512.f)); };
        const int men = std::popcount(board.occupied());
        if (men > 2 && men <= netMen) polisher.misses[0] = Polisher::doubtMean[0], polisher.misses[1] = Polisher::doubtMean[1];
        if (men > 2 && men <= netMen) score = endgameScore(board, evaluation.attacks, score);
        cached = {board.key, score, {ratio(0), ratio(1)}, {evaluation.attacks[White], evaluation.attacks[Black]}};
    }
    return cached.score;
}

int unsure(const Board& board, int side) {
    const CachedScore& cached = pages[board.key & pageMask].scoreOf(board.key);
    return cached.key == board.key ? cached.misses[side] : 64;
}

Bitboard attackedBy(const Board& board, Color color) {
    const CachedScore& cached = pages[board.key & pageMask].scoreOf(board.key);
    return cached.key == board.key ? cached.attacks[color] : reachOf(board, color);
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
        else if (word == "movetime" && input >> limits.hard) limits.hard = std::max(limits.hard - reserve, limits.hard * 9 / 10);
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
    polisher.init();
    brain.init();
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

#elif !defined(TRAINING)

constexpr int defaultReserve = 30, maxReserve = 5000, maxMegabytes = 16384;

int main() {
    init();
    static Search search;
    Game game;
    int reserve = defaultReserve;
    std::thread worker;
    bool endless = false;
    auto finish = [&] {
        if (endless) search.stopped = true;
        if (worker.joinable()) worker.join();
    };

    std::string text;
    while (std::getline(std::cin, text)) {
        std::istringstream input(text);
        std::string command;
        input >> command;
        if (command == "uci") {
            say("id name Birbal 04.00\nid author Himaghna\noption name Hash type spin default " + std::to_string(tableMegabytes)
                + " min 1 max " + std::to_string(maxMegabytes) + "\noption name Move Overhead type spin default "
                + std::to_string(defaultReserve) + " min 0 max " + std::to_string(maxReserve) + "\nuciok");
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
        else if (command == "isready") say("readyok");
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
            const Limits limits = parseLimits(input, game.board.turn, reserve);
            endless = limits.endless();
            search.stopped = false;
            worker = std::thread([game, limits] {
                Move move = search.think(game.board, game.keys, limits);
                say("bestmove " + (move == noMove ? "0000" : move.text()));
            });
        }
        else if (command == "eval") say("eval " + std::to_string(evaluate(game.board)));
        else if (command == "perft") {
            int depth = 1;
            input >> depth;
            say("nodes " + std::to_string(perft(game.board, depth)));
        }
    }
    finish();
}

#endif
