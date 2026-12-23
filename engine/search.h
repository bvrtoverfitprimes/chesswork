#pragma once

#include "board.h"

#include <atomic>
#include <chrono>
#include <cmath>
#include <cstring>
#include <iostream>

int evaluate(const Board& board);
Bitboard attackedBy(const Board& board, Color color);

constexpr int infinity = 32000;
constexpr int mate = 31000;
constexpr int maxPly = 128;
constexpr int mateRange = mate - maxPly;
constexpr int averageValue(Piece piece) { return (material[piece].middle() + material[piece].end()) / 2; }
constexpr int exchangeValue[] = {averageValue(Pawn), averageValue(Knight), averageValue(Bishop), averageValue(Rook),
                                 averageValue(Queen), 20000, 0};

constexpr int calmBase = 11, calmSlope = 21, tenseBase = 13, tenseSlope = 55, razorSlope = 476;
constexpr int nullBase = 2788, nullDepth = 525, nullEval = 8026, nullEvalCap = 3749;
constexpr int futileBase = 12, futileSlope = 36, lateBase = 2, lateScale = 987, quietLoss = 65, captureLoss = 93, lossHistory = 55;
constexpr int cutScale = 429, cutBase = 631, cutTense = 522, cutWide = 507, cutCheck = 1133;
constexpr int cutExpected = 1429, cutNoisyFirst = 550, cutHistory = 263, cutCapture = 1082;
constexpr int rewardScale = 31, rewardCap = 1082, blameScale = 37, blameCap = 2807;
constexpr int correctionRate = 23, correctionCap = 2399, correctionWeight = 258;
constexpr int aspiration = 22, captureMargin = 302, captureWeight = 12, probeMargin = 226;
constexpr int singularMargin = 51, doubleMargin = 12, swingDrop = 228, swingDepth = 3;

inline int leastExchange(const Board& board, int square, Color side, Bitboard occupied, int victim) {
    Bitboard attackers = board.attackers(square, side, occupied) & occupied;
    if (attackers) {
        const int king = board.king(side);
        for (Bitboard candidates = attackers & ~bit(king) & pieceAttacks(Queen, king, occupied); candidates;) {
            const int from = popLowest(candidates);
            if (line[king][from] & bit(square)) continue;
            const Bitboard behind = line[king][from] & occupied & ~bit(from);
            const bool straight = king % 8 == from % 8 || king / 8 == from / 8;
            const Bitboard sliders = board.colors[!side] & (board.pieces[Queen] | board.pieces[straight ? Rook : Bishop]);
            if (pieceAttacks(straight ? Rook : Bishop, king, occupied ^ bit(from)) & behind & sliders) attackers ^= bit(from);
        }
    }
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

struct Line {
    int score;
    std::vector<Move> moves;

    std::string text() const {
        std::string text = "cp " + std::to_string(score);
        if (std::abs(score) >= mateRange) {
            const int movesLeft = (mate - std::abs(score) + 1) / 2;
            text = (score > 0 ? "mate " : "mate -") + std::to_string(movesLeft);
        }
        text += " pv";
        for (Move move : moves) text += ' ' + move.text();
        return text;
    }
};

class Search {
public:
    std::atomic<bool> stopped = false;
    std::vector<Line> lines;
    int depthReached = 0;

    Search() : table(tableSize) {
        for (int depth = 1; depth < 64; ++depth)
            for (int index = 1; index < 64; ++index)
                reductions[depth][index] = int(1024 * std::log(depth) * std::log(index));
        reset();
    }

    void reset() {
        std::fill(table.begin(), table.end(), Bucket{});
        std::memset(history, 0, sizeof history);
        std::memset(replies, 0, sizeof replies);
        std::memset(plans, 0, sizeof plans);
        std::memset(captures, 0, sizeof captures);
        std::memset(corrections, 0, sizeof corrections);
    }

    Move think(const Board& board, const std::vector<std::uint64_t>& gameKeys, const Limits& chosen, int lineCount = 1) {
        start = std::chrono::steady_clock::now();
        limits = chosen;
        keys = gameKeys;
        nodes = 0;
        ++age;
        for (auto& pair : killers) pair[0] = pair[1] = noMove;

        MoveList moves = board.moves();
        if (!moves.size) return noMove;
        best = moves.moves[0];
        lines.clear();
        depthReached = 0;
        lineCount = std::min(lineCount, moves.size);

        int stable = 0;
        for (int depth = 1; depth <= limits.depth; ++depth) {
            Move previous = best;
            int last = lines.empty() ? 0 : lines[0].score;
            rootDepth = depth;
            if (!searchLines(board, depth, lineCount)) break;
            const int score = lines[0].score;
            if (lineCount == 1) report(depth);
            else best = lines[0].moves[0];

            stable = best == previous ? stable + 1 : 0;
            double scale = std::max(0.6, 1.3 - 0.1 * stable) + std::clamp((last - score) / 100.0, 0.0, 0.7);
            if (elapsed() >= double(limits.soft) * scale) break;
            if (limits.soft != INT64_MAX && (moves.size == 1 || mate - std::abs(score) < depth)) break;
        }
        return lineCount > 1 && !lines.empty() ? lines[0].moves[0] : best;
    }

private:
    enum Bound : std::uint8_t { None, Upper, Lower, Exact };

    struct Entry {
        std::uint64_t key = 0;
        Move move = noMove;
        std::int16_t score = 0;
        std::int8_t depth = 0;
        Bound bound = None;
        std::uint8_t age = 0;
    };

    struct Bucket { Entry deepest, latest; };

    static constexpr std::size_t tableSize = 1 << 20;
    static constexpr int historyLimit = 16384;
    static constexpr int openCapture = 5'000'000, soundCapture = 1'000'000, lossCapture = -1'000'000;
    static constexpr int correctionSize = 1 << 14;

    std::vector<Bucket> table;
    std::uint8_t age = 0;
    std::vector<std::uint64_t> keys;
    std::int16_t history[2][4][64][64];
    Bitboard danger[maxPly + 1] = {};
    int trimmed[maxPly + 1] = {};
    std::int16_t replies[6][64][6][64], plans[2][6][64][6][64];
    std::int16_t captures[2][6][64][6];
    std::int16_t corrections[2][3][correctionSize];
    Move skipped[maxPly] = {};
    Move killers[maxPly][2];
    Move path[maxPly];
    Move variation[maxPly][maxPly];
    int variationSize[maxPly] = {};
    std::vector<Move> excluded;
    Piece moved[maxPly];
    int evals[maxPly];
    int extensions[maxPly] = {};
    int reductions[64][64] = {};
    Limits limits;
    std::uint64_t nodes = 0;
    std::chrono::steady_clock::time_point start;
    Move best = noMove;
    int rootDepth = 0;

    std::int64_t elapsed() const {
        return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start).count();
    }

    void report(int depth) const {
        std::int64_t time = elapsed();
        std::cout << "info depth " << depth << " nodes " << nodes << " nps " << nodes * 1000 / std::uint64_t(time + 1)
                  << " time " << time << " score " << lines[0].text() << std::endl;
    }

    bool searchLines(const Board& board, int depth, int count) {
        std::vector<Line> found;
        excluded.clear();
        for (int i = 0; i < count; ++i) {
            int score = searchAround(board, depth, i < int(lines.size()) ? lines[i].score : 0);
            if (stopped) return false;
            found.push_back({score, {variation[0], variation[0] + variationSize[0]}});
            excluded.push_back(variation[0][0]);
        }
        std::stable_sort(found.begin(), found.end(), [](const Line& a, const Line& b) { return a.score > b.score; });
        lines = found;
        depthReached = depth;
        return true;
    }

    void extendVariation(Move move, int ply) {
        variation[ply][0] = move;
        std::copy_n(variation[ply + 1], variationSize[ply + 1], variation[ply] + 1);
        variationSize[ply] = variationSize[ply + 1] + 1;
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
        if (move == noMove) move = lookUp(board).move;
        Bucket& bucket = table[board.key & (tableSize - 1)];
        const bool replaceDeepest = bucket.deepest.age != age || depth >= bucket.deepest.depth;
        Entry& entry = replaceDeepest ? bucket.deepest : bucket.latest;
        entry = {board.key, move, std::int16_t(toTable(score, ply)), std::int8_t(depth), bound, age};
    }

    Entry lookUp(const Board& board) const {
        const Bucket& bucket = table[board.key & (tableSize - 1)];
        if (bucket.deepest.key == board.key) return bucket.deepest;
        return bucket.latest.key == board.key ? bucket.latest : Entry{};
    }

    static void adjust(std::int16_t& value, int bonus) {
        value += std::int16_t(bonus - value * std::abs(bonus) / historyLimit);
    }

    std::int16_t& habit(Color color, Move move, int ply) {
        const int state = 2 * bool(danger[ply] & bit(move.from())) + bool(danger[ply] & bit(move.to()));
        return history[color][state][move.from()][move.to()];
    }

    std::int16_t* reply(const Board& board, Move move, int ply) {
        if (ply == 0 || path[ply - 1] == noMove) return nullptr;
        return &replies[moved[ply - 1]][path[ply - 1].to()][board.squares[move.from()]][move.to()];
    }

    std::int16_t* plan(const Board& board, Move move, int ply) {
        if (ply < 2 || path[ply - 2] == noMove) return nullptr;
        return &plans[board.turn][moved[ply - 2]][path[ply - 2].to()][board.squares[move.from()]][move.to()];
    }

    std::int16_t& captureHistory(const Board& board, Move move) {
        return captures[board.turn][board.squares[move.from()]][move.to()][std::min<int>(board.captured(move), Queen)];
    }

    int quietScore(const Board& board, Move move, int ply) {
        const std::int16_t* pair = reply(board, move, ply);
        const std::int16_t* follow = plan(board, move, ply);
        return habit(board.turn, move, ply) + (pair ? *pair : 0) + (follow ? *follow : 0);
    }

    template <class Visit>
    void eachCorrection(const Board& board, Visit visit) {
        auto* side = corrections[board.turn];
        visit(side[0][board.pawnKey % correctionSize]);
        visit(side[1][board.sideKeys[White] % correctionSize]);
        visit(side[2][board.sideKeys[Black] % correctionSize]);
    }

    int corrected(const Board& board, int eval) {
        eval -= eval * std::clamp(board.halfmoves - 20, 0, 80) / 120;
        int sum = 0;
        eachCorrection(board, [&](std::int16_t value) { sum += value; });
        return std::clamp(eval + sum * correctionWeight / 65536, -mateRange + 1, mateRange - 1);
    }

    void learn(const Board& board, int error, int depth) {
        const int bonus = std::clamp(error * std::min(depth, 12) * correctionRate, -correctionCap, correctionCap);
        eachCorrection(board, [&](std::int16_t& value) { adjust(value, bonus); });
    }

    void reward(const Board& board, Move move, int ply, int bonus) {
        adjust(habit(board.turn, move, ply), bonus);
        if (std::int16_t* pair = reply(board, move, ply)) adjust(*pair, bonus);
        if (std::int16_t* follow = plan(board, move, ply)) adjust(*follow, bonus);
    }

    void scoreMoves(const Board& board, const MoveList& moves, int* scores, Move first, int ply) {
        for (int i = 0; i < moves.size; ++i) {
            Move move = moves.moves[i];
            if (move == first) scores[i] = 10'000'000;
            else if (!board.isQuiet(move)) {
                int victim = exchangeValue[board.captured(move)], attacker = exchangeValue[board.squares[move.from()]];
                const bool sound = victim >= attacker && move.kind() != Promotion;
                scores[i] = (sound ? soundCapture : openCapture) + victim * 10 - attacker / 10;
                scores[i] += captureHistory(board, move) * captureWeight / 1024;
                if (move.kind() == Promotion) scores[i] += exchangeValue[move.promotion()] * 10;
            }
            else if (move == killers[ply][0]) scores[i] = 900'000;
            else if (move == killers[ply][1]) scores[i] = 800'000;
            else scores[i] = quietScore(board, move, ply);
        }
    }

    static Move pick(const Board& board, MoveList& moves, int* scores, int index) {
        while (true) {
            int top = int(std::max_element(scores + index, scores + moves.size) - scores);
            if (scores[top] > openCapture - 500'000 && scores[top] < openCapture + 500'000) {
                scores[top] += (exchange(board, moves.moves[top]) >= 0 ? soundCapture : lossCapture) - openCapture;
                continue;
            }
            std::swap(scores[index], scores[top]);
            std::swap(moves.moves[index], moves.moves[top]);
            return moves.moves[index];
        }
    }

    int searchAround(const Board& board, int depth, int expected) {
        int width = depth < 5 ? infinity : aspiration;
        int alpha = std::max(expected - width, -infinity), beta = std::min(expected + width, infinity);
        while (true) {
            int score = search(board, alpha, beta, depth, 0, false);
            if (stopped || (score > alpha && score < beta)) return score;
            width *= 3;
            if (score <= alpha) alpha = std::max(score - width, -infinity);
            else beta = std::min(score + width, infinity);
        }
    }

    int descend(const Board& next, Move move, Piece piece, int alpha, int beta, int depth, int ply, bool cutNode) {
        path[ply] = move;
        moved[ply] = piece;
        keys.push_back(next.key);
        int score = -search(next, -beta, -alpha, depth, ply + 1, cutNode);
        keys.pop_back();
        return score;
    }

    int search(const Board& board, int alpha, int beta, int depth, int ply, bool cutNode) {
        variationSize[ply] = 0;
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

        const Move skip = ply > 0 ? skipped[ply] : noMove;
        const bool alone = skip == noMove;
        const Entry entry = lookUp(board);
        const bool known = entry.bound != None;
        const Move first = known ? entry.move : noMove;
        if (known && alone && !wide && entry.depth >= depth && board.halfmoves + depth < 100) {
            int score = fromTable(entry.score, ply);
            if (cutsOff(entry.bound, score, alpha, beta)) return score;
        }

        int eval = evals[ply] = inCheck ? -infinity : corrected(board, evaluate(board));
        if (alone) danger[ply] = attackedBy(board, !board.turn);
        const int still = eval;
        if (known && !inCheck) {
            int score = fromTable(entry.score, ply);
            if (std::abs(score) < mateRange && (entry.bound == Exact || (entry.bound == Lower) == (score > eval))) eval = score;
        }
        if (ply > 0 && alone && !inCheck && evals[ply - 1] != -infinity) {
            if (trimmed[ply] >= swingDepth && still + evals[ply - 1] < 0) ++depth;
            if (trimmed[ply] >= 2 && depth >= 2 && still + evals[ply - 1] > swingDrop) --depth;
        }
        const bool improving = !inCheck && ply >= 2 && still > evals[ply - 2];

        if (!wide && alone && !inCheck && std::abs(beta) < mateRange) {
            if (depth <= 7 && eval - (improving ? calmBase + calmSlope * depth : tenseBase + tenseSlope * depth) >= beta) return (eval + beta) / 2;
            if (depth <= 3 && eval + razorSlope * depth < alpha) {
                int score = quiesce(board, alpha, beta, ply);
                if (score <= alpha) return score;
            }
            if (ply > 0 && depth >= 3 && eval >= beta && path[ply - 1] != noMove && board.hasPieces(board.turn)) {
                Board next = board;
                next.playNull();
                extensions[ply + 1] = extensions[ply];
                int reduced = depth - (nullBase + nullDepth * depth + std::min((eval - beta) * nullEval / 1000, nullEvalCap)) / 1024;
                int score = descend(next, noMove, Empty, beta - 1, beta, reduced, ply, !cutNode);
                if (stopped) return 0;
                if (score >= beta) return score >= mateRange ? beta : score;
            }
            const int target = beta + probeMargin - 40 * improving;
            if (depth >= 5 && target < mateRange && !(known && entry.depth >= depth - 3 && fromTable(entry.score, ply) < target)) {
                MoveList noisy = board.moves<true>();
                int order[256];
                scoreMoves(board, noisy, order, first, ply);
                for (int i = 0; i < noisy.size; ++i) {
                    const Move move = pick(board, noisy, order, i);
                    if (order[i] < 0) break;
                    if (board.isQuiet(move) || exchange(board, move) < target - still) continue;
                    Board next = board;
                    next.play(move);
                    extensions[ply + 1] = extensions[ply];
                    path[ply] = move;
                    moved[ply] = board.squares[move.from()];
                    keys.push_back(next.key);
                    int score = next.inCheck() ? target : -quiesce(next, -target, 1 - target, ply + 1);
                    keys.pop_back();
                    if (score >= target)
                        score = descend(next, move, board.squares[move.from()], target - 1, target, depth - 4, ply, !cutNode);
                    if (stopped) return 0;
                    if (score >= target) {
                        store(board, move, score, depth - 3, Lower, ply);
                        return score;
                    }
                }
            }
        }
        if (depth >= 4 && alone && first == noMove) --depth;

        MoveList moves = board.moves();
        if (!moves.size) return inCheck ? ply - mate : 0;
        if (ply == 0) {
            auto skip = [&](Move move) { return std::find(excluded.begin(), excluded.end(), move) != excluded.end(); };
            moves.size = int(std::remove_if(moves.moves, moves.moves + moves.size, skip) - moves.moves);
        }
        int scores[256];
        Move* found = std::find(moves.moves, moves.moves + moves.size, first);
        const bool ready = found != moves.moves + moves.size;
        if (ready) {
            std::swap(moves.moves[0], *found);
            scores[0] = 10'000'000;
        }
        else scoreMoves(board, moves, scores, noMove, ply);

        const int original = alpha;
        int top = -infinity;
        Move topMove = noMove;
        MoveList tried, taken;

        int firstBoost = 0;
        if (ply > 0 && alone && depth >= 7 && first != noMove && entry.bound != Upper && entry.depth >= depth - 3
            && std::abs(fromTable(entry.score, ply)) < mateRange && extensions[ply] <= rootDepth) {
            const int bar = fromTable(entry.score, ply) - singularMargin * depth / 16;
            skipped[ply] = first;
            const int rest = search(board, bar - 1, bar, (depth - 1) / 2, ply, cutNode);
            skipped[ply] = noMove;
            if (stopped) return 0;
            if (rest < bar) firstBoost = 1 + (!wide && rest < bar - doubleMargin);
            else if (bar >= beta && !wide) return bar;
            else if (cutNode || fromTable(entry.score, ply) >= beta) firstBoost = -1;
        }

        for (int i = 0; i < moves.size; ++i) {
            if (i == 1 && ready) scoreMoves(board, moves, scores, first, ply);
            const Move move = i == 0 && ready ? first : pick(board, moves, scores, i);
            if (move == skip && !alone) continue;
            const bool quiet = board.isQuiet(move);

            const int usualCut = cutBase + reductions[std::min(depth, 63)][std::min(i, 63)] * cutScale / 1024;
            int near = depth;
            if (depth >= 3 && i >= 2) near = std::max(1, depth - (usualCut + (improving ? 0 : cutTense)) / 1024 + (scores[i] > 0));
            bool hopeless = false;
            if (ply > 0 && top > -mateRange && !inCheck && board.hasPieces(board.turn)) {
                if (quiet && near <= 7)
                    hopeless = tried.size >= lateBase + ((improving ? 2 : 1) * lateScale << depth) / 1024
                            || eval + futileBase + futileSlope * near <= alpha;
                const int allowed = quiet ? quietLoss * near + std::clamp(scores[i] * lossHistory / 16384, -60, 60) : captureLoss * depth;
                if (near <= 6 && scores[i] < 800'000 && exchange(board, move) < -allowed) continue;
            }

            Board next = board;
            next.play(move);
            const Piece piece = board.squares[move.from()];
            const bool check = next.inCheck();
            if (hopeless && !check) continue;
            const bool safeCheck = check && (quiet ? exchange(board, move) >= 0 : scores[i] > 0);
            int extend = safeCheck && extensions[ply] <= rootDepth / 2;
            if (firstBoost && move == first) extend = firstBoost < 0 ? extend - 1 : std::max(extend, firstBoost);
            extensions[ply + 1] = extensions[ply] + extend;
            const int full = depth - 1 + extend;

            int score = 0;
            bool searchFull = i == 0;
            if (i > 0) {
                int reduction = 0;
                if (depth >= 3 && i >= 2 + 2 * wide) {
                    int amount = usualCut;
                    if (!improving) amount += cutTense;
                    if (wide) amount -= cutWide;
                    if (check) amount -= cutCheck;
                    if (!quiet && scores[i] > 0) amount -= cutCapture + captureHistory(board, move) / 8;
                    if (cutNode) amount += cutExpected;
                    if (quiet && first != noMove && !board.isQuiet(first)) amount += cutNoisyFirst;
                    if (quiet) amount -= std::clamp(quietScore(board, move, ply) * cutHistory / 1024, -2560, 2560);
                    reduction = amount / 1024;
                    reduction = std::clamp(reduction, 0, std::max(full - 1, 0));
                }
                trimmed[ply + 1] = reduction;
                score = descend(next, move, piece, alpha, alpha + 1, full - reduction, ply, reduction || !cutNode);
                trimmed[ply + 1] = 0;
                if (score > alpha && reduction) score = descend(next, move, piece, alpha, alpha + 1, full, ply, !cutNode);
                searchFull = wide && score > alpha;
            }
            if (searchFull) score = descend(next, move, piece, alpha, beta, full, ply, !wide && !cutNode);
            if (stopped) return 0;

            if (score > top) {
                top = score;
                if (score > alpha) {
                    alpha = score;
                    topMove = move;
                    if (wide) extendVariation(move, ply);
                    if (ply == 0 && excluded.empty()) best = move;
                }
            }
            if (alpha >= beta) {
                const int praise = std::min(rewardScale * depth * depth, rewardCap);
                const int blame = std::min(blameScale * depth * depth, blameCap);
                if (quiet) {
                    reward(board, move, ply, praise);
                    for (Move other : tried) reward(board, other, ply, -blame);
                    if (move != killers[ply][0]) {
                        killers[ply][1] = killers[ply][0];
                        killers[ply][0] = move;
                    }
                }
                else adjust(captureHistory(board, move), praise);
                for (Move other : taken) adjust(captureHistory(board, other), -blame);
                break;
            }
            (quiet ? tried : taken).add(move);
        }
        if (!alone) return top == -infinity ? alpha : top;

        if (!inCheck && (topMove == noMove || board.isQuiet(topMove)) && std::abs(top) < mateRange
            && !(top >= beta && top <= still) && !(top <= original && top >= still)) learn(board, top - still, depth);

        if (ply > 0 || excluded.empty())
            store(board, topMove, top, depth, top >= beta ? Lower : top > original ? Exact : Upper, ply);
        return top;
    }

    int quiesce(const Board& board, int alpha, int beta, int ply) {
        variationSize[ply] = 0;
        if (outOfTime()) return 0;
        const bool inCheck = board.inCheck();
        if (ply >= maxPly - 1) return inCheck ? 0 : evaluate(board);

        const Entry entry = lookUp(board);
        const bool known = entry.bound != None;
        if (known) {
            int score = fromTable(entry.score, ply);
            if (beta - alpha == 1 && cutsOff(entry.bound, score, alpha, beta)) return score;
        }

        const int eval = inCheck ? -infinity : corrected(board, evaluate(board));
        int top = eval;
        if (top >= beta) return std::abs(beta) < mateRange ? (top + beta) / 2 : top;
        const int original = alpha;
        alpha = std::max(alpha, top);

        MoveList moves = inCheck ? board.moves() : board.moves<true>();
        if (inCheck && !moves.size) return ply - mate;
        int scores[256];
        scoreMoves(board, moves, scores, known ? entry.move : noMove, ply);
        Move topMove = noMove;

        for (int i = 0; i < moves.size; ++i) {
            const Move move = pick(board, moves, scores, i);
            if (inCheck ? top > -mateRange && board.isQuiet(move) : scores[i] < 0) break;
            if (!inCheck && move.kind() != Promotion && eval + exchangeValue[board.captured(move)] + captureMargin <= alpha) continue;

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
