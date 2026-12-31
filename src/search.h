#pragma once

#include "picker.h"

#include <atomic>
#include <chrono>
#include <cmath>
#include <iostream>
#include <mutex>
#include <string>

constexpr int tableMegabytes = 32;

inline void say(const std::string& text) {
    static std::mutex turn;
    const std::lock_guard<std::mutex> lock(turn);
    std::cout << text << std::endl;
}

struct Line {
    int score;
    std::vector<Move> moves;

    std::string text() const {
        std::string text = "cp " + std::to_string(score / unit);
        if (decided(score)) {
            const int movesToMate = (mate - std::abs(score) + 1) / 2;
            text = (score > 0 ? "mate " : "mate -") + std::to_string(movesToMate);
        }
        text += " pv";
        for (Move move : moves) text += ' ' + move.text();
        return text;
    }
};

struct Limits {
    int depth = maxPly - 1;
    int movesToGo = 0;
    std::uint64_t nodes = UINT64_MAX;
    std::int64_t fixed = INT64_MAX;
    std::int64_t time = 0;
    std::int64_t increment = 0;
    std::int64_t reserve = 0;

    bool endless() const {
        return depth == maxPly - 1 && fixed == INT64_MAX && !time && nodes == UINT64_MAX;
    }
};

class Clock {
public:
    void begin(const Limits& limits) {
        start = std::chrono::steady_clock::now();
        timed = limits.time > 0;
        most = double(limits.fixed);
        steady = 0;
        if (!timed) return;

        const double left = std::max(double(limits.time - limits.reserve), 1.0);
        const int moves = limits.movesToGo ? std::clamp(limits.movesToGo, 1, usualMoves) : usualMoves;
        aim = std::max(1.0, std::min(left / moves + 0.8 * double(limits.increment), left / 2));
        most = std::max(aim, std::min(5 * aim, 0.6 * left));
    }

    std::int64_t elapsed() const {
        const auto passed = std::chrono::steady_clock::now() - start;
        return std::chrono::duration_cast<std::chrono::milliseconds>(passed).count();
    }

    bool spent() const { return double(elapsed()) >= most; }

    void expect(int score) { usual = score; }

    bool enough(bool changed, int score, double share, bool forced) {
        if (!timed) return false;

        const double drop = std::tanh(double(usual - score) / points(40));
        steady = changed ? 0 : steady + 1;
        usual = (2 * usual + score) / 3;
        const double calm = 0.7 + 0.8 * std::exp(-steady / 5.0);
        const double worry = 1 + 0.45 * drop;
        const double focus = std::clamp(1.75 - share, 0.75, 1.4);
        return double(elapsed()) > std::min(most, aim * calm * worry * focus * (forced ? 0.05 : 1.0));
    }

private:
    static constexpr int usualMoves = 24;

    std::chrono::steady_clock::time_point start;
    double aim = 0;
    double most = 0;
    int steady = 0;
    int usual = 0;
    bool timed = false;
};

class Search {
public:
    std::atomic<bool> stopped = false;
    std::vector<Line> lines;
    int depthReached = 0;

    Search() {
        for (int depth = 0; depth < 2 * maxPly; ++depth) {
            roots64[depth] = int(64 * std::sqrt(depth));
        }
        for (int count = 0; count < 256; ++count) {
            lateness[count] = shareBase * fading(count, shareHalf) / 1024;
        }
        table.resize(tableMegabytes);
        reset();
    }

    void resize(int megabytes) { table.resize(megabytes); }

    void reset() {
        table.clear();
        memory.clear();
    }

    std::uint64_t searched() const { return nodes; }

    Move think(const Board& board, const std::vector<std::uint64_t>& gameKeys, const Limits& chosen, int wanted = 1) {
        begin(board, gameKeys, chosen);
        if (roots.empty()) return noMove;
        lineCount = std::clamp(wanted, 1, int(roots.size()));
        Root answer = roots[0];
        while (rootDepth < limits.depth && !stopped && deepen(board, answer)) {}
        return answer.move;
    }

private:
    struct Root {
        Move move;
        int score = -infinity;
        int previous = -infinity;
        int drift = 0;
        std::uint64_t effort = 0;
        std::uint64_t proved = 0;
        bool rough = false;
        std::vector<Move> line = {move};
    };

    struct Node {
        const Board& board;
        Frame* const frame;
        const int ply;
        int alpha;
        const int beta;
        int depth;
        const bool wide;
        const bool expected;
        const bool inCheck;
        const bool whole;
        Memo memo = {};
        Move first = noMove;
        bool found = false;
        int plain = unknown;
        int eval = unknown;
        int mood = 0;
        int tide = 0;
    };

    struct Step {
        Move move;
        int place;
        int to;
        bool noisy;
        bool check;
        int record;
        int cut = 0;
    };

    static constexpr int behind = 4;

    Table table;
    Memory memory;
    Limits limits;
    Clock clock;
    std::vector<std::uint64_t> keys;
    std::vector<Root> roots;
    Frame frames[behind + maxPly + 2];
    Move variation[maxPly + 2][maxPly + 2];
    int variationSize[maxPly + 2] = {};
    int roots64[2 * maxPly] = {};
    int lateness[256] = {};
    std::uint64_t nodes = 0;
    int rootDepth = 0;
    int lineCount = 1;
    int shown = 0;

    Frame* frameAt(int ply) { return frames + behind + ply; }

    void begin(const Board& board, const std::vector<std::uint64_t>& gameKeys, const Limits& chosen) {
        limits = chosen;
        clock.begin(limits);
        keys = gameKeys;
        nodes = rootDepth = depthReached = shown = 0;
        table.grow();
        lines.clear();
        roots.clear();
        for (Move move : board.moves()) roots.push_back({move});
        for (Frame& frame : frames) frame = {&memory.blank};
        frameAt(0)->checked = board.inCheck();
    }

    bool deepen(const Board& board, Root& answer) {
        ++rootDepth;
        for (Root& root : roots) root.previous = root.score;
        for (shown = 0; shown < lineCount && !stopped; ++shown) settle(board);
        shown = 0;
        std::stable_sort(roots.begin(), roots.begin() + lineCount, [](const Root& one, const Root& two) {
            return one.score > two.score;
        });

        const Root& best = roots[0];
        if (stopped) {
            if (!depthReached || !best.rough || best.score >= answer.score) answer = best;
            return false;
        }

        const bool changed = best.move != answer.move;
        answer = best;
        report();
        if (rootDepth == 1) clock.expect(best.score);
        if (limits.time && decided(best.score) && mate - std::abs(best.score) < rootDepth) return false;
        const double share = double(best.effort) / double(std::max<std::uint64_t>(nodes, 1));
        return !clock.enough(changed, best.score, share, roots.size() == 1);
    }

    void settle(const Board& board) {
        const int middle = roots[shown].previous;
        const int drift = roots[shown].drift;
        int below = windowBase + drift;
        int above = below;
        while (true) {
            const bool open = middle == -infinity;
            const int alpha = open ? -infinity : std::max(middle - below, -infinity);
            const int beta = open ? infinity : std::min(middle + above, infinity);
            const int score = search<true>(board, 0, alpha, beta, rootDepth, false);
            std::stable_sort(roots.begin() + shown, roots.end(), [](const Root& one, const Root& two) {
                return one.proved > two.proved;
            });
            if (stopped || (score > alpha && score < beta)) return;

            int& side = score <= alpha ? below : above;
            side = 2 * side + std::abs(score - middle);
        }
    }

    void report() {
        depthReached = rootDepth;
        lines.clear();
        for (int i = 0; i < lineCount; ++i) lines.push_back({roots[i].score, roots[i].line});

        const std::int64_t time = clock.elapsed();
        const std::uint64_t speed = nodes * 1000 / std::uint64_t(time + 1);
        say("info depth " + std::to_string(rootDepth)
            + " nodes " + std::to_string(nodes)
            + " nps " + std::to_string(speed)
            + " time " + std::to_string(time)
            + " score " + lines[0].text());
    }

    void record(Move move, int score, std::uint64_t spent, const Node& node) {
        Root& root = *std::find_if(roots.begin() + shown, roots.end(), [&](const Root& one) {
            return one.move == move;
        });
        root.effort += spent;
        if (node.frame->count > 1 && score <= node.alpha) return;

        if (root.previous != -infinity) root.drift = (root.drift + std::abs(score - root.previous)) / 2;
        root.score = score;
        root.proved = nodes;
        root.rough = score <= node.alpha || score >= node.beta;
        root.line.assign(1, move);
        root.line.insert(root.line.end(), variation[1], variation[1] + variationSize[1]);
    }

    bool listed(Move move) const {
        return std::any_of(roots.begin(), roots.begin() + shown, [&](const Root& one) {
            return one.move == move;
        });
    }

    void extendVariation(Move move, int ply) {
        variation[ply][0] = move;
        std::copy_n(variation[ply + 1], variationSize[ply + 1], variation[ply] + 1);
        variationSize[ply] = variationSize[ply + 1] + 1;
    }

    bool halted() {
        if (nodes >= limits.nodes || (nodes % 1024 == 0 && clock.spent())) stopped = true;
        return stopped.load(std::memory_order_relaxed);
    }

    bool repeats(const Board& board, int ply) const {
        const int last = int(keys.size()) - 1;
        const int span = std::min(board.halfmoves, board.sinceNull);
        int seen = 0;
        for (int back = 4; back <= span; back += 2) {
            if (keys[last - back] == board.key && (back < ply || ++seen == 2)) return true;
        }
        return false;
    }

    int ended(const Board& board, int ply) {
        const bool inCheck = frameAt(ply)->checked;
        if (halted()) return 0;
        if (ply == 0) return unknown;
        if (repeats(board, ply)) return 0;
        if (board.halfmoves >= 100 && (!inCheck || board.moves(true).size)) return 0;
        if (ply < maxPly) return unknown;
        return inCheck ? 0 : judge(board, ply);
    }

    static int judge(const Board& board, int ply) {
        int score = evaluate(board, ply);
        if (settled(board, score)) score += (score > 0 ? winning : -winning) * (unit - 1);
        else {
            const int faded = std::clamp(board.halfmoves - fadeFrom, 0, 88);
            score = points(score) * fadeLength / (fadeLength + faded);
        }
        return std::clamp(score, 1 - mateRange, mateRange - 1);
    }

    static int plainOf(const Board& board, const Memo& memo, int ply) {
        return memo.known ? memo.eval : judge(board, ply);
    }

    int corrected(const Board& board, Frame* frame, int plain) const {
        return std::clamp(plain + memory.errorOf(board, frame), 1 - mateRange, mateRange - 1);
    }

    Step stepOf(const Board& board, const Frame* frame, Move move, bool check) const {
        const int place = seat(board.turn, board.squares[move.from()]);
        const int to = move.to();
        if (board.isNoisy(move)) {
            return {move, place, to, true, check, part(memory.noisyRecord(board, move), takeRecord)};
        }
        return {move, place, to, false, check, memory.quietRecord(frame, place, move)};
    }

    Board enter(const Board& board, Frame* frame, Move move, int place, bool check) {
        Table::fetch(board.roughKey(move));
        frame->move = move;
        frame->taken = board.captured(move);
        frame->follow = &memory.follows[place][move.to()];
        frame[1].checked = check;
        ++nodes;
        Board next = board;
        next.play(move);
        keys.push_back(next.key);
        return next;
    }

    int passTurn(const Node& node, int depth) {
        Board next = node.board;
        next.playNull();
        node.frame->move = noMove;
        node.frame->taken = Empty;
        node.frame->follow = &memory.blank;
        node.frame[1].checked = false;
        keys.push_back(next.key);
        const int score = -search<false>(next, node.ply + 1, -node.beta, 1 - node.beta, depth, false);
        keys.pop_back();
        return score;
    }

    void recall(Node& node) {
        Frame* const frame = node.frame;
        if (node.whole && !node.inCheck) memory.study(node.board, frame);
        node.memo = table.find(node.board.key, node.ply);
        const Move move = node.ply ? node.memo.move : roots[shown].move;
        if (move != noMove && (!node.ply || node.board.legal(move, node.inCheck))) node.first = move;
        if (node.whole) {
            frame->doubt = node.memo.known ? node.memo.doubt : std::max(frame[-1].doubt - 1, 0);
        }
        frame->viewed = 0;
        frame->views = 0;
        frame->count = 0;
    }

    int remembered(const Node& node) const {
        const Memo& memo = node.memo;
        const bool usable = memo.depth >= node.depth && memo.proves(node.beta) && node.board.halfmoves + node.depth < 100;
        return usable ? memo.score : unknown;
    }

    void cheer(const Node& node, const Step& step, int depth) {
        const int count = node.frame->count;
        const int surprise = cheerShare * fading(count, orderHalf) / 1024;
        if (!step.noisy) memory.learnQuiet(node.board, node.frame, step.move, part(Memory::praise(depth), surprise));
    }

    void thank(const Node& node, int surplus) {
        if (node.first == noMove || node.board.isNoisy(node.first)) return;

        const int share = thankShare + thankExtra * surplus / (surplus + points(thankEase));
        memory.look(node.board, node.frame);
        memory.learnQuiet(node.board, node.frame, node.first, part(Memory::praise(node.depth), share));
    }

    static int trend(int gained) { return 64 * gained / (points(moodHalf) + std::abs(gained)); }

    void weigh(Node& node) {
        const Board& board = node.board;
        const Memo& memo = node.memo;
        Frame* const frame = node.frame;
        if (node.inCheck) {
            if (node.whole) memory.look(board, frame);
            frame->eval = -frame[-1].eval;
            node.eval = frame->eval;
            return;
        }

        if (!node.whole) node.eval = frame->eval;
        else {
            node.plain = plainOf(board, memo, node.ply);
            memory.look(board, frame);
            frame->eval = corrected(board, frame, node.plain);
            node.eval = frame->eval;
            if (memo.rated() && memo.proves(node.eval)) node.eval = memo.score;
        }
        if (node.whole) memory.compare(board, frame);
        node.mood = trend(frame->eval - frame[-2].eval);
        node.tide = trend(frame->eval + frame[-1].eval);
    }

    int shortcut(const Node& node) {
        const Frame* const frame = node.frame;
        const int depth = node.depth;
        const int alpha = node.alpha;
        const int beta = node.beta;
        const int eval = node.eval;

        const int caution = 64 - part(node.mood, calmMood) + calmDoubt * frame->doubt;
        const int cushion = part(points(calmBase + calmSlope * depth), caution);
        if (eval - cushion >= beta) return (eval - cushion + beta) / 2;

        if (eval + part(spanOf(64 * depth) * depth, razorShare) < alpha) {
            const int score = quiesce<false>(node.board, node.ply, alpha, beta);
            if (score <= alpha) return score;
        }

        const bool strong = eval >= beta && frame->eval >= beta + points(nullNeed);
        if (strong && frame[-1].move != noMove && node.board.hasPieces(node.board.turn)) {
            const int spare = std::min((frame->eval - beta) / points(nullStep), 3);
            const int passDepth = part(depth, nullShare) - nullBase - spare;
            const int score = passTurn(node, passDepth);
            if (stopped) return 0;
            if (score >= beta && !decided(score)) return score;
        }
        return unknown;
    }

    static int spanOf(int depth) { return points(spanBase + part(spanSlope, depth)); }

    int hopeOf(const Node& node, const Step& step) const {
        const int swing = spanOf(std::max(64 * node.depth - soonShare * step.cut, 0));
        const bool forcing = step.noisy || step.check;
        return (forcing ? part(swing, forcingHope) : swing) + step.record / faithPace;
    }

    bool hopeless(const Node& node, const Step& step) const {
        const int need = node.alpha - node.frame->eval - hopeOf(node, step);
        const int target = need > 0 ? need : need * (lossShare + lossDeep * node.depth) / 1024;
        return !earns(node.board, step.move, target);
    }

    static int patienceOf(const Node& node) {
        const int patience = patienceBase + patienceSlope * node.depth * node.depth;
        return patience + part(patience, part(node.mood, patienceMood));
    }

    static int strainOf(const Step& step) { return std::clamp(64 - step.record / strainPace, 16, 128); }

    bool mayStandAlone(const Node& node) const {
        const Memo& memo = node.memo;
        return node.ply && node.whole && node.depth >= loneDepth && node.frame->stretch < rootDepth
            && memo.rated() && memo.bound & Lower && 4 * memo.depth >= 3 * node.depth;
    }

    int testAlone(const Node& node, int& extra) {
        Frame* const frame = node.frame;
        const int bar = node.memo.score - points(loneBase + loneSlope * node.depth) / 64;
        const int count = frame->count;
        frame->skipped = node.first;
        const int rival = search<false>(node.board, node.ply, bar - 1, bar, part(node.depth, loneShare), node.expected);
        frame->skipped = noMove;
        frame->count = count;
        if (stopped) return 0;
        if (rival >= node.beta && !decided(rival)) return (rival + node.beta) / 2;

        const int lead = bar - rival;
        const bool hopeful = node.expected || node.memo.score >= node.beta;
        const int gain = lead > 0 ? 64 + loneGain * lead / (lead + points(loneEase))
                       : hopeful ? -loneLoss
                       : 0;
        extra = (node.wide ? gain / 2 : gain) / 64;
        return unknown;
    }

    int shallower(const Node& node, const Step& step) const {
        if (node.depth < 2) return 0;
        int share = lateness[node.frame->count];
        share -= part(share, part(node.mood, shareMood) + part(node.tide, shareTide));
        if (node.expected) share += part(share, shareExpected);
        share -= part(share, shareDoubt * node.frame->doubt / 8);
        if (node.wide) share = part(share, node.found ? shareFound : shareWide);
        if (step.check) share = part(share, shareCheck);

        const int faith = std::clamp(64 - step.record / sharePace, 0, 160);
        const int scaled = share * roots64[node.depth + shareDeep] / 64;
        return part(scaled, faith) / 64;
    }

    int probe(const Board& next, const Node& node, const Step& step, int& full) {
        const int alpha = node.alpha;
        const int ply = node.ply + 1;
        const int reduced = std::max(full - step.cut, 1);
        const int score = -search<false>(next, ply, -alpha - 1, -alpha, reduced, true);
        if (score <= alpha || reduced >= full) return score;
        if (stopped) return score;

        cheer(node, step, reduced);
        const int surplus = score - alpha;
        full += (refitMost * surplus / (surplus + points(refitHalf)) - refitCost) / 64;
        if (full <= reduced) return score;
        return -search<false>(next, ply, -alpha - 1, -alpha, full, !node.expected);
    }

    template <bool wide>
    int explore(const Node& node, const Step& step, int full) {
        const Board next = enter(node.board, node.frame, step.move, step.place, step.check);
        const int alpha = node.alpha;
        const int ply = node.ply + 1;
        const bool leads = node.frame->count == 1;
        int score = 0;
        if (!leads && node.depth >= 2) score = probe(next, node, step, full);
        else if (!leads || !wide) score = -search<false>(next, ply, -alpha - 1, -alpha, full, !node.expected);
        if (wide && (leads || score > alpha)) {
            variationSize[ply] = 0;
            score = -search<true>(next, ply, -node.beta, -alpha, full, false);
        }
        keys.pop_back();
        return score;
    }

    void conclude(const Node& node, Move best, int top, const Tried& quiets, const Tried& takes) {
        const Board& board = node.board;
        Frame* const frame = node.frame;
        const bool found = best != noMove;
        if (found) memory.reward(board, frame, best, quiets, takes, node.depth);

        int error = top - frame->eval;
        if (node.whole) {
            const Bound bound = top >= node.beta ? Lower : node.wide && found ? Exact : Upper;
            const int swing = std::abs(error);
            const int doubt = (frame->doubt + 8 * swing / (swing + points(doubtHalf)) + 1) / 2;
            table.save(node.memo, top, std::min(doubt, 7), bound, node.depth, found ? best : node.first, node.plain, node.ply);
        }

        if (top >= node.beta) error = std::max(error, 0);
        else if (!found) error = std::min(error, 0);
        if (node.inCheck || !error) return;

        if (node.whole) memory.credit(board, frame, Memory::praise(node.depth), -error, creditLink);
        if (!found || !earns(board, best, 1)) memory.learnError(board, frame, error, node.depth);
    }

    template <bool wide>
    int search(const Board& board, int ply, int alpha, int beta, int depth, bool expected) {
        if (depth <= 0) return quiesce<wide>(board, ply, alpha, beta);
        if (const int score = ended(board, ply); score != unknown) return score;

        if (ply) {
            alpha = std::max(alpha, ply - mate);
            beta = std::min(beta, mate - ply - 1);
            if (alpha >= beta) return alpha;
        }

        Frame* const frame = frameAt(ply);
        Node node = {
            .board = board,
            .frame = frame,
            .ply = ply,
            .alpha = alpha,
            .beta = beta,
            .depth = std::min(depth, maxPly - 1),
            .wide = wide,
            .expected = expected,
            .inCheck = frame->checked,
            .whole = frame->skipped == noMove,
        };
        recall(node);

        const bool direct = !wide && node.whole;
        if (direct) {
            const int score = remembered(node);
            if (score != unknown) {
                if (score >= beta) thank(node, score - beta);
                return score;
            }
        }

        weigh(node);
        if (direct && !node.inCheck && !decided(beta)) {
            const int score = shortcut(node);
            if (score != unknown) return score;
        }
        node.depth -= part(std::max(node.depth - node.memo.depth, 0), thinShare);

        const Board::Sight sight = board.sight();
        const bool armed = board.hasPieces(board.turn);
        Picker picker(memory, board, sight, frame, node.first, true);
        Tried quiets;
        Tried takes;
        Move best = noMove;
        int top = -infinity;
        int patience = patienceOf(node);
        bool skipped = false;

        for (Move move; (move = picker.next()) != noMove;) {
            if (move == frame->skipped || (!ply && listed(move))) continue;
            ++frame->count;
            Step step = stepOf(board, frame, move, board.givesCheck(move, sight));
            step.cut = shallower(node, step);

            if (ply && armed && top > -mateRange) {
                if (!step.noisy) {
                    patience -= strainOf(step);
                    if (patience < 0) {
                        skipped = true;
                        picker.loud = true;
                    }
                }
                if (hopeless(node, step)) {
                    skipped = true;
                    continue;
                }
            }

            int extra = 0;
            if (move == node.first && mayStandAlone(node)) {
                const int score = testAlone(node, extra);
                if (score != unknown) return score;
            }
            frame[1].stretch = frame->stretch + std::max(extra, 0);

            const std::uint64_t before = nodes;
            const int score = explore<wide>(node, step, node.depth - 1 + extra);
            if (stopped.load(std::memory_order_relaxed)) return 0;
            if (!ply) record(move, score, nodes - before, node);
            if (score > node.alpha) cheer(node, step, node.depth);

            top = std::max(top, score);
            if (score <= node.alpha) {
                Tried& tried = step.noisy ? takes : quiets;
                tried.add(move, nodes - before);
                continue;
            }

            best = move;
            if (wide) extendVariation(move, ply);
            if (score >= beta) break;
            node.alpha = score;
            node.found = true;
        }

        if (!frame->count) {
            return !node.whole ? alpha : node.inCheck ? ply - mate : 0;
        }
        if (skipped && top < node.alpha && !decided(top)) top += part(node.alpha - top, skipDoubt);
        conclude(node, best, top, quiets, takes);
        return top;
    }

    template <bool wide>
    int quiesce(const Board& board, int ply, int alpha, int beta) {
        if (wide) variationSize[ply] = 0;
        if (const int score = ended(board, ply); score != unknown) return score;

        Frame* const frame = frameAt(ply);
        const bool inCheck = frame->checked;
        if (!inCheck) memory.study(board, frame);
        const Memo memo = table.find(board.key, ply);
        if (!wide && memo.proves(beta)) return memo.score;

        int plain = unknown;
        int top = -infinity;
        if (inCheck) {
            frame->eval = -frame[-1].eval;
            memory.look(board, frame);
        }
        else {
            plain = plainOf(board, memo, ply);
            top = corrected(board, frame, plain);
            frame->eval = top;
            if (memo.rated() && memo.proves(top)) top = memo.score;
            if (top >= beta) return top;
            alpha = std::max(alpha, top);
        }

        const Move first = memo.move != noMove && board.legal(memo.move, inCheck) ? memo.move : noMove;
        if (!inCheck && !mayGain(board, frame->hits, alpha - frame->eval - part(spanOf(0), forcingHope))) {
            table.save(memo, top, memo.doubt, Upper, 0, first, plain, ply);
            return top;
        }

        const Board::Sight sight = board.sight();
        Picker picker(memory, board, sight, frame, first, false);
        Move best = noMove;
        bool stuck = true;
        int tried = 0;
        for (Move move; (move = picker.next()) != noMove;) {
            const bool check = board.givesCheck(move, sight);
            const bool noisy = board.isNoisy(move);
            stuck = false;
            if (top > -mateRange) {
                const int hope = check ? part(spanOf(0), forcingHope) : spanOf(0) * tiredHalf / (tiredHalf + 16 * tried);
                const int need = alpha - frame->eval - hope;
                if (!noisy) continue;
                if (!earns(board, move, need > 0 ? need : part(need, quietShare))) continue;
            }

            ++tried;
            const Board next = enter(board, frame, move, seat(board.turn, board.squares[move.from()]), check);
            const int score = -quiesce<wide>(next, ply + 1, -beta, -alpha);
            keys.pop_back();
            if (stopped.load(std::memory_order_relaxed)) return 0;

            top = std::max(top, score);
            if (score <= alpha) continue;

            best = move;
            if (wide) extendVariation(move, ply);
            if (score >= beta) break;
            alpha = score;
        }

        if (inCheck && stuck) return ply - mate;
        table.save(memo, top, memo.doubt, top >= beta ? Lower : Upper, 0, best != noMove ? best : first, plain, ply);
        return top;
    }
};
