#pragma once

#include "brain.h"
#include "coda.h"

#include <optional>
#include <thread>

Page* pages;
std::size_t pageMask;

#ifdef TRAINING
void observe(const Board& board);
#endif

constexpr Bitboard fileA = 0x0101010101010101ULL;

Bitboard pawnControlOf(Color color, Bitboard pawns) {
    const Bitboard west = pawns & ~fileA;
    const Bitboard east = pawns & ~(fileA << 7);
    return color == White ? west << 7 | east << 9 : west >> 9 | east >> 7;
}

Bitboard reachOf(const Board& board, Color color) {
    Bitboard reach = pawnControlOf(color, board.of(color, Pawn));
    const Bitboard own = board.colors[color];
    const Bitboard all = board.occupied();

    Bitboard knights = own & board.pieces[Knight];
    while (knights) reach |= knightAttacks[popLowest(knights)];

    Bitboard diagonal = own & board.diagonalMovers();
    while (diagonal) reach |= bishopAttacks(popLowest(diagonal), all);

    Bitboard straight = own & board.straightMovers();
    while (straight) reach |= rookAttacks(popLowest(straight), all);

    return reach | kingAttacks[board.king(color)];
}

constexpr int codaMen = 7;
constexpr int exactMen = 5;

constexpr float codaScale = 0.32f;
constexpr float codaPull = 80;
constexpr float codaLead = 150;
constexpr float codaFloor = 0.2f;
constexpr float codaSure = 0.97f;

int stepsToQueen(const Board& board) {
    int steps = 4 * std::popcount(board.occupied() & ~board.pieces[Pawn] & ~board.pieces[King]);
    Bitboard pawns = board.pieces[Pawn];
    while (pawns) {
        const int square = popLowest(pawns);
        const bool white = board.colors[White] & bit(square);
        steps += 5 + (white ? 7 - rankOf(square) : rankOf(square));
    }
    return steps;
}

int codaScore(const Board& board, const Bitboard* reach) {
    const auto [win, draw, loss, pull, away] = coda.judge(board, reach);
    const float lead = win - loss;
    const float sure = std::abs(lead);
    const float fair = std::clamp(win + draw / 2, 0.004f, 0.996f);
    const float agreed = (pull > 0) == (lead > 0) ? std::max(sure, codaFloor) : codaFloor;
    const float tug = std::copysign(std::expm1(std::min(std::abs(pull), 3.8f)), pull);
    const float odds = 400 * std::log10(fair / (1 - fair));
    const int score = int(odds * codaScale + lead * codaLead + tug * codaPull * agreed);
    if (std::popcount(board.occupied()) > exactMen || sure <= codaSure) return score;

    const float trust = std::min((sure - codaSure) * 100, 1.0f);
    const float plies = std::expm1(std::clamp(away, 0.0f, 1.05f) * std::log(101.0f));
    const float progress = winning + 15 * (100 - plies) + 300 * (33 - stepsToQueen(board));
    return int(score * (1 - trust) + trust * lead * progress);
}

bool settled(const Board& board, int score) {
    return std::abs(score) >= winning && std::popcount(board.occupied()) <= exactMen;
}

int evaluate(const Board& board, int ply) {
    CachedScore& cached = pages[board.key & pageMask].scoreOf(board.key);
    if (cached.key == board.key) return cached.score;

#ifdef TRAINING
    observe(board);
#endif

    Bitboard reach[2] = {};
    const int men = std::popcount(board.occupied());
    if (men <= codaMen) {
        reach[White] = reachOf(board, White);
        reach[Black] = reachOf(board, Black);
    }

    int score = 0;
    if (men > codaMen) score = brain.score(board, ply);
    else if (men > 2) score = codaScore(board, reach);
    cached = {board.key, score};
    return score;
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
        if (word == "fen") {
            while (input >> word && word != "moves") fen += word + ' ';
        }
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
    std::int64_t left = 0;
    std::string word;
    while (input >> word) {
        if (word == "depth") input >> limits.depth;
        else if (word == "nodes") input >> limits.nodes;
        else if (word == "movetime" && input >> limits.fixed) {
            limits.fixed = std::max(limits.fixed - reserve, limits.fixed * 9 / 10);
        }
        else if (word == (turn == White ? "wtime" : "btime") && input >> left) {
            limits.time = std::max<std::int64_t>(left, 1);
        }
        else if (word == (turn == White ? "winc" : "binc")) input >> limits.increment;
        else if (word == "movestogo") input >> limits.movesToGo;
    }
    limits.depth = std::clamp(limits.depth, 1, maxPly - 1);
    limits.reserve = reserve;
    return limits;
}

void init() {
    coda.init();
    brain.init();
    initBoard();
}
