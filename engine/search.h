#pragma once

#include "board.h"

#include <atomic>
#include <chrono>
#include <cmath>
#include <cstring>
#include <iostream>

int evaluate(const Board& board);

constexpr int infinity = 32000;
constexpr int mate = 31000;
constexpr int maxPly = 128;
constexpr int mateRange = mate - maxPly;
constexpr int exchangeValue[] = {100, 320, 330, 500, 950, 20000, 0};

inline int leastExchange(const Board& board, int square, Color side, Bitboard occupied, int victim) {
    Bitboard attackers = board.attackers(square, side, occupied) & occupied;
    if (!attackers) return 0;
    int piece = Pawn;
    while (!(attackers & board.pieces[piece])) ++piece;
    occupied ^= bit(lowest(attackers & board.pieces[piece]));
    return std::max(0, victim - leastExchange(board, square, !side, occupied, exchangeValue[piece]));
}

inline int exchange(const Board& board, Move move) {
    Bitboard occupied = (board.occupied() ^ bit(move.from())) | bit(move.to());
    int gain = exchangeValue[board.captured(move)];
    int risk = exchangeValue[board.squares[move.from()]];
    if (move.kind() == EnPassant) occupied ^= bit(move.to() + (board.turn == White ? -8 : 8));
    if (move.kind() == Promotion) {
        risk = exchangeValue[move.promotion()];
        gain += risk - exchangeValue[Pawn];
    }
    return gain - leastExchange(board, move.to(), !board.turn, occupied, risk);
}

struct Limits {
    int depth = maxPly - 1;
    std::int64_t soft = INT64_MAX;
    std::int64_t hard = INT64_MAX;
    std::uint64_t nodes = UINT64_MAX;
};

class Search {
public:
    std::atomic<bool> stopped = false;

    Search() : table(tableSize) {
        for (int depth = 1; depth < 64; ++depth)
            for (int index = 1; index < 64; ++index)
                reductions[depth][index] = int(0.5 + std::log(depth) * std::log(index) / 2.2);
        reset();
    }

    void reset() {
        std::fill(table.begin(), table.end(), Entry{});
        std::memset(history, 0, sizeof history);
        std::memset(replies, 0, sizeof replies);
    }

    Move think(const Board& board, const std::vector<std::uint64_t>& gameKeys, const Limits& chosen, bool verbose) {
        start = std::chrono::steady_clock::now();
        limits = chosen;
        keys = gameKeys;
        nodes = 0;
        for (auto& pair : killers) pair[0] = pair[1] = noMove;

        MoveList moves = board.moves();
        if (!moves.size) return noMove;
        best = moves.moves[0];

        int score = 0, stable = 0;
        for (int depth = 1; depth <= limits.depth; ++depth) {
            Move previous = best;
            int last = score;
            rootDepth = depth;
            score = searchAround(board, depth, score);
            if (stopped) break;
            if (verbose) report(depth, score);

            stable = best == previous ? stable + 1 : 0;
            double scale = std::max(0.6, 1.3 - 0.1 * stable) + std::clamp((last - score) / 100.0, 0.0, 0.7);
            if (elapsed() >= double(limits.soft) * scale) break;
            if (limits.soft != INT64_MAX && (moves.size == 1 || mate - std::abs(score) < depth)) break;
        }
        return best;
    }

private:
    enum Bound : std::uint8_t { None, Upper, Lower, Exact };

    struct Entry {
        std::uint64_t key = 0;
        Move move = noMove;
        std::int16_t score = 0;
        std::int8_t depth = 0;
        Bound bound = None;
    };

    static constexpr std::size_t tableSize = 1 << 21;
    static constexpr int historyLimit = 16384;

    std::vector<Entry> table;
    std::vector<std::uint64_t> keys;
    std::int16_t history[2][64][64];
    std::int16_t replies[6][64][6][64];
    Move killers[maxPly][2];
    Move path[maxPly];
    Piece moved[maxPly];
    int evals[maxPly];
    int reductions[64][64] = {};
    Limits limits;
    std::uint64_t nodes = 0;
    std::chrono::steady_clock::time_point start;
    Move best = noMove;
    int rootDepth = 0;

    std::int64_t elapsed() const {
        return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start).count();
    }

    void report(int depth, int score) const {
        std::int64_t time = elapsed();
        std::cout << "info depth " << depth << " score ";
        if (std::abs(score) >= mateRange) std::cout << "mate " << (score > 0 ? mate - score + 1 : -mate - score) / 2;
        else std::cout << "cp " << score;
        std::cout << " nodes " << nodes << " nps " << nodes * 1000 / std::uint64_t(time + 1)
                  << " time " << time << " pv " << best.text() << std::endl;
    }

    bool outOfTime() {
        ++nodes;
        if (nodes >= limits.nodes || (nodes % 2048 == 0 && elapsed() >= limits.hard)) stopped = true;
        return stopped;
    }

    bool isRepetition(const Board& board) const {
        int last = int(keys.size()) - 1;
        for (int i = last - 4; i >= 0 && i >= last - board.halfmoves; i -= 2)
            if (keys[i] == board.key) return true;
        return false;
    }

    static int toTable(int score, int ply) {
        return score >= mateRange ? score + ply : score <= -mateRange ? score - ply : score;
    }

    static int fromTable(int score, int ply) {
        return score >= mateRange ? score - ply : score <= -mateRange ? score + ply : score;
    }

    static bool cutsOff(Bound bound, int score, int alpha, int beta) {
        return bound == Exact || (bound == Lower && score >= beta) || (bound == Upper && score <= alpha);
    }

    void store(const Board& board, Move move, int score, int depth, Bound bound, int ply) {
        Entry& entry = table[board.key & (tableSize - 1)];
        if (entry.key == board.key && bound != Exact && depth < entry.depth - 3) return;
        if (move == noMove && entry.key == board.key) move = entry.move;
        entry = {board.key, move, std::int16_t(toTable(score, ply)), std::int8_t(depth), bound};
    }

    static void adjust(std::int16_t& value, int bonus) {
        value += std::int16_t(bonus - value * std::abs(bonus) / historyLimit);
    }

    std::int16_t* reply(const Board& board, Move move, int ply) {
        if (ply == 0 || path[ply - 1] == noMove) return nullptr;
        return &replies[moved[ply - 1]][path[ply - 1].to()][board.squares[move.from()]][move.to()];
    }

    int quietScore(const Board& board, Move move, int ply) {
        const std::int16_t* pair = reply(board, move, ply);
        return history[board.turn][move.from()][move.to()] + (pair ? *pair : 0);
    }

    void reward(const Board& board, Move move, int ply, int bonus) {
        adjust(history[board.turn][move.from()][move.to()], bonus);
        if (std::int16_t* pair = reply(board, move, ply)) adjust(*pair, bonus);
    }

    void scoreMoves(const Board& board, const MoveList& moves, int* scores, Move first, int ply) {
        for (int i = 0; i < moves.size; ++i) {
            Move move = moves.moves[i];
            if (move == first) scores[i] = 10'000'000;
            else if (!board.isQuiet(move)) {
                int victim = exchangeValue[board.captured(move)], attacker = exchangeValue[board.squares[move.from()]];
                bool good = (victim >= attacker && move.kind() != Promotion) || exchange(board, move) >= 0;
                scores[i] = (good ? 1'000'000 : -1'000'000) + victim * 10 - attacker / 10;
                if (move.kind() == Promotion) scores[i] += exchangeValue[move.promotion()] * 10;
            }
            else if (move == killers[ply][0]) scores[i] = 900'000;
            else if (move == killers[ply][1]) scores[i] = 800'000;
            else scores[i] = quietScore(board, move, ply);
        }
    }

    static Move pick(MoveList& moves, int* scores, int index) {
        int top = int(std::max_element(scores + index, scores + moves.size) - scores);
        std::swap(scores[index], scores[top]);
        std::swap(moves.moves[index], moves.moves[top]);
        return moves.moves[index];
    }

    int searchAround(const Board& board, int depth, int expected) {
        int width = depth < 5 ? infinity : 25;
        int alpha = std::max(expected - width, -infinity), beta = std::min(expected + width, infinity);
        while (true) {
            int score = search(board, alpha, beta, depth, 0);
            if (stopped || (score > alpha && score < beta)) return score;
            width *= 3;
            if (score <= alpha) alpha = std::max(score - width, -infinity);
            else beta = std::min(score + width, infinity);
        }
    }

    int descend(const Board& next, Move move, Piece piece, int alpha, int beta, int depth, int ply) {
        path[ply] = move;
        moved[ply] = piece;
        keys.push_back(next.key);
        int score = -search(next, -beta, -alpha, depth, ply + 1);
        keys.pop_back();
        return score;
    }

    int search(const Board& board, int alpha, int beta, int depth, int ply) {
        const bool inCheck = board.inCheck();
        if (depth <= 0 && !inCheck) return quiesce(board, alpha, beta, ply);
        if (outOfTime()) return 0;
        depth = std::max(depth, 1);

        const bool wide = beta - alpha > 1;
        if (ply > 0) {
            if (isRepetition(board)) return 0;
            if (board.halfmoves >= 100) return inCheck && !board.moves().size ? ply - mate : 0;
            if (ply >= maxPly - 1) return inCheck ? 0 : evaluate(board);
            alpha = std::max(alpha, ply - mate);
            beta = std::min(beta, mate - ply - 1);
            if (alpha >= beta) return alpha;
        }

        const Entry entry = table[board.key & (tableSize - 1)];
        const bool known = entry.key == board.key && entry.bound != None;
        const Move first = known ? entry.move : noMove;
        if (known && !wide && entry.depth >= depth && board.halfmoves < 90) {
            int score = fromTable(entry.score, ply);
            if (cutsOff(entry.bound, score, alpha, beta)) return score;
        }

        const int eval = evals[ply] = inCheck ? -infinity : evaluate(board);
        const bool improving = !inCheck && ply >= 2 && eval > evals[ply - 2];

        if (!wide && !inCheck && std::abs(beta) < mateRange) {
            if (depth <= 7 && eval - 80 * (depth - improving) >= beta) return eval;
            if (depth <= 3 && eval + 220 * depth < alpha) {
                int score = quiesce(board, alpha, beta, ply);
                if (score <= alpha) return score;
            }
            if (ply > 0 && depth >= 3 && eval >= beta && path[ply - 1] != noMove && board.hasPieces(board.turn)) {
                Board next = board;
                next.playNull();
                int reduced = depth - 3 - depth / 3 - std::min((eval - beta) / 200, 3);
                int score = descend(next, noMove, Empty, beta - 1, beta, reduced, ply);
                if (stopped) return 0;
                if (score >= beta) return score >= mateRange ? beta : score;
            }
        }
        if (depth >= 4 && first == noMove) --depth;

        MoveList moves = board.moves();
        if (!moves.size) return inCheck ? ply - mate : 0;
        int scores[256];
        scoreMoves(board, moves, scores, first, ply);

        const int original = alpha;
        int top = -infinity;
        Move topMove = noMove;
        MoveList tried;

        for (int i = 0; i < moves.size; ++i) {
            const Move move = pick(moves, scores, i);
            const bool quiet = board.isQuiet(move);

            if (ply > 0 && top > -mateRange && !inCheck && board.hasPieces(board.turn)) {
                if (quiet && depth <= 7) {
                    if (tried.size >= (4 + depth * depth) / (improving ? 1 : 2)) continue;
                    if (eval + 100 + 90 * depth <= alpha) continue;
                }
                if (depth <= 6 && scores[i] < 800'000 && exchange(board, move) < (quiet ? -50 : -100) * depth) continue;
            }

            Board next = board;
            next.play(move);
            const Piece piece = board.squares[move.from()];
            const bool check = next.inCheck();
            const int full = depth - 1 + (check && ply < 2 * rootDepth && scores[i] > -500'000);

            int score = 0;
            bool searchFull = i == 0;
            if (i > 0) {
                int reduction = 0;
                if (depth >= 3 && i >= 2 + 2 * wide && (quiet || scores[i] < 0)) {
                    reduction = reductions[std::min(depth, 63)][std::min(i, 63)] + !improving - wide - check;
                    if (quiet) reduction -= std::clamp(quietScore(board, move, ply) / 8000, -2, 2);
                    reduction = std::clamp(reduction, 0, std::max(full - 1, 0));
                }
                score = descend(next, move, piece, alpha, alpha + 1, full - reduction, ply);
                if (score > alpha && reduction) score = descend(next, move, piece, alpha, alpha + 1, full, ply);
                searchFull = wide && score > alpha;
            }
            if (searchFull) score = descend(next, move, piece, alpha, beta, full, ply);
            if (stopped) return 0;

            if (score > top) {
                top = score;
                if (score > alpha) {
                    alpha = score;
                    topMove = move;
                    if (ply == 0) best = move;
                }
            }
            if (alpha >= beta) {
                if (quiet) {
                    int bonus = std::min(20 * depth * depth, 1800);
                    reward(board, move, ply, bonus);
                    for (Move other : tried) reward(board, other, ply, -bonus);
                    if (move != killers[ply][0]) {
                        killers[ply][1] = killers[ply][0];
                        killers[ply][0] = move;
                    }
                }
                break;
            }
            if (quiet) tried.add(move);
        }

        store(board, topMove, top, depth, top >= beta ? Lower : top > original ? Exact : Upper, ply);
        return top;
    }

    int quiesce(const Board& board, int alpha, int beta, int ply) {
        if (outOfTime()) return 0;
        const int eval = evaluate(board);
        if (ply >= maxPly - 1) return eval;

        const Entry entry = table[board.key & (tableSize - 1)];
        const bool known = entry.key == board.key && entry.bound != None;
        if (known) {
            int score = fromTable(entry.score, ply);
            if (beta - alpha == 1 && cutsOff(entry.bound, score, alpha, beta)) return score;
        }

        int top = eval;
        if (top >= beta) return top;
        const int original = alpha;
        alpha = std::max(alpha, top);

        MoveList moves = board.moves<true>();
        int scores[256];
        scoreMoves(board, moves, scores, known ? entry.move : noMove, ply);
        Move topMove = noMove;

        for (int i = 0; i < moves.size; ++i) {
            const Move move = pick(moves, scores, i);
            if (scores[i] < 0) break;
            if (move.kind() != Promotion && eval + exchangeValue[board.captured(move)] + 200 <= alpha) continue;

            Board next = board;
            next.play(move);
            int score = -quiesce(next, -beta, -alpha, ply + 1);
            if (stopped) return 0;
            if (score > top) {
                top = score;
                if (score > alpha) {
                    alpha = score;
                    topMove = move;
                }
            }
            if (alpha >= beta) break;
        }

        store(board, topMove, top, 0, top >= beta ? Lower : top > original ? Exact : Upper, ply);
        return top;
    }
};
