#include "board.h"
#include "search.h"

#include <thread>

struct Score {
    int middle = 0, end = 0;

    Score operator+(Score other) const { return {middle + other.middle, end + other.end}; }
    Score operator-(Score other) const { return {middle - other.middle, end - other.end}; }
    Score operator*(int factor) const { return {middle * factor, end * factor}; }
    Score& operator+=(Score other) { return *this = *this + other; }
};

constexpr Score material[] = {{85, 115}, {325, 295}, {335, 320}, {480, 540}, {970, 980}, {0, 0}};
constexpr Score mobility[] = {{0, 0}, {4, 4}, {5, 5}, {3, 5}, {2, 4}, {0, 0}};
constexpr int usualMobility[] = {0, 4, 6, 7, 13, 0};
constexpr int attackWeight[] = {0, 3, 3, 4, 6, 0};
constexpr int phaseWeight[] = {0, 1, 1, 2, 4, 0};
constexpr int fullPhase = 24;

constexpr Score tempo = {15, 10};
constexpr Score bishopPair = {25, 50};
constexpr Score isolatedPawn = {-12, -14};
constexpr Score doubledPawn = {-8, -18};
constexpr Score backwardPawn = {-8, -10};
constexpr Score supportedPawn = {5, 4};
constexpr Score openFile = {30, 12};
constexpr Score halfOpenFile = {14, 8};
constexpr Score outpost = {24, 14};
constexpr Score pawnThreat = {45, 35};
constexpr Score minorThreat = {30, 25};
constexpr Score hangingPiece = {18, 22};

constexpr Bitboard fileA = 0x0101010101010101ULL;
constexpr Bitboard darkSquares = 0xAA55AA55AA55AA55ULL;

Score placement[6][64];
Bitboard adjacentFiles[64], passedSpan[2][64], supportSpan[2][64];

constexpr int relative(Color color, int square) { return color == White ? square : square ^ 56; }

int distance(int a, int b) {
    return std::max(std::abs(a % 8 - b % 8), std::abs(a / 8 - b / 8));
}

Score placementOf(Piece piece, int square) {
    const int rank = square / 8, file = std::min(square % 8, 7 - square % 8);
    const int centre = file + std::min(rank, 7 - rank);
    switch (piece) {
        case Pawn: return {3 * (rank - 1) + (file >= 2 ? 6 * (std::min(rank, 4) - 1) : 0), 8 * (rank - 1)};
        case Knight: return {8 * centre - 28, 6 * centre - 20};
        case Bishop: return {4 * centre - 10 - 8 * (rank == 0), 3 * centre - 8};
        case Rook: return {3 * file - 4 + 14 * (rank == 6), 12 * (rank == 6)};
        case Queen: return {centre - 3, 5 * centre - 14};
        default: {
            constexpr int shelter[] = {18, 25, -8, -15};
            return {shelter[file] - 22 * rank, 10 * centre - 30};
        }
    }
}

void initEvaluation() {
    for (int square = 0; square < 64; ++square) {
        for (int piece = Pawn; piece <= King; ++piece)
            placement[piece][square] = material[piece] + placementOf(Piece(piece), square);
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

struct Evaluation {
    const Board& board;
    const Bitboard all;
    Bitboard attacks[2] = {}, minorAttacks[2] = {}, pawnControl[2] = {}, kingZone[2];
    int danger[2] = {}, attackers[2] = {};
    int phase = 0;

    explicit Evaluation(const Board& position) : board(position), all(position.occupied()) {
        for (Color color : {White, Black}) {
            const int king = board.king(color);
            kingZone[color] = kingAttacks[king] | bit(king);
            attacks[color] = kingAttacks[king];
            for (Bitboard pawns = board.of(color, Pawn); pawns;) pawnControl[color] |= pawnAttacks[color][popLowest(pawns)];
            attacks[color] |= pawnControl[color];
        }
    }

    Score pieces(Color us) {
        const Color them = !us;
        const Bitboard ownPawns = board.of(us, Pawn), enemyPawns = board.of(them, Pawn);
        const Bitboard useful = ~(pawnControl[them] | ownPawns | board.of(us, King));
        const int target = board.king(them);
        Score score = placement[King][relative(us, board.king(us))];

        for (Piece piece : {Knight, Bishop, Rook, Queen}) {
            const Bitboard checks = pieceAttacks(piece, target, all) & ~board.colors[us];
            for (Bitboard movers = board.of(us, piece); movers;) {
                const int square = popLowest(movers);
                const Bitboard reach = pieceAttacks(piece, square, all);
                score += placement[piece][relative(us, square)];
                score += mobility[piece] * (std::popcount(reach & useful) - usualMobility[piece]);
                phase += phaseWeight[piece];
                attacks[us] |= reach;
                if (piece <= Bishop) minorAttacks[us] |= reach;

                if (reach & kingZone[them]) {
                    ++attackers[us];
                    danger[us] += attackWeight[piece] * std::popcount(reach & kingZone[them]);
                }
                if (reach & checks & ~pawnControl[them]) danger[us] += attackWeight[piece];

                const Bitboard file = fileA << square % 8;
                if (piece == Rook && !(file & ownPawns)) score += file & enemyPawns ? halfOpenFile : openFile;
                if (piece == Knight && relative(us, square) / 8 >= 3 && pawnControl[us] & bit(square)
                    && !(passedSpan[us][square] & adjacentFiles[square] & enemyPawns)) score += outpost;
            }
        }
        if (std::popcount(board.of(us, Bishop)) >= 2) score += bishopPair;
        return score;
    }

    Score pawns(Color us) const {
        const Color them = !us;
        const Bitboard own = board.of(us, Pawn), enemy = board.of(them, Pawn);
        const int forward = us == White ? 8 : -8;
        Score score;

        for (Bitboard pawns = own; pawns;) {
            const int square = popLowest(pawns), next = square + forward;
            const int rank = relative(us, square) / 8;
            const Bitboard ahead = passedSpan[us][square] & fileA << square % 8;
            score += placement[Pawn][relative(us, square)];

            if (!(adjacentFiles[square] & own)) score += isolatedPawn;
            else if (!(supportSpan[us][square] & own) && pawnControl[them] & bit(next)) score += backwardPawn;
            if (ahead & own) score += doubledPawn;
            if (pawnControl[us] & bit(square)) score += supportedPawn * (rank - 1);

            if (!(passedSpan[us][square] & enemy) && !(ahead & own)) {
                Score passed = {2 * rank * rank, 4 * rank * rank};
                if (rank >= 3) {
                    passed.end += (rank - 2) * (5 * distance(board.king(them), next) - 3 * distance(board.king(us), next));
                    if (!(all & bit(next))) passed += {rank * rank / 2, rank * rank};
                    if (!(ahead & (attacks[them] | all))) passed += {rank * rank / 2, 2 * rank * rank};
                }
                score += passed;
            }
        }
        return score;
    }

    Score shelter(Color us) const {
        const int king = board.king(us), middleFile = std::clamp(king % 8, 1, 6);
        int middle = 0;
        for (int file = middleFile - 1; file <= middleFile + 1; ++file) {
            const Bitboard ahead = (passedSpan[us][king] | bit(king)) & fileA << file;
            const Bitboard near = ahead & (kingAttacks[king] | kingZoneAhead(us, king));
            if (!(ahead & board.of(us, Pawn))) middle -= 22;
            else if (!(near & board.of(us, Pawn))) middle -= 10;
            if (!(fileA << file & board.of(!us, Pawn))) middle -= 10;
        }
        return {middle, 0};
    }

    static Bitboard kingZoneAhead(Color us, int king) {
        return us == White ? kingAttacks[king] << 8 : kingAttacks[king] >> 8;
    }

    Score threats(Color us) const {
        const Color them = !us;
        const Bitboard targets = board.colors[them] & ~board.pieces[Pawn] & ~board.pieces[King];
        const Bitboard heavy = targets & (board.pieces[Rook] | board.pieces[Queen]);
        Score score = pawnThreat * std::popcount(pawnControl[us] & targets)
                    + minorThreat * std::popcount(minorAttacks[us] & heavy)
                    + hangingPiece * std::popcount(attacks[us] & ~attacks[them] & board.colors[them] & ~board.pieces[King]);
        if (attackers[us] >= 2) {
            int force = std::min(danger[us] * danger[us] / 12, 500);
            if (!board.of(us, Queen)) force /= 3;
            score += {force, force / 8};
        }
        return score;
    }

    int weight(Color color) const {
        int total = 0;
        for (Piece piece : {Knight, Bishop, Rook, Queen}) total += material[piece].end * std::popcount(board.of(color, piece));
        return total;
    }

    int run() {
        Score score = pieces(White) - pieces(Black);
        score += pawns(White) - pawns(Black);
        score += shelter(White) - shelter(Black);
        score += threats(White) - threats(Black);
        score += board.turn == White ? tempo : Score{} - tempo;

        const Color strong = score.end > 0 ? White : Black, weak = !strong;
        const int strongWeight = weight(strong), weakWeight = weight(weak);
        if (!board.pieces[Pawn] && strongWeight <= material[Bishop].end && weakWeight <= material[Bishop].end) return 0;

        if (!board.of(strong, Pawn) && strongWeight - weakWeight <= material[Bishop].end) score.end /= 5;
        else if (board.colors[weak] == board.of(weak, King) && strongWeight > material[Bishop].end) {
            const int king = board.king(weak), other = board.king(strong);
            const int file = std::min(king % 8, 7 - king % 8), rank = std::min(king / 8, 7 - king / 8);
            const int drive = 400 + 15 * (6 - file - rank) + 8 * (7 - distance(king, other));
            score.end += strong == White ? drive : -drive;
        }
        else if (std::popcount(board.of(White, Bishop)) == 1 && std::popcount(board.of(Black, Bishop)) == 1
                 && std::popcount(board.pieces[Bishop] & darkSquares) == 1
                 && strongWeight == material[Bishop].end && weakWeight == material[Bishop].end) score.end = score.end * 3 / 5;

        const int middle = std::min(phase, fullPhase);
        int total = (score.middle * middle + score.end * (fullPhase - middle)) / fullPhase;
        total -= total * std::clamp(board.halfmoves - 20, 0, 80) / 120;
        return board.turn == White ? total : -total;
    }
};

int evaluate(const Board& board) { return Evaluation(board).run(); }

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
        limits.hard = std::min(limits.soft * 3, time * 3 / 5);
    }
    return limits;
}

void init() {
    initBoard();
    initEvaluation();
}

#ifdef __EMSCRIPTEN__

extern "C" const char* think(const char* position, int milliseconds, int lineCount) {
    static const bool ready = (init(), true);
    static Search search;
    static std::string answer;
    Game game;
    std::istringstream input(position);
    if (ready) game.set(input);
    search.stopped = false;
    Limits limits;
    limits.hard = milliseconds;
    limits.soft = milliseconds / 2;
    search.think(game.board, game.keys, limits, lineCount);
    answer = std::to_string(search.depthReached) + '\n';
    for (const Line& line : search.lines) answer += line.text() + '\n';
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
        if (command == "uci") std::cout << "id name Birbal 01.01\nid author Himaghna\nuciok" << std::endl;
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
