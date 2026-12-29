#pragma once

#include "board.h"

#include <atomic>
#include <chrono>
#include <cmath>
#include <cstring>
#include <iostream>
#include <mutex>
#include <new>

int evaluate(const Board& board, int ply = 0);
int unsure(const Board& board, int side);
bool settled(const Board& board, int score);
Bitboard attackedBy(const Board& board, Color color);

constexpr int infinity = 32000;
constexpr int mate = 31000;
constexpr int maxPly = 128;
constexpr int mateRange = mate - maxPly;
constexpr int averageValue(Piece piece) { return (material[piece].middle() + material[piece].end()) / 2; }
constexpr int exchangeValue[] = {averageValue(Pawn), averageValue(Knight), averageValue(Bishop), averageValue(Rook),
                                 averageValue(Queen), 20000, 0};

constexpr int calmBase = 11, calmSlope = 26, tenseBase = 13, tenseSlope = 63, razorSlope = 476;
constexpr int futileBase = 12, futileSlope = 34, lateBase = 2, lateScale = 825, lateGrowth = 1912, quietLoss = 66, captureLoss = 93, lossHistory = 55;
constexpr int cutScale = 462, cutBase = 857, cutTense = 434, cutWide = 507, cutCheck = 1133;
constexpr int cutExpected = 1423, cutNoisyFirst = 550, cutHistory = 196, cutCapture = 1082, cutLonely = 1024;
constexpr int rewardScale = 31, rewardCap = 1301, blameScale = 37, blameCap = 2705;
constexpr int correctionPace = 24, correctionReach = 150, correctionShare = 45;
constexpr int aspiration = 22, captureMargin = 302, captureWeight = 12;
constexpr int singularMargin = 16, nearCut = 60;

inline bool regains(const Board& board, int square, Color side, Bitboard occupied, int victim, int limit) {
    if (limit < 0 || victim <= limit) return limit < 0;
    Bitboard attackers = board.attackers(square, side, occupied) & occupied;
    if (attackers) {
        const int king = board.king(side);
        for (Bitboard snipers = board.rays(king, !side) & occupied; snipers;) {
            const int sniper = popLowest(snipers);
            const Bitboard shield = between[king][sniper] & occupied;
            if (std::popcount(shield) == 1 && !(line[king][sniper] & bit(square))) attackers &= ~shield;
        }
    }
    if (!attackers) return false;
    int piece = Pawn;
    while (!(attackers & board.pieces[piece])) ++piece;
    occupied ^= bit(lowest(attackers & board.pieces[piece]));
    return !regains(board, square, !side, occupied, exchangeValue[piece], victim - limit - 1);
}

inline bool earns(const Board& board, Move move, int target) {
    Bitboard occupied = (board.occupied() ^ bit(move.from())) | bit(move.to());
    int gain = exchangeValue[board.captured(move)];
    int risk = exchangeValue[board.squares[move.from()]];
    if (move.kind() == EnPassant) occupied ^= bit(move.to() + (board.turn == White ? -8 : 8));
    if (move.kind() == Promotion) {
        risk = exchangeValue[move.promotion()];
        gain += risk - exchangeValue[Pawn];
    }
    return !regains(board, move.to(), !board.turn, occupied, risk, gain - target);
}

constexpr int tableMegabytes = 32;

inline void say(const std::string& text) {
    static std::mutex turn;
    const std::lock_guard<std::mutex> lock(turn);
    std::cout << text << std::endl;
}

struct Limits {
    int depth = maxPly - 1;
    std::int64_t soft = INT64_MAX;
    std::int64_t hard = INT64_MAX;
    std::uint64_t nodes = UINT64_MAX;

    bool endless() const { return depth == maxPly - 1 && std::min(soft, hard) == INT64_MAX && nodes == UINT64_MAX; }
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

struct CachedScore {
    std::uint64_t key = 0;
    int score = 0;
    std::int16_t misses[2] = {};
    Bitboard attacks[2] = {};
};

enum Bound : std::uint8_t { None, Upper, Lower, Exact };

struct Entry {
    std::uint64_t key = 0;
    Move move = noMove;
    std::int16_t score = 0;
    std::int8_t depth = 0;
    Bound bound = None;
    std::uint8_t age = 0;
};

struct alignas(64) Bucket { Entry entries[4]; };

struct alignas(4096) Page {
    static constexpr int scoreLines = 8, buckets = 64 - scoreLines, scores = 2 * scoreLines;

    Bucket list[buckets];
    CachedScore known[scores];

    Bucket& bucketOf(std::uint64_t key) { return list[(key >> 48) * buckets >> 16]; }
    const Bucket& bucketOf(std::uint64_t key) const { return list[(key >> 48) * buckets >> 16]; }
    CachedScore& scoreOf(std::uint64_t key) { return known[(key >> 32 & 0xffff) * scores >> 16]; }
};

static_assert(sizeof(Page) == 4096);

extern Page* pages;
extern std::size_t pageMask;

class Search {
public:
    std::atomic<bool> stopped = false;
    std::vector<Line> lines;
    int depthReached = 0;

    Search() {
        resize(tableMegabytes);
        for (int depth = 0; depth < 64; ++depth) {
            const double limit = lateScale * std::pow(lateGrowth / 1024.0, depth) / 1024;
            for (int calm : {0, 1}) lateLimit[calm][depth] = int(std::min(256.0, lateBase + (1 + calm) * limit));
        }
        for (int depth = 1; depth < 64; ++depth)
            for (int index = 1; index < 64; ++index)
                reductions[depth][index] = int(1024 * std::log(depth) * std::log(index));
        reset();
    }

    void resize(int megabytes) {
        std::vector<Page>().swap(table);
        for (std::size_t size = std::bit_floor((std::size_t(megabytes) << 20) / sizeof(Page)); table.empty(); size /= 2) {
            try { table.resize(size); }
            catch (const std::bad_alloc&) {}
        }
        pages = table.data();
        pageMask = table.size() - 1;
    }

    void reset() {
        std::fill(table.begin(), table.end(), Page{});
        std::memset(history, 0, sizeof history);
        std::memset(replies, 0, sizeof replies);
        std::fill_n(answers[0][0], 2 * 6 * 64, noMove);
        std::memset(plans, 0, sizeof plans);
        std::memset(captures, 0, sizeof captures);
        std::memset(corrections, 0, sizeof corrections);
    }

    Move think(const Board& board, const std::vector<std::uint64_t>& gameKeys, const Limits& chosen, int lineCount = 1) {
        start = std::chrono::steady_clock::now();
        limits = chosen;
        keys = gameKeys;
        rootIndex = int(keys.size()) - 1;
        checked[0] = board.inCheck();
        nodes = 0;
        ++age;
        for (auto& pair : killers) pair[0] = pair[1] = noMove;

        lines.clear();
        depthReached = 0;
        MoveList moves = board.moves();
        if (!moves.size) return noMove;
        best = moves.moves[0];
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

    std::uint64_t searched() const { return nodes; }

private:

    static constexpr int historyLimit = 16384;
    static constexpr int openCapture = 5'000'000, soundCapture = 1'000'000, lossCapture = -1'000'000;
    static constexpr int correctionBits = 14, correctionSize = 1 << correctionBits, correctionScale = 64;

    std::vector<Page> table;
    std::uint8_t age = 0;
    std::vector<std::uint64_t> keys;
    std::int16_t history[2][4][64][64];
    Bitboard danger[maxPly + 1] = {};
    std::int16_t replies[2][6][64][6][64], plans[2][2][6][64][6][64];
    int trust[maxPly] = {};
    std::int16_t captures[2][6][64][6];
    std::int16_t corrections[2][3][correctionSize];
    Move skipped[maxPly] = {};
    Move killers[maxPly][2];
    Move path[maxPly];
    Move answers[2][6][64] = {};
    Move variation[maxPly][maxPly];
    int variationSize[maxPly] = {};
    std::vector<Move> excluded;
    Piece moved[maxPly];
    bool calm[maxPly];
    int evals[maxPly], plain[maxPly], tension[maxPly];
    int highRisk[maxPly], lowRisk[maxPly];
    int extensions[maxPly] = {};
    bool checked[maxPly + 1] = {};
    int reductions[64][64] = {}, lateLimit[2][64] = {};
    Limits limits;
    std::uint64_t nodes = 0;
    std::chrono::steady_clock::time_point start;
    Move best = noMove;
    int rootDepth = 0, rootIndex = 0;

    std::int64_t elapsed() const {
        return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start).count();
    }

    void report(int depth) const {
        std::int64_t time = elapsed();
        say("info depth " + std::to_string(depth) + " nodes " + std::to_string(nodes) + " nps "
            + std::to_string(nodes * 1000 / std::uint64_t(time + 1)) + " time " + std::to_string(time) + " score " + lines[0].text());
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
        const int last = int(keys.size()) - 1;
        int seen = 0;
        for (int i = last - 4; i >= 0 && i >= last - board.halfmoves; i -= 2)
            if (keys[i] == board.key && (i >= rootIndex || ++seen == 2)) return true;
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

    static int recall(const Entry& entry, int eval, int ply) {
        const int score = fromTable(entry.score, ply);
        const bool better = entry.bound == Exact || (entry.bound == Lower && score > eval) || (entry.bound == Upper && score < eval);
        return better && std::abs(score) < mateRange ? score : eval;
    }

    void store(const Board& board, Move move, int score, int depth, Bound bound, int ply) {
        Bucket& bucket = table[board.key & (table.size() - 1)].bucketOf(board.key);
        auto worth = [&](const Entry& entry) { return entry.bound == None ? -1000 : entry.depth - 6 * std::uint8_t(age - entry.age); };
        Entry* target = bucket.entries;
        for (Entry& entry : bucket.entries) {
            if (entry.key == board.key && entry.bound != None) {
                if (move == noMove) move = entry.move;
                const int past = fromTable(entry.score, ply);
                const bool above = bound == Upper || (entry.bound != Upper && past >= score), below = bound == Lower || (entry.bound != Lower && past <= score);
                if (entry.depth > depth && above && below) {
                    entry.age = age;
                    return;
                }
                target = &entry;
                break;
            }
            if (worth(entry) < worth(*target)) target = &entry;
        }
        *target = {board.key, move, std::int16_t(toTable(score, ply)), std::int8_t(depth), bound, age};
    }

    void fetch(std::uint64_t key) const {
        Page& page = pages[key & pageMask];
        __builtin_prefetch(&page.bucketOf(key));
        __builtin_prefetch(&page.scoreOf(key));
    }

    Entry lookUp(const Board& board) const {
        for (const Entry& entry : table[board.key & (table.size() - 1)].bucketOf(board.key).entries)
            if (entry.key == board.key) return entry;
        return {};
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
        return &replies[calm[ply - 1]][moved[ply - 1]][path[ply - 1].to()][board.squares[move.from()]][move.to()];
    }

    std::int16_t* plan(const Board& board, Move move, int ply) {
        if (ply < 2 || path[ply - 2] == noMove) return nullptr;
        return &plans[calm[ply - 2]][board.turn][moved[ply - 2]][path[ply - 2].to()][board.squares[move.from()]][move.to()];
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
    void eachCorrection(const Board& board, int ply, Visit visit) {
        auto* side = corrections[board.turn];
        visit(side[0][board.pawnKey % correctionSize]);
        visit(side[1][tension[ply]]);
        if (ply > 0 && path[ply - 1] != noMove) visit(side[2][moved[ply - 1] * 64 + path[ply - 1].to()]);
    }

    template <bool Learning = true>
    int judge(const Board& board, int ply) {
        int eval = evaluate(board, ply);
        const Bitboard contested = (board.colors[White] & attackedBy(board, Black)) | (board.colors[Black] & attackedBy(board, White));
        tension[ply] = int((contested & ~board.pieces[Pawn]) * 0x9E3779B97F4A7C15ULL >> (64 - correctionBits));
        const bool sure = settled(board, eval);
        if (!sure) eval -= eval * std::clamp(board.halfmoves - 20, 0, 80) / 120;
        if constexpr (Learning) {
            plain[ply] = eval;
            auto risk = [&](int side) { return std::clamp(4 + 60 * unsure(board, side) / 64, 24, 220); };
            highRisk[ply] = risk(0);
            lowRisk[ply] = risk(1);
        }
        int sum = 0;
        if (!sure) eachCorrection(board, ply, [&](std::int16_t value) { sum += value; });
        return std::clamp(eval + sum * correctionShare / (100 * correctionScale), -mateRange + 1, mateRange - 1);
    }

    void learn(const Board& board, int truth, int depth, int ply) {
        const int error = truth - plain[ply];
        const int aim = correctionScale * correctionReach * error / (correctionReach + std::abs(error));
        const int pace = correctionPace * std::min(depth, 16);
        eachCorrection(board, ply, [&](std::int16_t& value) { value += std::int16_t((aim - value) * pace / 1024); });
    }

    static int praise(int depth) { return std::min(rewardScale * depth * depth, rewardCap); }
    static int blame(int depth) { return -std::min(blameScale * depth * depth, blameCap); }

    void credit(Color mover, int ply, int bonus) {
        const Move move = path[ply];
        const Piece piece = moved[ply];
        adjust(habit(mover, move, ply), bonus);
        if (ply >= 1 && path[ply - 1] != noMove) adjust(replies[calm[ply - 1]][moved[ply - 1]][path[ply - 1].to()][piece][move.to()], bonus);
        if (ply >= 2 && path[ply - 2] != noMove) adjust(plans[calm[ply - 2]][mover][moved[ply - 2]][path[ply - 2].to()][piece][move.to()], bonus);
    }

    void reward(const Board& board, Move move, int ply, int bonus) {
        adjust(habit(board.turn, move, ply), bonus);
        if (std::int16_t* pair = reply(board, move, ply)) adjust(*pair, bonus);
        if (std::int16_t* follow = plan(board, move, ply)) adjust(*follow, bonus);
    }

    void scoreMoves(const Board& board, const MoveList& moves, int* scores, Move first, int ply) {
        const Bitboard unsafe = danger[ply];
        const auto& own = history[board.turn];
        const Move killer = killers[ply][0], second = killers[ply][1];
        const int count = moves.size;
        const auto* pairs = ply > 0 && path[ply - 1] != noMove ? replies[calm[ply - 1]][moved[ply - 1]][path[ply - 1].to()] : nullptr;
        const auto* follows = ply > 1 && path[ply - 2] != noMove ? plans[calm[ply - 2]][board.turn][moved[ply - 2]][path[ply - 2].to()] : nullptr;
        const Move answer = pairs ? answers[board.turn][moved[ply - 1]][path[ply - 1].to()] : noMove;
        for (int i = 0; i < count; ++i) {
            const Move move = moves.moves[i];
            if (move == first) scores[i] = 8'000'000;
            else if (!board.isQuiet(move)) {
                int victim = exchangeValue[board.captured(move)], attacker = exchangeValue[board.squares[move.from()]];
                const bool sound = victim >= attacker && move.kind() != Promotion;
                scores[i] = (sound ? soundCapture : openCapture) + victim * 10 - attacker / 10;
                scores[i] += captureHistory(board, move) * captureWeight / 1024;
                if (move.kind() == Promotion) scores[i] += exchangeValue[move.promotion()] * 10;
            }
            else if (move == killer) scores[i] = 900'000;
            else if (move == second) scores[i] = 800'000;
            else if (move == answer) scores[i] = 700'000;
            else {
                const Piece piece = board.squares[move.from()];
                int score = own[2 * bool(unsafe & bit(move.from())) + bool(unsafe & bit(move.to()))][move.from()][move.to()];
                if (pairs) score += pairs[piece][move.to()];
                if (follows) score += follows[piece][move.to()];
                scores[i] = score;
            }
        }
    }

    static Move pick(const Board& board, MoveList& moves, int* scores, int index, int useless = -1) {
        while (true) {
            using Group [[gnu::vector_size(32), gnu::aligned(4)]] = int;
            const Group steps = {255, 254, 253, 252, 251, 250, 249, 248};
            Group most = steps - steps + INT32_MIN, place = steps - index;
            for (int i = index; i < moves.size; i += 8, place -= 8) {
                Group group = *reinterpret_cast<const Group*>(scores + i) * 256 + place;
                if (moves.size - i < 8) group = (place + moves.size > 255) ? group : most;
                most = most > group ? most : group;
            }
            int highest = INT32_MIN;
            for (int i = 0; i < 8; ++i) highest = std::max(highest, most[i]);
            const int top = 255 - (highest & 255);
            if (scores[top] > openCapture - 500'000 && scores[top] < openCapture + 500'000) {
                const Move move = moves.moves[top];
                const bool useful = move.kind() == Promotion || exchangeValue[board.captured(move)] > useless;
                scores[top] += (useful && earns(board, move, 0) ? soundCapture : lossCapture) - openCapture;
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
        const bool inCheck = checked[ply];
        if (ply > 0 && isRepetition(board)) return 0;
        if (ply > 0 && board.halfmoves >= 100) return inCheck && !board.moves().size ? ply - mate : 0;
        if (depth <= 0 && !inCheck) return quiesce(board, alpha, beta, ply, false);
        if (outOfTime()) return 0;
        depth = std::max(depth, 1);

        const bool wide = beta - alpha > 1;
        if (ply > 0) {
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
            if (cutsOff(entry.bound, score, alpha, beta)) {
                return score;
            }
        }

        if (known && alone && !wide && ply > 0 && entry.bound == Lower && depth >= 3 && entry.depth + 2 >= depth && std::abs(beta) < mateRange && board.halfmoves + depth < 100) {
            const int past = fromTable(entry.score, ply);
            if (past < mateRange && past >= beta + nearCut * (depth - entry.depth)) return (past + beta) / 2;
        }

        const int eval = inCheck ? -infinity : judge(board, ply);
        evals[ply] = !inCheck ? eval : ply >= 2 ? evals[ply - 2] : infinity;
        const int view = alone && !inCheck ? recall(entry, eval, ply) : eval;
        if (alone) danger[ply] = attackedBy(board, !board.turn);
        const bool improving = !inCheck && ply >= 2 && eval > evals[ply - 2];

        if (!wide && alone && !inCheck && std::abs(beta) < mateRange) {
            const int cushion = (improving ? calmBase + calmSlope * depth : tenseBase + tenseSlope * depth) * highRisk[ply] / 64;
            if (depth <= 7 && view - cushion >= beta) return view - cushion;
            if (depth <= 3 && view + razorSlope * depth < alpha) {
                int score = quiesce(board, alpha, beta, ply, false);
                if (score <= alpha) return score;
            }
            if (ply > 0 && depth >= 3 && view >= beta + 20 && path[ply - 1] != noMove && board.hasPieces(board.turn)) {
                Board next = board;
                next.playNull();
                checked[ply + 1] = false;
                calm[ply] = false;
                trust[ply] = 0;
                extensions[ply + 1] = extensions[ply];
                const int reduced = view - beta >= 200 && depth < 8 ? 0 : 1 + 2 * (depth / 8);
                int score = descend(next, noMove, Empty, beta - 1, beta, reduced, ply, !cutNode);
                if (stopped) return 0;
                if (score >= beta) return score >= mateRange ? beta : score;
            }
        }
        if (depth >= 4 && alone && first == noMove && (wide || cutNode)) --depth;

        bool postponed = ply > 0 && !inCheck && first != noMove && board.surelyLegal(first);
        MoveList moves;
        if (postponed) moves.add(first);
        else moves = board.moves(inCheck, danger[ply]);
        if (!moves.size) return inCheck ? ply - mate : 0;
        if (ply == 0) {
            auto skip = [&](Move move) { return std::find(excluded.begin(), excluded.end(), move) != excluded.end(); };
            moves.size = int(std::remove_if(moves.moves, moves.moves + moves.size, skip) - moves.moves);
        }
        int scores[256];
        Move* const last = moves.moves + moves.size;
        Move* const found = first == noMove ? last : std::find(moves.moves, last, first);
        const bool ready = found != last;
        if (ready) {
            std::swap(moves.moves[0], *found);
            scores[0] = 8'000'000;
        }
        else scoreMoves(board, moves, scores, noMove, ply);

        const int original = alpha;
        int top = -infinity;
        Move topMove = noMove;
        MoveList tried, taken;

        bool lonely = false, weary = false;
        if (ply > 0 && alone && ready && depth >= 7 && entry.bound != Upper && entry.depth >= depth - 3
            && std::abs(fromTable(entry.score, ply)) < mateRange && extensions[ply] <= rootDepth) {
            const int bar = fromTable(entry.score, ply) - singularMargin * depth / 16;
            skipped[ply] = first;
            lonely = search(board, bar - 1, bar, std::min<int>(depth, entry.depth) / 2, ply, cutNode) < bar;
            skipped[ply] = noMove;
            if (stopped) return 0;
            weary = !lonely && fromTable(entry.score, ply) >= beta;
        }

        const Board::Checks checks = board.checks();
        for (int i = 0; i < moves.size || postponed; ++i) {
            if (i == 1 && postponed) {
                postponed = false;
                moves = board.moves(false, danger[ply]);
                std::swap(moves.moves[0], *std::find(moves.moves, moves.moves + moves.size, first));
                if (moves.size == 1) break;
            }
            if (i == 1 && ready) scoreMoves(board, moves, scores, first, ply);
            const Move move = i == 0 && ready ? first : pick(board, moves, scores, i);
            if (move == skip && !alone) continue;
            fetch(board.roughKey(move));
            const bool quiet = board.isQuiet(move), check = board.givesCheck(move, checks);

            const int usualCut = cutBase + reductions[std::min(depth, 63)][std::min(i, 63)] * cutScale / 1024;
            int near = depth;
            if (depth >= 3 && i >= 2) near = std::max(1, depth - (usualCut + (improving ? 0 : cutTense)) / 1024 + (scores[i] > 0));
            bool hopeless = false;
            if (ply > 0 && top > -mateRange && !inCheck && board.hasPieces(board.turn)) {
                if (quiet && near <= 5)
                    hopeless = tried.size >= lateLimit[improving][std::min(depth, 63)]
                            || (near <= 4 && scores[i] < -3500 * near)
                            || eval + (futileBase + futileSlope * near) * lowRisk[ply] / 64 <= alpha;
                if (hopeless && !check) {
                    int kept = i + 1;
                    for (int j = i + 1; j < moves.size; ++j) {
                        if (board.isQuiet(moves.moves[j]) && !board.givesCheck(moves.moves[j], checks)) continue;
                        scores[kept] = scores[j];
                        moves.moves[kept++] = moves.moves[j];
                    }
                    moves.size = kept;
                    continue;
                }
                const int allowed = quiet ? quietLoss * near + std::clamp(scores[i] * lossHistory / 16384, -60, 60) : captureLoss * depth;
                if (near <= 7 && scores[i] < 800'000 && danger[ply] & (bit(move.from()) | bit(move.to())) && !earns(board, move, -allowed)) continue;
            }

            Board next = board;
            next.play(move);
            const Piece piece = board.squares[move.from()];
            __builtin_prefetch(&corrections[next.turn][0][next.pawnKey % correctionSize]);
            calm[ply] = quiet;
            trust[ply] = quiet && depth >= 3 ? quietScore(board, move, ply) : 0;
            checked[ply + 1] = check;
            const bool safeCheck = check && extensions[ply] <= rootDepth / 2 && earns(board, move, 0);
            const bool extend = safeCheck || (lonely && move == first);
            extensions[ply + 1] = extensions[ply] + extend;
            const int full = depth - 1 + extend - (weary && move == first && !extend);

            const bool promising = !quiet && !cutNode && scores[i] > 0 && !inCheck && earns(board, move, 1);
            int score = 0;
            bool searchFull = i == 0;
            if (i > 0) {
                int reduction = 0;
                if (depth >= 3 && i >= 2 + 2 * wide && !promising) {
                    int amount = usualCut;
                    if (!improving) amount += cutTense;
                    if (wide) amount -= cutWide;
                    if (check) amount -= cutCheck;
                    if (!quiet && scores[i] > 0) amount -= cutCapture + captureHistory(board, move) / 8;
                    if (lonely) amount -= cutLonely;
                    if (cutNode) amount += cutExpected;
                    if (quiet && first != noMove && !board.isQuiet(first)) amount += cutNoisyFirst;
                    if (quiet) amount -= std::clamp(trust[ply] * cutHistory / 1024, -2560, 2560);
                    reduction = amount / 1024;
                    reduction = std::clamp(reduction, 0, std::max(full - 1, 0));
                }
                score = descend(next, move, piece, alpha, alpha + 1, full - reduction, ply, reduction || !cutNode);
                if (score > alpha && reduction) {
                    score = descend(next, move, piece, alpha, alpha + 1, full, ply, !cutNode);
                    if (quiet && !stopped) credit(board.turn, ply, std::clamp((score - alpha) * full * 4, -1301, 1301));
                }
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
                if (quiet) {
                    reward(board, move, ply, praise(depth));
                    for (Move other : tried) reward(board, other, ply, blame(depth));
                    if (ply > 0 && path[ply - 1] != noMove) answers[board.turn][moved[ply - 1]][path[ply - 1].to()] = move;
                    if (move != killers[ply][0]) {
                        killers[ply][1] = killers[ply][0];
                        killers[ply][0] = move;
                    }
                }
                else adjust(captureHistory(board, move), praise(depth));
                for (Move other : taken) adjust(captureHistory(board, other), blame(depth));
                break;
            }
            (quiet ? tried : taken).add(move);
        }
        if (!alone) return top == -infinity ? alpha : top;

        const int truth = std::clamp(eval, top > original ? top : -infinity, top < beta ? top : infinity);
        auto winsMaterial = [&] { return topMove != noMove && earns(board, topMove, 1); };
        if (!inCheck && std::abs(top) < mateRange && !winsMaterial()) learn(board, truth, depth, ply);

        if (ply > 0 || excluded.empty())
            store(board, topMove, top, depth, top >= beta ? Lower : top > original ? Exact : Upper, ply);
        return top;
    }

    int quiesce(const Board& board, int alpha, int beta, int ply, bool inCheck) {
        variationSize[ply] = 0;
        if (outOfTime()) return 0;
        if (ply >= maxPly - 1) return inCheck ? 0 : evaluate(board);

        const Entry entry = lookUp(board);
        const bool known = entry.bound != None;
        if (known) {
            int score = fromTable(entry.score, ply);
            if (beta - alpha == 1 && cutsOff(entry.bound, score, alpha, beta)) return score;
        }

        const int eval = inCheck ? -infinity : judge<false>(board, ply);
        int top = inCheck ? eval : recall(entry, eval, ply);
        if (top >= beta) return top;
        const int original = alpha;
        alpha = std::max(alpha, top);

        danger[ply] = attackedBy(board, !board.turn);
        MoveList moves = inCheck ? board.moves(true) : board.moves<true>(false, danger[ply]);
        if (inCheck && !moves.size) return ply - mate;
        int scores[256];
        scoreMoves(board, moves, scores, known ? entry.move : noMove, ply);
        Move topMove = noMove;

        for (int i = 0; i < moves.size; ++i) {
            const Move move = pick(board, moves, scores, i, inCheck ? -1 : top - eval - captureMargin);
            if (!inCheck && scores[i] < 0) break;
            fetch(board.roughKey(move));
            const int hope = eval + exchangeValue[board.captured(move)] + captureMargin;
            if (!inCheck && move.kind() != Promotion && hope <= alpha) {
                top = std::max(top, hope);
                continue;
            }

            Board next = board;
            next.play(move);
            __builtin_prefetch(&corrections[next.turn][0][next.pawnKey % correctionSize]);
            path[ply] = move;
            calm[ply] = false;
            trust[ply] = 0;
            moved[ply] = board.squares[move.from()];
            int score = -quiesce(next, -beta, -alpha, ply + 1, next.inCheck());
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
