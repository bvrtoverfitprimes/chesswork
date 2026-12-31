#pragma once

#include "numbers.h"
#include "table.h"

#include <cstring>

int evaluate(const Board& board, int ply = 0);
bool settled(const Board& board, int score);
Bitboard reachOf(const Board& board, Color color);

constexpr std::uint64_t scrambler = 0x9E3779B97F4A7C15ULL;

constexpr int seat(Color color, Piece piece) { return 6 * color + piece; }

using Seats = std::int16_t[12][64];

struct Frame {
    Seats* follow;
    std::uint16_t clues[6] = {};
    std::uint16_t alarm = 0;
    Bitboard unsafe = 0;
    Bitboard hits = 0;
    int eval = 0;
    int count = 0;
    int stretch = 0;
    int doubt = 0;
    int views = 0;
    int viewed = 0;
    Move move = noMove;
    Move skipped = noMove;
    Piece taken = Empty;
    bool checked = false;
};

struct Tried {
    static constexpr int most = 40;

    Move moves[most];
    std::uint64_t efforts[most];
    std::uint64_t total = 0;
    int size = 0;

    void add(Move move, std::uint64_t effort) {
        if (size == most) return;
        moves[size] = move;
        efforts[size++] = effort;
        total += effort;
    }

    int guilt(int i) const {
        const std::uint64_t own = efforts[i] * size;
        return int(128 * own / (own + total + 1));
    }
};

class Memory {
public:
    static constexpr int alarmBits = 13;

    std::int16_t history[12][64][64];
    std::int16_t captures[12][64][7];
    Seats alarms[1 << alarmBits];
    Seats follows[12][64];
    Seats blank;

    void clear() { std::memset(static_cast<void*>(this), 0, sizeof *this); }

    static int praise(int depth) { return praiseMost * fading(depth, praiseHalf) / 1024; }
    static int blame(int depth) { return blameMost * fading(depth, blameHalf) / 1024; }

    static void teach(std::int16_t& belief, int lesson) {
        const int goal = lesson > 0 ? certain : -certain;
        const int strength = std::min(std::abs(lesson), wholeLesson);
        belief = std::int16_t(belief + (goal - belief) * strength / wholeLesson);
    }

    void look(const Board& board, Frame* frame) const {
        frame->unsafe = reachOf(board, !board.turn);
        const Bitboard hit = frame->unsafe & board.colors[board.turn] & ~board.pieces[Pawn];
        frame->alarm = std::uint16_t(hit * scrambler >> (64 - alarmBits));
        __builtin_prefetch(&alarms[frame->alarm]);
    }

    int quietRecord(const Frame* frame, int place, Move move) const {
        const int to = move.to();
        const int near = (*frame[-1].follow)[place][to] + (*frame[-2].follow)[place][to];
        return history[place][move.from()][to] + part(near, rankNear);
    }

    int noisyRecord(const Board& board, Move move) const {
        const int place = seat(board.turn, board.squares[move.from()]);
        return captures[place][move.to()][board.captured(move)];
    }

    void learnNoisy(const Board& board, Move move, int lesson) {
        const int place = seat(board.turn, board.squares[move.from()]);
        teach(captures[place][move.to()][board.captured(move)], lesson);
    }

    void learnQuiet(const Board& board, const Frame* frame, Move move, int lesson) {
        const int place = seat(board.turn, board.squares[move.from()]);
        const int to = move.to();
        teach(history[place][move.from()][to], lesson);
        teach(alarms[frame->alarm][place][to], part(lesson, alarmShare));

        const auto links = {
            std::pair(1, linkFirst),
            std::pair(2, linkSecond),
            std::pair(3, linkThird),
            std::pair(4, linkFourth),
        };
        for (const auto [back, share] : links) {
            const Frame& earlier = frame[-back];
            if (earlier.move != noMove) teach((*earlier.follow)[place][to], part(lesson, share));
        }
    }

    void credit(const Board& board, const Frame* frame, int most, int gain, int linkShare) {
        const Move last = frame[-1].move;
        if (last == noMove || frame[-1].taken != Empty) return;

        const int to = last.to();
        const int place = seat(!board.turn, board.squares[to]);
        const int lesson = most * gain / (points(creditReach) + std::abs(gain));
        teach(history[place][last.from()][to], part(lesson, creditShare));
        if (frame[-2].move != noMove) teach((*frame[-2].follow)[place][to], part(lesson, linkShare));
    }

    void compare(const Board& board, Frame* frame) {
        Frame& before = frame[-1];
        if (before.move == noMove) return;
        const int siblings = (before.eval + before.viewed) / (1 + before.views);
        credit(board, frame, glanceMost, -frame->eval - siblings, glanceLink);
        before.viewed -= frame->eval;
        ++before.views;
    }

    void reward(const Board& board, const Frame* frame, Move best, const Tried& quiets, const Tried& takes, int depth) {
        if (board.isNoisy(best)) learnNoisy(board, best, praise(depth));
        else {
            learnQuiet(board, frame, best, praise(depth));
            for (int i = 0; i < quiets.size; ++i) {
                learnQuiet(board, frame, quiets.moves[i], -part(blame(depth), quiets.guilt(i)));
            }
        }
        for (int i = 0; i < takes.size; ++i) {
            learnNoisy(board, takes.moves[i], -part(blame(depth), takes.guilt(i)));
        }
    }

    void study(const Board& board, Frame* frame) const {
        frame->hits = board.colors[!board.turn] & reachOf(board, board.turn);
        const Color us = board.turn;
        const Color them = !us;
        const std::uint64_t kings = 64 * board.king(us) + board.king(them);
        const std::uint64_t moves = trailOf(board, frame[-1].move) * 1024 + trailOf(board, frame[-2].move);
        const std::uint64_t clues[] = {
            board.pawnKey,
            board.heavyKey,
            board.men,
            board.men * 4096 + kings,
            moves,
            frame->hits,
        };
        for (int i = 0; i < clueCount; ++i) {
            frame->clues[i] = clueOf(clues[i]);
            __builtin_prefetch(&errors[i][frame->clues[i]]);
        }
    }

    int errorOf(const Board& board, const Frame* frame) const {
        int sum = 0;
        for (int i = 0; i < clueCount; ++i) sum += errors[i][frame->clues[i]][board.turn];
        return sum * errorShare / (1024 * errorScale);
    }

    void learnError(const Board& board, const Frame* frame, int error, int depth) {
        const int weight = std::clamp(depth, 1, 16);
        const int push = std::clamp(error * weight, -errorCap, errorCap) * errorPace * errorScale / 1024;
        for (int i = 0; i < clueCount; ++i) {
            std::int16_t& value = errors[i][frame->clues[i]][board.turn];
            value = std::int16_t(std::clamp(value + push - value * weight / errorLeak, -30000, 30000));
        }
    }

private:
    static constexpr int certain = 16384;
    static constexpr int wholeLesson = 4096;
    static constexpr int errorScale = 64;
    static constexpr int clueCount = 6;

    std::int16_t errors[clueCount][8192][2];

    static std::uint16_t clueOf(std::uint64_t clue) { return std::uint16_t(clue * scrambler >> 51); }

    static std::uint64_t trailOf(const Board& board, Move move) {
        return move == noMove ? 0 : 1 + 8 * move.to() + board.squares[move.to()];
    }
};
