#pragma once

#include "search.h"

#ifdef __wasm_simd128__
#include <wasm_simd128.h>
#endif

alignas(64) constexpr unsigned char brainFile[] = {
#embed "../networks/brain.net"
};

struct Brain {
    static constexpr int width = 768;
    static constexpr int half = width / 2;
    static constexpr int areas = 8;
    static constexpr int first = 16;
    static constexpr int second = 32;
    static constexpr int stacks = 8;
    static constexpr int block = 128;

    using Lane [[gnu::vector_size(32), gnu::may_alias]] = std::int16_t;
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

    alignas(64) std::int16_t start[width];
    alignas(64) std::int16_t most[width];
    alignas(64) std::int16_t lift[half];
    alignas(64) std::int8_t features[areas][13 * 64][width];
    alignas(64) std::int8_t dense[stacks][width / 4][first][4];
    alignas(32) float gain[stacks][first];
    alignas(32) float bias[stacks][first];
    alignas(32) float inner[stacks][2 * first][second];
    alignas(32) float innerBias[stacks][second];
    alignas(32) float outer[stacks][second];
    alignas(32) float outerBias[stacks];
    View views[2][2 * areas];
    Spot trail[264];

    struct Lit {
        static constexpr int words = (width + 255) / 256;

        alignas(32) std::uint8_t cells[width];
        std::uint64_t live[words] = {};

        int four(int group) const {
            int value;
            std::memcpy(&value, cells + group * 4, sizeof value);
            return value;
        }
    };

    static int areaOf(int king) {
        const int file = king % 8;
        const int rank = king / 8;
        return rank == 0 ? file
             : rank == 1 ? 4 + file / 2
             : rank <= 3 ? 6
             : 7;
    }

    void init() {
        const unsigned char* from = brainFile;
        auto take = [&](void* to, std::size_t size) {
            std::memcpy(to, from, size);
            from += size;
        };

        take(start, sizeof start);
        take(most, sizeof most);
        take(lift, sizeof lift);
        for (auto& area : features) {
            take(area, sizeof area / 13 * 12);
            for (auto& row : area) {
                for (int at = 0; at < width; at += 32) {
                    std::int8_t mixed[32];
                    for (int i = 0; i < 16; ++i) {
                        mixed[2 * i] = row[at + i];
                        mixed[2 * i + 1] = row[at + 16 + i];
                    }
                    std::memcpy(row + at, mixed, sizeof mixed);
                }
            }
        }
        take(dense, sizeof dense);
        take(gain, sizeof gain);
        take(bias, sizeof bias);
        take(inner, sizeof inner);
        take(innerBias, sizeof innerBias);
        take(outer, sizeof outer);
        take(outerBias, sizeof outerBias);
        static_assert(sizeof brainFile >= sizeof start + sizeof most + sizeof lift
                                        + sizeof features / 13 * 12 + sizeof dense
                                        + sizeof gain + sizeof bias
                                        + sizeof inner + sizeof innerBias
                                        + sizeof outer + sizeof outerBias);

        for (auto& side : views) {
            for (View& view : side) {
                std::copy_n(start, width, view.sum);
                std::fill_n(view.squares, 64, std::uint8_t(Empty));
                view.colors[0] = 0;
                view.colors[1] = 0;
            }
        }
        for (Spot& spot : trail) {
            spot.zone[0] = -1;
            spot.zone[1] = -1;
        }

#ifdef __AVX2__
        constexpr int order[] = {0, 1, 4, 5, 2, 3, 6, 7};
        for (auto& stack : dense) {
            for (int group = 0; group < width / 4; group += 8) {
                std::int8_t mixed[8][first][4];
                for (int i = 0; i < 8; ++i) std::memcpy(mixed[i], stack[group + order[i]], sizeof mixed[i]);
                std::memcpy(stack[group], mixed, sizeof mixed);
            }
        }
#endif
    }

    template <class Past>
    static Bitboard difference(const Past& past, const Board& board) {
        const auto* now = reinterpret_cast<const std::uint8_t*>(board.squares);
        Bitboard same = 0;
#ifdef __AVX2__
        for (int i : {0, 32}) {
            const __m256i before = _mm256_load_si256(reinterpret_cast<const __m256i*>(past.squares + i));
            const __m256i after = _mm256_loadu_si256(reinterpret_cast<const __m256i*>(now + i));
            const __m256i equal = _mm256_cmpeq_epi8(before, after);
            same |= Bitboard(std::uint32_t(_mm256_movemask_epi8(equal))) << i;
        }
#else
        for (int i = 0; i < 64; ++i) same |= Bitboard(past.squares[i] == now[i]) << i;
#endif
        return ~same | (past.colors[0] ^ board.colors[0]) | (past.colors[1] ^ board.colors[1]);
    }

    template <class Past>
    static void remember(Past& past, const Board& board) {
        std::memcpy(past.squares, board.squares, 64);
        past.colors[0] = board.colors[0];
        past.colors[1] = board.colors[1];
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
    static void step(const std::int16_t* from, std::int16_t* to,
                     const std::int8_t* const* come, const std::int8_t* const* gone) {
        for (int i = 0; i < width; i += 32) {
            Lane low = *reinterpret_cast<const Lane*>(from + i);
            Lane high = *reinterpret_cast<const Lane*>(from + i + 16);
            for (int k = 0; k < Comes; ++k) {
                const Lane pairs = pairsAt(come[k] + i);
                low += evens(pairs);
                high += odds(pairs);
            }
            for (int k = 0; k < Goes; ++k) {
                const Lane pairs = pairsAt(gone[k] + i);
                low -= evens(pairs);
                high -= odds(pairs);
            }
            *reinterpret_cast<Lane*>(to + i) = low;
            *reinterpret_cast<Lane*>(to + i + 16) = high;
        }
    }

    template <class Past>
    void carry(const Past& past, const std::int16_t* from, std::int16_t* to, const Board& board,
               Bitboard changed, int us, int flip, int area) const {
        const std::int8_t* come[64];
        const std::int8_t* gone[64];
        int comes = 0;
        int goes = 0;
        for (; changed; changed &= changed - 1) {
            const int square = std::countr_zero(changed);
            const int seat = square ^ flip;
            const int was = past.squares[square];
            const int is = board.squares[square];
            gone[goes] = features[area][(was + 6 * !(past.colors[us] >> square & 1)) * 64 + seat];
            come[comes] = features[area][(is + 6 * !(board.colors[us] >> square & 1)) * 64 + seat];
            goes += was != Empty;
            comes += is != Empty;
        }

        if (comes == 1 && goes == 1) return step<1, 1>(from, to, come, gone);
        if (comes == 1 && goes == 2) return step<1, 2>(from, to, come, gone);
        if (comes == 2 && goes == 2) return step<2, 2>(from, to, come, gone);

        for (int at = 0; at < width; at += block) {
            Lane sum[block / 16];
            for (int i = 0; i < block / 16; ++i) sum[i] = reinterpret_cast<const Lane*>(from + at)[i];
            for (int k = 0; k < comes; ++k) {
                for (int i = 0; i < block / 16; i += 2) {
                    const Lane pairs = pairsAt(come[k] + at + i * 16);
                    sum[i] += evens(pairs);
                    sum[i + 1] += odds(pairs);
                }
            }
            for (int k = 0; k < goes; ++k) {
                for (int i = 0; i < block / 16; i += 2) {
                    const Lane pairs = pairsAt(gone[k] + at + i * 16);
                    sum[i] -= evens(pairs);
                    sum[i + 1] -= odds(pairs);
                }
            }
            for (int i = 0; i < block / 16; ++i) reinterpret_cast<Lane*>(to + at)[i] = sum[i];
        }
    }

    const Spot& follow(const Board& board, int ply) {
        Spot& here = trail[ply];
        Spot* const past[] = {&trail[std::max(ply - 1, 0)], &here, &trail[std::max(ply - 2, 0)]};

        int zone[2];
        int flip[2];
        for (int us : {0, 1}) {
            const int king = board.king(Color(us));
            const int turned = king % 8 > 3;
            flip[us] = (us == White ? 0 : 56) ^ (turned ? 7 : 0);
            zone[us] = areaOf(king ^ flip[us]) + areas * turned;
        }

        Bitboard changed[3];
        int count[3];
        int ready = 0;
        const Spot* source[2] = {};
        int chosen[2];
        for (int us : {0, 1}) {
            int least = 9;
            chosen[us] = -1;
            for (int i = 0; i < 3 && least > 2; ++i) {
                if (past[i]->zone[us] != zone[us]) continue;
                if (!(ready >> i & 1)) {
                    changed[i] = difference(*past[i], board);
                    count[i] = std::popcount(changed[i]);
                    ready |= 1 << i;
                }
                if (count[i] < least) {
                    least = count[i];
                    chosen[us] = i;
                }
            }
            if (chosen[us] >= 0) source[us] = past[chosen[us]];
        }

        for (int us : {0, 1}) {
            if (source[us]) {
                advance(board, here, *source[us], changed[chosen[us]], us, flip[us], zone[us]);
                continue;
            }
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

#ifdef __AVX2__
    static __m256i row16(const std::int16_t* at) {
        return _mm256_load_si256(reinterpret_cast<const __m256i*>(at));
    }

    __m256i kept(const std::int16_t* sum, int at) const {
        return _mm256_min_epi16(_mm256_max_epi16(row16(sum + at), _mm256_setzero_si256()), row16(most + at));
    }

    __m256i pairUp(const std::int16_t* sum, int at) const {
        const __m256i left = kept(sum, at);
        const __m256i right = kept(sum, half + at);
        return _mm256_mulhrs_epi16(_mm256_mullo_epi16(left, row16(lift + at)), right);
    }

    void squeeze(const std::int16_t* sum, Lit& lit, int begin) const {
        for (int from = 0; from < half; from += 128) {
            std::uint64_t some = 0;
            for (int i = from; i < from + 128; i += 32) {
                const __m256i row = _mm256_packus_epi16(pairUp(sum, i), pairUp(sum, i + 16));
                _mm256_store_si256(reinterpret_cast<__m256i*>(lit.cells + begin + i), row);
                const __m256i alive = _mm256_cmpgt_epi32(row, _mm256_setzero_si256());
                some |= std::uint64_t(_mm256_movemask_ps(_mm256_castsi256_ps(alive))) << (i - from) / 4;
            }
            lit.live[(begin + from) / 256] |= some << ((begin + from) / 4 % 64);
        }
    }

    void gather(const Lit& lit, int stack, int* totals) const {
        __m256i low = _mm256_setzero_si256();
        __m256i high = low;
        const __m256i ones = _mm256_set1_epi16(1);
        for (int word = 0; word < Lit::words; ++word) {
            for (std::uint64_t left = lit.live[word]; left; left &= left - 1) {
                const int group = word * 64 + std::countr_zero(left);
                const __m256i input = _mm256_set1_epi32(lit.four(group));
                const __m256i* row = reinterpret_cast<const __m256i*>(dense[stack][group]);
                low = _mm256_add_epi32(low, _mm256_madd_epi16(_mm256_maddubs_epi16(input, row[0]), ones));
                high = _mm256_add_epi32(high, _mm256_madd_epi16(_mm256_maddubs_epi16(input, row[1]), ones));
            }
        }
        _mm256_store_si256(reinterpret_cast<__m256i*>(totals), low);
        _mm256_store_si256(reinterpret_cast<__m256i*>(totals + 8), high);
    }
#elif defined(__wasm_simd128__)
    v128_t pairUp(const std::int16_t* sum, int at) const {
        const v128_t none = wasm_i16x8_splat(0);
        const v128_t leftTop = wasm_i16x8_min(wasm_v128_load(sum + at), wasm_v128_load(most + at));
        const v128_t left = wasm_i16x8_max(leftTop, none);
        const v128_t rightTop = wasm_i16x8_min(wasm_v128_load(sum + half + at), wasm_v128_load(most + half + at));
        const v128_t right = wasm_i16x8_max(rightTop, none);
        return wasm_i16x8_q15mulr_sat(wasm_i16x8_mul(left, wasm_v128_load(lift + at)), right);
    }

    void squeeze(const std::int16_t* sum, Lit& lit, int begin) const {
        for (int i = 0; i < half; i += 16) {
            wasm_v128_store(lit.cells + begin + i, wasm_u8x16_narrow_i16x8(pairUp(sum, i), pairUp(sum, i + 8)));
        }
    }

    void gather(const Lit& lit, int stack, int* totals) const {
        v128_t sums[first / 4] = {};
        for (int group = 0; group < width / 4; ++group) {
            const int four = lit.four(group);
            if (!four) continue;
            const v128_t input = wasm_u16x8_extend_low_u8x16(wasm_i32x4_splat(four));
            for (int i = 0; i < first / 4; ++i) {
                const v128_t scales = wasm_v128_load(dense[stack][group][4 * i]);
                const v128_t low = wasm_i32x4_dot_i16x8(input, wasm_i16x8_extend_low_i8x16(scales));
                const v128_t high = wasm_i32x4_dot_i16x8(input, wasm_i16x8_extend_high_i8x16(scales));
                const v128_t even = wasm_i32x4_shuffle(low, high, 0, 2, 4, 6);
                const v128_t odd = wasm_i32x4_shuffle(low, high, 1, 3, 5, 7);
                sums[i] = wasm_i32x4_add(sums[i], wasm_i32x4_add(even, odd));
            }
        }
        std::memcpy(totals, sums, sizeof sums);
    }
#else
    void squeeze(const std::int16_t* sum, Lit& lit, int begin) const {
        for (int i = 0; i < half; ++i) {
            const int left = std::clamp<std::int16_t>(sum[i], 0, most[i]);
            const int right = std::clamp<std::int16_t>(sum[half + i], 0, most[half + i]);
            lit.cells[begin + i] = std::uint8_t((left * lift[i] * right + 16384) >> 15);
        }
    }

    void gather(const Lit& lit, int stack, int* totals) const {
        std::fill_n(totals, first, 0);
        for (int group = 0; group < width / 4; ++group) {
            if (!lit.four(group)) continue;
            for (int row = 0; row < first; ++row) {
                for (int k = 0; k < 4; ++k) totals[row] += lit.cells[group * 4 + k] * dense[stack][group][row][k];
            }
        }
    }
#endif

    static Real realsAt(const float* at) { return *reinterpret_cast<const Real*>(at); }

    static Real capped(Real value) {
        const Real floor = value > 0.f ? value : Real{};
        return (floor < 1.f ? floor : Real{} + 1.f) + value * .01f;
    }

    static float total(Real row) {
        using Half [[gnu::vector_size(16)]] = float;
        const Half four = __builtin_shufflevector(row, row, 0, 1, 2, 3) + __builtin_shufflevector(row, row, 4, 5, 6, 7);
        return (four[0] + four[2]) + (four[1] + four[3]);
    }

    float finish(const int* totals, int stack) const {
        using Whole [[gnu::vector_size(32), gnu::may_alias]] = int;
        alignas(32) float ramp[first];
        alignas(32) float bend[first];
        for (int i = 0; i < first; i += 8) {
            const Real whole = __builtin_convertvector(*reinterpret_cast<const Whole*>(totals + i), Real);
            const Real value = whole * realsAt(gain[stack] + i) + realsAt(bias[stack] + i);
            const Real one = Real{} + 1.f;
            const Real high = value < one ? value : one;
            const Real near = high > -one ? high : -one;
            *reinterpret_cast<Real*>(ramp + i) = (high > 0.f ? high : Real{}) + .01f * value;
            *reinterpret_cast<Real*>(bend + i) = near * near;
        }

        Real deep[second / 8];
        Real other[second / 8] = {};
        std::memcpy(deep, innerBias[stack], sizeof deep);
        for (int i = 0; i < first; ++i) {
            for (int k = 0; k < second / 8; ++k) {
                deep[k] += realsAt(inner[stack][i] + 8 * k) * ramp[i];
                other[k] += realsAt(inner[stack][first + i] + 8 * k) * bend[i];
            }
        }

        Real sum = {};
        for (int k = 0; k < second / 8; ++k) sum += capped(deep[k] + other[k]) * realsAt(outer[stack] + 8 * k);
        return outerBias[stack] + total(sum);
    }

    int score(const Board& board, int ply) {
        const Spot& spot = follow(board, ply);
        const int men = std::popcount(board.occupied());
        const int stack = std::min((men - 1) / 4, stacks - 1);

        Lit lit;
        squeeze(spot.sum[board.turn], lit, 0);
        squeeze(spot.sum[!board.turn], lit, half);

        alignas(32) int totals[first];
        gather(lit, stack, totals);
        return int(finish(totals, stack) * 400);
    }
};

Brain brain;
