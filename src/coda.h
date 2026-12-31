#pragma once

#include "brain.h"

alignas(64) constexpr unsigned char codaFile[] = {
#embed "../networks/coda.net"
};

struct Coda {
    static constexpr int width = 192;
    static constexpr int half = width / 2;
    static constexpr int first = 32;
    static constexpr int second = 32;
    static constexpr int outputs = 5;
    static constexpr int kinds = 51;

    static constexpr int seats = 42;
    static constexpr int plane = 768;
    static constexpr int touch = seats * plane;
    static constexpr int offsets = touch + 2 * 3072;
    static constexpr int pairs = offsets + 2 * 2700;
    static constexpr int rows = pairs + 9216;

    struct Verdict {
        float win;
        float draw;
        float loss;
        float pull;
        float away;
    };

    alignas(64) std::int16_t start[width];
    alignas(64) std::int8_t table[rows][width];
    alignas(64) std::int8_t dense[kinds][width / 4][first][4];
    alignas(32) float bias[kinds][first];
    alignas(32) float inner[kinds][first][second];
    alignas(32) float innerBias[kinds][second];
    alignas(32) float outer[kinds][outputs][second];
    alignas(32) float outerBias[kinds][outputs];

    void init() {
        const unsigned char* from = codaFile;
        auto take = [&](void* to, std::size_t size) {
            std::memcpy(to, from, size);
            from += size;
        };
        take(start, sizeof start);
        take(table, sizeof table);
        take(dense, sizeof dense);
        take(bias, sizeof bias);
        take(inner, sizeof inner);
        take(innerBias, sizeof innerBias);
        take(outer, sizeof outer);
        take(outerBias, sizeof outerBias);
        static_assert(sizeof codaFile == sizeof start + sizeof table + sizeof dense
                                       + sizeof bias + sizeof inner + sizeof innerBias
                                       + sizeof outer + sizeof outerBias);
    }

    static int kindOf(const Board& board) {
        const Bitboard* all = board.pieces;
        const Bitboard white = board.colors[White];
        const Bitboard black = board.colors[Black];
        const Bitboard minors = all[Knight] | all[Bishop];
        auto shared = [&](Bitboard set) { return set & white && set & black; };

        const int crowd = !all[Pawn] ? 0 : shared(all[Pawn]) ? 2 : 1;
        const int queens = std::popcount(all[Queen]);
        const int rooks = std::popcount(all[Rook]);
        const int light = std::popcount(minors);

        int type;
        if (queens) {
            if (shared(all[Queen])) type = queens == 2 && !rooks && !light ? 13 : 16;
            else {
                const Bitboard poor = all[Queen] & white ? black : white;
                const bool extra = queens > 1 || (all[Rook] | minors) & ~poor;
                if (extra) type = 16;
                else if (rooks) type = 14;
                else type = light ? 15 : 12;
            }
        }
        else if (rooks == 2 && shared(all[Rook])) {
            if (light == 0) type = 8;
            else type = light == 1 ? 10 : 11;
        }
        else if (rooks == 1) {
            const Bitboard poor = all[Rook] & white ? black : white;
            if (minors & ~poor) type = 11;
            else type = light ? 9 : 7;
        }
        else if (rooks) type = 11;
        else if (light < 2) type = light ? 5 : 0;
        else if (light == 2 && shared(minors)) {
            if (std::popcount(all[Bishop]) == 2) {
                const bool whiteOnDark = all[Bishop] & white & darkSquares;
                const bool blackOnDark = all[Bishop] & black & darkSquares;
                type = whiteOnDark == blackOnDark ? 1 : 2;
            }
            else type = all[Bishop] ? 4 : 3;
        }
        else type = 6;
        return type * 3 + crowd;
    }

    int gather(const Board& board, Color us, const Bitboard* reach, const std::int8_t** out) const {
        const bool free = !board.pieces[Pawn];
        const int side = us == White ? 0 : 56;
        const int king = board.king(us) ^ side;
        const int flip = side ^ (king % 8 > 3 ? 7 : 0) ^ (free && king / 8 > 3 ? 56 : 0);
        const int turned = board.king(us) ^ flip;
        const bool swap = free && turned / 8 > turned % 8;
        auto place = [&](int square) {
            square ^= flip;
            return swap ? square % 8 * 8 + square / 8 : square;
        };

        constexpr int corner[] = {0, 4, 7, 9};
        const int own = place(board.king(us));
        const int enemy = place(board.king(!us));
        const int seat = free ? 32 + corner[own / 8] + own % 8 - own / 8 : own / 8 * 4 + own % 8;

        int count = 0;
        int pawns = 0;
        int line[8];
        for (Color color : {us, !us}) {
            Bitboard men = board.colors[color];
            while (men) {
                const int from = popLowest(men);
                const int square = place(from);
                const int piece = board.squares[from];
                const int code = piece + (color == us ? 0 : 6);
                const int touched = int(reach[!color] >> from & 1) + 2 * int(reach[color] >> from & 1);
                const int ranksAway = square / 8 - enemy / 8 + 7;
                const int filesAway = square % 8 - enemy % 8 + 7;
                out[count++] = table[seat * plane + code * 64 + square];
                out[count++] = table[touch + free * 3072 + (code * 4 + touched) * 64 + square];
                out[count++] = table[offsets + free * 2700 + code * 225 + ranksAway * 15 + filesAway];
                if (piece == Pawn) line[pawns++] = (color != us) * 48 + square - 8;
            }
        }
        for (int i = 0; i < pawns; ++i) {
            for (int j = i + 1; j < pawns; ++j) {
                const int low = std::min(line[i], line[j]);
                const int high = std::max(line[i], line[j]);
                out[count++] = table[pairs + low * 96 + high];
            }
        }
        return count;
    }

    Verdict judge(const Board& board, const Bitboard* reach) const {
        using Wide [[gnu::vector_size(32), gnu::may_alias]] = std::int16_t;
        using Slim [[gnu::vector_size(16), gnu::aligned(16), gnu::may_alias]] = std::int8_t;
        using Bytes [[gnu::vector_size(16), gnu::may_alias]] = std::uint8_t;
        using Real [[gnu::vector_size(32), gnu::may_alias]] = float;

        const std::int8_t* chosen[2][64];
        int count[2];
        for (int side : {0, 1}) {
            count[side] = gather(board, side ? !board.turn : board.turn, reach, chosen[side]);
            for (int k = 0; k < count[side]; ++k) {
                for (int line = 0; line < width; line += 64) __builtin_prefetch(chosen[side][k] + line);
            }
        }

        alignas(32) std::uint8_t lit[width];
        for (int side : {0, 1}) {
            Wide sum[width / 16];
            for (int i = 0; i < width / 16; ++i) sum[i] = reinterpret_cast<const Wide*>(start)[i];
            for (int k = 0; k < count[side]; ++k) {
                const Slim* row = reinterpret_cast<const Slim*>(chosen[side][k]);
                for (int i = 0; i < width / 16; ++i) sum[i] += __builtin_convertvector(row[i], Wide);
            }

            const Wide none = {};
            const Wide full = none + 127;
            for (int i = 0; i < half / 16; ++i) {
                Wide low = sum[i];
                Wide high = sum[i + half / 16];
                low = low > none ? low : none;
                low = low < full ? low : full;
                high = high > none ? high : none;
                high = high < full ? high : full;
                reinterpret_cast<Bytes*>(lit + side * half)[i] = __builtin_convertvector(low * high >> 7, Bytes);
            }
        }

        const int kind = kindOf(board);
        alignas(32) int totals[first] = {};
        for (int group = 0; group < width / 4; ++group) {
            int four;
            std::memcpy(&four, lit + group * 4, 4);
            if (!four) continue;
#ifdef __AVX2__
            const __m256i input = _mm256_set1_epi32(four);
            const __m256i ones = _mm256_set1_epi16(1);
            const __m256i* scales = reinterpret_cast<const __m256i*>(dense[kind][group]);
            for (int part = 0; part < first / 8; ++part) {
                __m256i& total = reinterpret_cast<__m256i*>(totals)[part];
                const __m256i twos = _mm256_maddubs_epi16(input, scales[part]);
                total = _mm256_add_epi32(total, _mm256_madd_epi16(twos, ones));
            }
#else
            for (int i = 0; i < first; ++i) {
                for (int k = 0; k < 4; ++k) totals[i] += lit[group * 4 + k] * dense[kind][group][i][k];
            }
#endif
        }

        alignas(32) float hidden[second];
        std::memcpy(hidden, innerBias[kind], sizeof hidden);
        for (int i = 0; i < first; ++i) {
            const float value = float(totals[i]) * (1.0f / (126.0f * 127.0f)) + bias[kind][i];
            const float lively = std::clamp(value, 0.0f, 1.0f) + 0.01f * value;
            const Real* row = reinterpret_cast<const Real*>(inner[kind][i]);
            for (int k = 0; k < second / 8; ++k) reinterpret_cast<Real*>(hidden)[k] += lively * row[k];
        }
        for (float& value : hidden) value = std::clamp(value, 0.0f, 1.0f) + 0.01f * value;

        float out[outputs];
        for (int k = 0; k < outputs; ++k) {
            const Real* row = reinterpret_cast<const Real*>(outer[kind][k]);
            Real sum = {};
            for (int i = 0; i < second / 8; ++i) sum += reinterpret_cast<const Real*>(hidden)[i] * row[i];
            out[k] = outerBias[kind][k];
            for (int i = 0; i < 8; ++i) out[k] += sum[i];
        }

        const float win = std::exp(out[0] - out[1]);
        const float loss = std::exp(out[2] - out[1]);
        const float all = 1 + win + loss;
        return {win / all, 1 / all, loss / all, out[3], out[4]};
    }
};

Coda coda;
