#pragma once

#include "terms.h"

#ifdef __wasm_simd128__
#include <wasm_simd128.h>
#endif

alignas(64) constexpr unsigned char polishFile[] = {
#embed "../networks/polish.net"
};

struct Polisher {
    static constexpr int width = 128, hidden = 16, hintCount = 12, buckets = 8;

    struct View {
        alignas(32) std::int16_t sum[width];
        Bitboard sets[8];
        std::uint8_t codes[64];
    };

    using Lane [[gnu::vector_size(32), gnu::may_alias]] = std::int16_t;
    static constexpr int lanes = width / 16;

    alignas(32) std::int16_t features[13 * 64][width];
    alignas(32) std::int8_t dense[2 * width / 4][hidden][4];
    alignas(32) float hintWeights[hintCount][hidden], bias[hidden], outer[buckets][hidden];
    float outerBias[buckets];
    View views[2][2];

    void init() {
        const unsigned char* from = polishFile;
        auto take = [&](void* to, std::size_t size) { std::memcpy(to, from, size), from += size; };
        std::int16_t start[width];
        take(start, sizeof start), take(features, sizeof features * 12 / 13);
        for (int row = 0; row < hidden; ++row)
            for (int i = 0; i < 2 * width; ++i) take(&dense[i / 4][row][i % 4], 1);
        take(hintWeights, sizeof hintWeights);
        take(bias, sizeof bias), take(outer, sizeof outer), take(outerBias, sizeof outerBias);
        for (auto& side : views) for (View& view : side) {
            std::copy_n(start, width, view.sum);
            std::memset(view.sets, 0, sizeof view.sets);
            std::fill_n(view.codes, 64, std::uint8_t(12));
        }
    }

    const std::int16_t* look(const Board& board, Color us) {
        const bool turned = board.king(us) % 8 > 3;
        View& view = views[us][turned];
        const int flip = (us == White ? 0 : 56) ^ (turned ? 7 : 0);
        Bitboard changed = 0;
        for (int i = 0; i < 6; ++i) changed |= view.sets[i] ^ board.pieces[i];
        for (int i = 0; i < 2; ++i) changed |= view.sets[6 + i] ^ board.colors[i];
        if (!changed) return view.sum;
        std::copy_n(board.pieces, 6, view.sets);
        std::copy_n(board.colors, 2, view.sets + 6);
        Lane* const stored = reinterpret_cast<Lane*>(view.sum);
        Lane sum[lanes];
        for (int i = 0; i < lanes; ++i) sum[i] = stored[i];
        do {
            const int square = popLowest(changed), seat = square ^ flip, old = view.codes[square];
            const int piece = board.squares[square];
            const int code = piece == Empty ? 12 : piece + 6 * !(board.colors[us] & bit(square));
            const Lane* gone = reinterpret_cast<const Lane*>(features[old * 64 + seat]);
            const Lane* come = reinterpret_cast<const Lane*>(features[code * 64 + seat]);
            for (int i = 0; i < lanes; ++i) sum[i] += come[i] - gone[i];
            view.codes[square] = std::uint8_t(code);
        } while (changed);
        for (int i = 0; i < lanes; ++i) stored[i] = sum[i];
        return view.sum;
    }

    alignas(32) static constexpr float doubtIn[28][16] = {
        {0.40137f, 1.0702f, 0.35927f, -0.23871f, -1.1697f, 0.25522f, -1.2419f, -1.395f, 0.60255f, -1.0731f, -0.34354f, 0.69511f, -0.58972f, -2.3055f, 0.20842f, -0.91119f},
        {-0.72367f, -0.69364f, -1.1515f, -0.34278f, 0.011677f, -1.7547f, -0.58569f, -0.32437f, -0.76388f, 1.676f, 0.38399f, -0.69494f, -0.43222f, -1.1952f, -0.3836f, -0.43972f},
        {-0.12228f, -0.26364f, 0.35306f, -1.2574f, -0.36046f, 1.757f, -1.5685f, 0.82832f, 1.0296f, 0.24939f, -0.29902f, -0.10015f, -0.50823f, 1.0719f, 1.3743f, 0.78239f},
        {0.11501f, 2.7311f, -0.77138f, -0.83669f, 0.29398f, -0.11709f, -0.64974f, -1.294f, 0.17993f, 0.27852f, 0.14004f, 1.4487f, 2.2472f, -0.88643f, -0.38757f, -1.2973f},
        {0.11282f, -1.4434f, 0.67425f, 0.23673f, 0.51314f, 1.8874f, 1.2513f, 2.7701f, -3.2612f, 0.37439f, -0.575f, -1.7202f, -3.2023f, 4.575f, 1.2656f, 2.0305f},
        {0.26648f, 0.33623f, -1.2829f, 0.47587f, 1.7571f, -0.59739f, -2.1308f, 0.77731f, 1.8358f, -0.23902f, 2.1188f, 0.60569f, -0.74247f, -1.2849f, -0.27404f, 0.93013f},
        {-0.72128f, -0.855f, 0.98756f, 1.4109f, -1.0228f, -0.24357f, 0.42959f, -0.84449f, -1.7881f, -1.4175f, -1.408f, -1.1415f, 2.1555f, 0.11563f, -0.59096f, -1.2795f},
        {-0.41287f, -1.4534f, 1.5609f, 0.43889f, 0.781f, 0.50464f, -1.2138f, -0.93812f, -0.58802f, -0.33197f, -0.64175f, -1.0675f, -1.0756f, 1.5862f, 0.13307f, -0.50521f},
        {1.2391f, 1.0491f, 0.68357f, 0.13616f, 2.8687f, 1.8246f, -0.10556f, 0.4022f, -3.1948f, -0.19668f, -2.3852f, 1.0932f, -0.77339f, 0.74414f, 2.0503f, 2.1413f},
        {0.29256f, -1.0144f, 0.4832f, 0.6524f, -1.0681f, 0.33702f, -0.052956f, -0.8077f, 1.503f, -0.23008f, -0.20715f, -0.96497f, -0.32545f, -2.4052f, 0.044083f, -0.45473f},
        {-1.0765f, -0.0053106f, 0.061183f, -0.53262f, -0.70673f, -0.044765f, 0.49841f, -0.45832f, 0.035389f, 0.19412f, -0.48772f, -0.079948f, -0.4273f, -0.0084273f, -0.047234f, -0.46158f},
        {-0.84478f, 1.9804f, -1.2253f, -0.12345f, -0.14523f, -0.58959f, 0.1108f, -1.3288f, -0.29423f, 0.081979f, -0.46258f, 1.3372f, -1.494f, -1.1347f, -0.50027f, -1.0447f},
        {0.51318f, -1.021f, 8.4637f, -0.89771f, 0.059703f, 1.6124f, 1.3321f, -2.7294f, -2.9163f, -1.1601f, -1.265f, -5.74f, 3.8607f, -0.091556f, -0.48509f, -0.20967f},
        {1.0996f, 1.1286f, -0.39456f, 0.43532f, 0.25879f, -0.24786f, 0.82563f, -0.66484f, 1.6059f, 0.28531f, 1.0435f, 0.84724f, -0.5542f, 0.41684f, -0.46777f, -0.23198f},
        {-0.35306f, -1.0672f, 0.55093f, 0.048368f, -0.29822f, 0.66334f, -0.60506f, 0.22095f, 0.30793f, -0.23067f, -0.76628f, -0.60395f, 0.26236f, -0.97637f, 0.54346f, 0.55518f},
        {-1.2815f, 1.4475f, -0.47717f, 0.58613f, 0.37392f, -0.13224f, 0.11703f, -0.64912f, -1.3142f, -0.39485f, 0.34362f, 1.3351f, 0.81054f, -0.029815f, 0.092852f, -1.4409f},
        {1.4801f, -1.162f, 0.19999f, -2.254f, -0.1108f, -0.0099806f, 0.21111f, 0.91571f, 0.81925f, -0.99509f, -0.36687f, -0.83166f, 0.17253f, -0.52512f, 0.88959f, 2.5201f},
        {1.8864f, 0.41462f, -0.96955f, -1.9449f, 1.6587f, -0.083788f, 0.72108f, 1.2266f, 1.3741f, 0.40547f, 0.41664f, 0.69357f, -0.83637f, 0.41035f, -0.034108f, 1.5655f},
        {-0.67849f, 0.23285f, 1.0882f, 0.30952f, -0.059784f, 1.0567f, 0.41073f, 0.52026f, -4.0886f, -1.1953f, -1.7708f, -0.60722f, -1.864f, 5.3089f, 1.534f, -0.084234f},
        {-1.0057f, 1.5381f, 0.46842f, 0.16012f, 1.4307f, 0.58477f, -2.7662f, -0.6102f, 2.1901f, -0.29388f, 0.82175f, 0.69113f, -0.30135f, -4.0617f, -1.127f, 0.18633f},
        {-0.98171f, -0.7167f, 1.3275f, 0.3353f, -1.7726f, 0.17648f, 2.0807f, -1.7381f, -0.0035459f, -1.1743f, 0.22955f, -1.4106f, -1.1819f, 1.4615f, 0.34355f, -1.8859f},
        {-0.37882f, 0.16453f, 0.2102f, 0.24307f, 1.4537f, 0.056083f, -1.5297f, 0.21015f, 1.1263f, -0.35088f, 0.74442f, 0.43316f, 2.3803f, -0.14301f, -0.60483f, 0.034832f},
        {-0.95045f, -1.4537f, 1.4579f, 1.0304f, -1.1536f, -0.85673f, 1.1573f, -0.5901f, 0.2522f, -2.1282f, -1.1529f, -1.4216f, 1.5145f, -0.94021f, 0.26984f, 0.15972f},
        {-3.6606f, 0.38105f, -0.64f, 0.334f, -5.9831f, -0.26682f, -0.53426f, -0.59103f, 0.90178f, -0.62651f, 0.47952f, -0.13024f, -0.14497f, 0.61307f, -2.0534f, -1.9038f},
        {-0.020846f, -0.47824f, 0.14169f, 0.031309f, -0.54547f, 0.31695f, 0.086862f, -0.0079075f, 0.12927f, -0.35295f, -0.37234f, -0.55922f, -0.21768f, -0.04325f, 0.839f, 0.76127f},
        {1.2179f, 0.088918f, 0.064573f, -2.2232f, 0.77736f, -1.0391f, -1.1434f, -3.3206f, -1.5463f, -0.42763f, -3.2654f, 3.2804f, -1.9005f, -0.87255f, 3.117f, -0.52018f},
        {-3.0113f, 0.61674f, 1.2958f, 1.6885f, 0.90166f, -0.84804f, -0.53514f, 0.2185f, 0.75263f, -1.4183f, 0.72106f, 1.9046f, 1.5522f, 1.0683f, 1.5134f, 0.056025f},
        {0.48976f, -0.74745f, 0.58321f, -0.046626f, -0.076781f, 0.90032f, -0.28058f, 0.42577f, 0.18539f, 0.29202f, -0.38676f, -0.36354f, -0.45463f, -0.19506f, 0.0034125f, -0.27525f}};
    alignas(32) static constexpr float doubtBias[16] = {-0.16006f, 0.54566f, -0.21635f, -0.50654f, -2.5873f, 0.073483f, 1.3594f, 0.94476f, 0.82414f, 1.1517f, 1.8525f, -1.9305f, 4.3405f, -1.6837f, -4.2486f, -2.0994f};
    alignas(32) static constexpr float doubtOut[2][16] = {{-6.4598f, 23.308f, -10.318f, 22.667f, -12.386f, 8.4121f, 14.179f, -18.767f, -3.8478f, -15.609f, 10.322f, -34.149f, 14.139f, 8.5695f, -7.4133f, 17.482f},
        {21.663f, -6.0539f, 8.6074f, 32.964f, 9.8374f, 23.679f, 6.1094f, 4.6367f, 13.329f, -13.976f, -10.804f, 8.1425f, -2.0792f, 8.1129f, -31.884f, -17.065f}};
    static constexpr float doubtBase[2] = {60.3f, 53.593f};
    static constexpr float doubtMean[2] = {45.182f, 44.848f};

    float misses[2] = {doubtMean[0], doubtMean[1]};

    int score(const Board& board, const float* hints) {
        alignas(32) std::uint8_t lit[2 * width];
        const Color us = board.turn;
        for (int side : {0, 1}) {
            const std::int16_t* sum = look(board, side ? !us : us);
            std::uint8_t* out = lit + side * width;
#ifdef __AVX2__
            for (int i = 0; i < width; i += 32) {
                const __m256i low = _mm256_load_si256(reinterpret_cast<const __m256i*>(sum + i)), high = _mm256_load_si256(reinterpret_cast<const __m256i*>(sum + i + 16));
                const __m256i top = _mm256_set1_epi16(255), none = _mm256_setzero_si256();
                const __m256i a = _mm256_max_epi16(_mm256_min_epi16(low, top), none), b = _mm256_max_epi16(_mm256_min_epi16(high, top), none);
                const __m256i packed = _mm256_packus_epi16(_mm256_srli_epi16(_mm256_mullo_epi16(a, a), 9), _mm256_srli_epi16(_mm256_mullo_epi16(b, b), 9));
                _mm256_store_si256(reinterpret_cast<__m256i*>(out + i), _mm256_permute4x64_epi64(packed, 0xD8));
            }
#else
            for (int i = 0; i < width; ++i) {
                const std::uint16_t value = std::uint16_t(std::clamp<std::int16_t>(sum[i], 0, 255));
                out[i] = std::uint8_t(std::uint16_t(value * value) >> 9);
            }
#endif
        }
        alignas(32) float deep[hidden];
#ifdef __AVX2__
        __m256i low = _mm256_setzero_si256(), high = low;
        const __m256i ones = _mm256_set1_epi16(1);
        for (int i = 0; i < 2 * width; i += 32)
            for (int live = _mm256_movemask_ps(_mm256_castsi256_ps(_mm256_cmpgt_epi32(_mm256_load_si256(reinterpret_cast<const __m256i*>(lit + i)), _mm256_setzero_si256()))); live; live &= live - 1) {
                const int group = i / 4 + std::countr_zero(unsigned(live));
                int four;
                std::memcpy(&four, lit + group * 4, 4);
                const __m256i input = _mm256_set1_epi32(four), *weights = reinterpret_cast<const __m256i*>(dense[group]);
                low = _mm256_add_epi32(low, _mm256_madd_epi16(_mm256_maddubs_epi16(input, weights[0]), ones));
                high = _mm256_add_epi32(high, _mm256_madd_epi16(_mm256_maddubs_epi16(input, weights[1]), ones));
            }
        const __m256 step = _mm256_set1_ps(512.f / (255 * 255 * 64));
        __m256 first = _mm256_add_ps(_mm256_mul_ps(_mm256_cvtepi32_ps(low), step), _mm256_load_ps(bias));
        __m256 second = _mm256_add_ps(_mm256_mul_ps(_mm256_cvtepi32_ps(high), step), _mm256_load_ps(bias + 8));
        for (int hint = 0; hint < hintCount; ++hint) {
            const __m256 value = _mm256_broadcast_ss(hints + hint);
            first = _mm256_add_ps(first, _mm256_mul_ps(value, _mm256_load_ps(hintWeights[hint])));
            second = _mm256_add_ps(second, _mm256_mul_ps(value, _mm256_load_ps(hintWeights[hint] + 8)));
        }
        _mm256_store_ps(deep, first);
        _mm256_store_ps(deep + 8, second);
#else
        int totals[hidden] = {};
#ifdef __wasm_simd128__
        v128_t sums[hidden / 4] = {};
        for (int group = 0; group < 2 * width / 4; ++group) {
            int four;
            std::memcpy(&four, lit + group * 4, 4);
            if (!four) continue;
            const v128_t input = wasm_u16x8_extend_low_u8x16(wasm_i32x4_splat(four));
            for (int part = 0; part < hidden / 4; ++part) {
                const v128_t scales = wasm_v128_load(dense[group][4 * part]);
                const v128_t low = wasm_i32x4_dot_i16x8(input, wasm_i16x8_extend_low_i8x16(scales));
                const v128_t high = wasm_i32x4_dot_i16x8(input, wasm_i16x8_extend_high_i8x16(scales));
                sums[part] = wasm_i32x4_add(sums[part], wasm_i32x4_add(wasm_i32x4_shuffle(low, high, 0, 2, 4, 6), wasm_i32x4_shuffle(low, high, 1, 3, 5, 7)));
            }
        }
        std::memcpy(totals, sums, sizeof totals);
#else
        for (int i = 0; i < 2 * width; ++i)
            for (int row = 0; row < hidden; ++row) totals[row] += lit[i] * dense[i / 4][row][i % 4];
#endif
        for (int row = 0; row < hidden; ++row) {
            const int total = totals[row];
            deep[row] = float(total) * (512.f / (255 * 255 * 64)) + bias[row];
            for (int hint = 0; hint < hintCount; ++hint) deep[row] += hints[hint] * hintWeights[hint][row];
        }
#endif
        const int bucket = std::min((std::popcount(board.occupied()) - 1) / 4, buckets - 1);
        using Wide [[gnu::vector_size(32)]] = float;
        Wide parts = {};
        for (int half = 0; half < hidden; half += 8) {
            Wide value, scale;
            std::memcpy(&value, deep + half, sizeof value);
            std::memcpy(&scale, outer[bucket] + half, sizeof scale);
            const Wide floor = value > 0.f ? value : Wide{};
            parts += ((floor < 1.f ? floor : Wide{} + 1.f) + value * .01f) * scale;
        }
        Wide inputs[hidden / 8 + 2] = {}, lower[2], upper[2];
        std::memcpy(inputs, deep, sizeof deep);
        for (int half = 0; half < hidden / 8; ++half) {
            const Wide value = inputs[half], floor = value > 0.f ? value : Wide{};
            inputs[half] = (floor < 1.f ? floor : Wide{} + 1.f) + value * .01f;
        }
        std::memcpy(inputs + hidden / 8, hints, 12 * sizeof(float));
        const float* const given = reinterpret_cast<const float*>(inputs);
        const Wide* const rows = reinterpret_cast<const Wide*>(doubtIn);
        const Wide* const starts = reinterpret_cast<const Wide*>(doubtBias);
        const Wide* const ends = reinterpret_cast<const Wide*>(doubtOut);
        lower[0] = starts[0], upper[0] = starts[1], lower[1] = upper[1] = Wide{};
        for (int row = 0; row < hidden + 12; row += 2)
            for (int step : {0, 1}) {
                lower[step] += rows[2 * (row + step)] * given[row + step];
                upper[step] += rows[2 * (row + step) + 1] * given[row + step];
            }
        const Wide left = lower[0] + lower[1], right = upper[0] + upper[1];
        for (int side : {0, 1}) {
            const Wide sum = (left > 0.f ? left : Wide{}) * ends[2 * side] + (right > 0.f ? right : Wide{}) * ends[2 * side + 1];
            misses[side] = doubtBase[side] + sum[0] + sum[1] + sum[2] + sum[3] + sum[4] + sum[5] + sum[6] + sum[7];
        }
        float result = outerBias[bucket];
        for (int i = 0; i < 8; ++i) result += parts[i];
        return int(result * 400);
    }
};

Polisher polisher;
