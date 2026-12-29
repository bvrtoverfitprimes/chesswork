#pragma once

#include "evaluation.h"

alignas(64) constexpr unsigned char endgameFile[] = {
#embed "../networks/endgame.net"
};

struct EndgameNet {
    static constexpr int width = 64, middle = 32, types = 16;
    static constexpr int touchInputs = 12 * 4 * 64, offsetInputs = 12 * 15 * 15;
    static constexpr int inputs = touchInputs + 2 * offsetInputs;

    struct Verdict {
        float lead, away;
    };

    struct Tail {
        std::int16_t start[width];
        float bias[types][middle];
        float outer[types][middle][4];
        float outerBias[types][4];
    };

    static constexpr std::size_t tableSize = std::size_t(2) * inputs * width, innerSize = std::size_t(types) * middle * 2 * width;
    static_assert(sizeof endgameFile == tableSize + innerSize + sizeof(Tail));

    const std::int8_t* table = reinterpret_cast<const std::int8_t*>(endgameFile);
    std::int16_t inner[types][middle][2 * width];
    Tail tail;

    EndgameNet() {
        std::copy_n(table + tableSize, innerSize, &inner[0][0][0]);
        std::memcpy(&tail, endgameFile + tableSize + innerSize, sizeof tail);
    }

    static int typeOf(const Board& board) {
        const Bitboard* all = board.pieces;
        const Bitboard minors = all[Knight] | all[Bishop];
        auto shared = [&](Bitboard set) { return set & board.colors[White] && set & board.colors[Black]; };
        const bool bare = std::popcount(board.colors[White]) == 1 || std::popcount(board.colors[Black]) == 1;
        if (all[Pawn]) {
            if (all[Queen]) return shared(all[Queen]) ? 9 : 10;
            if (all[Rook]) return shared(all[Rook]) ? 11 : 12;
            const Bitboard owner = board.colors[all[Knight] & board.colors[White] ? White : Black];
            if (!all[Bishop] && std::popcount(all[Knight]) == 2 && !shared(all[Knight]) && !(all[Pawn] & owner)) return 4;
            return shared(minors) ? 13 : minors ? 14 : 15;
        }
        if (all[Queen]) {
            if (all[Rook] && !bare && std::popcount(board.occupied()) == 4) return 2;
            return shared(all[Queen]) ? 6 : bare ? 5 : 7;
        }
        if (all[Rook]) return bare ? 5 : 8;
        if (!bare) return 3;
        return std::popcount(all[Knight]) == 1 && std::popcount(all[Bishop]) == 1 ? 0 : 1;
    }

    void view(const Board& board, Color us, const Bitboard* attacks, std::int16_t* out) const {
        const bool free = !board.pieces[Pawn];
        const int king = board.king(us) ^ (us == White ? 0 : 56);
        const int flip = (us == White ? 0 : 56) ^ (king % 8 > 3 ? 7 : 0) ^ (free && king / 8 > 3 ? 56 : 0);
        const int turned = board.king(us) ^ flip;
        const bool swap = free && turned / 8 > turned % 8;
        auto place = [&](int square) {
            square ^= flip;
            return swap ? square % 8 * 8 + square / 8 : square;
        };
        const int own = place(board.king(us)), enemy = place(board.king(!us));
        const std::int8_t* rows = table + (free ? inputs * width : 0);
        auto take = [&](int input) {
            const std::int8_t* row = rows + input * width;
            for (int i = 0; i < width; ++i) out[i] += row[i];
        };

        std::copy_n(tail.start, width, out);
        for (Color side : {us, !us})
            for (Bitboard men = board.colors[side]; men;) {
                const int from = popLowest(men), square = place(from), code = board.squares[from] + (side == us ? 0 : 6);
                const int touched = int(attacks[!side] >> from & 1) + 2 * int(attacks[side] >> from & 1);
                auto offset = [&](int other) { return code * 225 + (square / 8 - other / 8 + 7) * 15 + square % 8 - other % 8 + 7; };
                take((code * 4 + touched) * 64 + square);
                take(touchInputs + offset(enemy));
                take(touchInputs + offsetInputs + offset(own));
            }
        for (int i = 0; i < width; ++i) out[i] = std::clamp<std::int16_t>(out[i], 0, 127);
    }

    Verdict judge(const Board& board, const Bitboard* attacks) const {
        std::int16_t views[2 * width];
        view(board, board.turn, attacks, views);
        view(board, !board.turn, attacks, views + width);
        const int type = typeOf(board);
        float out[4];
        std::copy_n(tail.outerBias[type], 4, out);
        for (int j = 0; j < middle; ++j) {
            int sum = 0;
            for (int i = 0; i < 2 * width; ++i) sum += inner[type][j][i] * views[i];
            const float value = std::clamp(float(sum) / (127 * 64) + tail.bias[type][j], 0.0f, 1.0f);
            for (int k = 0; k < 4; ++k) out[k] += value * tail.outer[type][j][k];
        }
        const float loss = std::exp(out[0] - out[1]), win = std::exp(out[2] - out[1]);
        return {(win - loss) / (1 + win + loss), out[3]};
    }
};

const EndgameNet endgameNet;
constexpr int netMen = 7, exactMen = 5, winning = 1500;

bool settled(const Board& board, int score) {
    return std::abs(score) >= winning && std::popcount(board.occupied()) <= exactMen;
}

int endgameScore(const Board& board, const Bitboard* attacks, int score) {
    const auto [lead, away] = endgameNet.judge(board, attacks);
    const float sure = std::abs(lead);
    const float gentle = lead * 150 + ((score > 0) == (lead > 0) ? score * sure : 0);
    if (std::popcount(board.occupied()) > exactMen || sure <= 0.97f) return int(gentle);

    int left = 4 * std::popcount(board.occupied() & ~board.pieces[Pawn] & ~board.pieces[King]);
    for (Bitboard pawns = board.pieces[Pawn]; pawns;) {
        const int square = popLowest(pawns);
        left += 5 + (board.colors[White] & bit(square) ? 7 - square / 8 : square / 8);
    }
    const float trust = std::min((sure - 0.97f) * 100, 1.0f);
    const float plies = std::expm1(std::clamp(away, 0.0f, 1.05f) * std::log(101.0f));
    return int(gentle * (1 - trust) + trust * lead * (winning + 15 * (100 - plies) + 300 * (33 - left)));
}
