#pragma once

#include "brain.h"
#include "endgame.h"

#include <optional>
#include <thread>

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
