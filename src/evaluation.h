#pragma once

#include "polisher.h"

struct Evaluation {
    const Board& board;
    const Bitboard all;
    Score totals[2];
    int danger[2] = {};
    Bitboard army[2] = {}, attacks[2] = {}, attacksTwice[2] = {}, minorAttacks[2] = {}, rookAttacksOf[2] = {}, queenAttacks[2] = {};
    Bitboard pawnControl[2] = {}, bishopReach[2] = {}, knightReach[2] = {};
    Bitboard passed = 0;
    Score passes[2], aims[2], grips[2], forces[2];
    int hunters[2] = {};
    Bitboard pinned[2] = {}, veils[2] = {};

    explicit Evaluation(const Board& position) : board(position), all(position.occupied()) {
        for (Color color : {White, Black}) {
            const int king = board.king(color);
            pawnControl[color] = pawnControlOf(color, board.of(color, Pawn));
            army[color] = pawnControl[color];
            attacks[color] = kingAttacks[king] | pawnControl[color];
            attacksTwice[color] = kingAttacks[king] & pawnControl[color];
        }
    }

    void add(Color us, int term, int count = 1) {
        totals[us] += weights[term] * count;
    }

    void endanger(Color us, int term, int count = 1) {
        danger[us] += dangerWeights[term] * count;
    }

    template <Color us, Piece piece>
    void pieces() {
        constexpr Color them = !us;
        const Bitboard ownPawns = board.of(us, Pawn);
        const Bitboard stuck = ownPawns & forwardOne(them, all | pawnControl[them]);
        const Bitboard useful = ~(pawnControl[them] | stuck);
        const int enemyKing = board.king(them);

        const int row = piece - Knight;
        Bitboard through = all;
        if (piece == Bishop) through ^= board.of(us, Queen);
        if (piece == Rook) through ^= board.of(us, Queen) | board.of(us, Rook);
        Score sum;
        int threat = 0, hunting = 0;
        Bitboard once = attacks[us], twice = attacksTwice[us], own = 0;
        auto menace = [&](int term, int count = 1) { threat += dangerWeights[term] * count; };
        for (Bitboard movers = board.of(us, piece); movers;) {
            const int square = popLowest(movers);
            const Bitboard reach = pieceAttacks(piece, square, through);
            const int room = std::popcount(reach & useful);
            sum += weights[MobilityTerm + row * 28 + room];
            twice |= once & reach;
            once |= reach;
            own |= reach;

            const Bitboard near = reach & kingAttacks[enemyKing], wide = reach & wideRing[enemyKing];
            hunting += near != 0;
            menace(NearDanger, std::popcount(near));
            menace(WideDanger, std::popcount(wide));
        }
        grips[us] += sum;
        totals[us] += weights[PawnCountTerm + row * 9 + std::popcount(ownPawns)] * std::popcount(board.of(us, piece));
        danger[us] += threat + hunting * dangerWeights[AttackerDanger + row];
        hunters[us] += hunting;
        attacks[us] = once;
        attacksTwice[us] = twice;
        army[us] |= own;
        (piece <= Bishop ? minorAttacks : piece == Rook ? rookAttacksOf : queenAttacks)[us] |= own;
        if (piece == Knight) knightReach[us] = own;
        if (piece == Bishop) bishopReach[us] = own;
    }

    template <Color us>
    void pieces() {
        pieces<us, Knight>(), pieces<us, Bishop>(), pieces<us, Rook>(), pieces<us, Queen>();
        if (std::popcount(board.of(us, Bishop)) >= 2) totals[us] += weights[BishopPairTerm];
    }

    void pawns(Color us) {
        const Bitboard own = board.of(us, Pawn), enemy = board.of(!us, Pawn);
        for (Bitboard pawns = own; pawns;) {
            const int square = popLowest(pawns);
            if (passedSpan[us][square] & (enemy | (own & fileA << square % 8))) continue;
            add(us, PassedTerm + relative(us, square) / 8);
            passed |= bit(square);
        }
    }

    template <Color us>
    void passers() {
        constexpr Color them = !us;
        const int forward = us == White ? 8 : -8;
        Score sum;
        auto gain = [&](int term) { sum += weights[term]; };
        for (Bitboard pawns = passed & board.colors[us]; pawns;) {
            const int square = popLowest(pawns), next = square + forward;
            const int rank = relative(us, square) / 8;
            const Bitboard ahead = passedSpan[us][square] & fileA << square % 8;
            if (!(all & bit(next))) gain(PassedFreeTerm + rank);
            if (!(ahead & (attacks[them] | all))) gain(PassedSafeTerm + rank);
            if (rank < 3) continue;
            if (rank >= 5) {
                if (us == board.turn && !((all | attacks[them]) & bit(next))) gain(PushPassedTerm);
            }
            gain(PassedOwnKingTerm + distance(board.king(us), next));
            gain(PassedEnemyKingTerm + distance(board.king(them), next));
        }
        passes[us] += sum;
    }

    void shelter(Color us) {
        const Color them = !us;
        const int king = board.king(us), file = king % 8;
        const Bitboard ownPawns = board.of(us, Pawn), enemyPawns = board.of(them, Pawn);
        for (int near = std::max(file - 1, 0); near <= std::min(file + 1, 7); ++near)
        {
            const Bitboard before = passedSpan[us][king] & fileA << near;
            auto steps = [&](Bitboard set) { return us == White ? lowest(set) / 8 - king / 8 : king / 8 - (63 - std::countl_zero(set)) / 8; };
            const int wall = ownPawns & before ? std::min(steps(ownPawns & before), 4) : 0;
            const int storm = enemyPawns & before ? std::min(steps(enemyPawns & before), 5) : 0;
            if (!wall) endanger(them, ShelterDanger);
            else if (wall > 1) endanger(them, WallDanger + wall - 2);
            if (storm) endanger(them, StormDanger + storm - 1);
        }
    }

    template <Color us>
    void threats() {
        constexpr Color them = !us;
        const Bitboard enemy = board.colors[them] & ~board.of(them, King);
        const Bitboard loose = enemy & attacks[us] & ~attacks[them];
        Score sum;
        const Bitboard officers = enemy & ~board.pieces[Pawn];

        const Bitboard close = kingAttacks[board.king(us)] & ~attacks[them], doubled = attacksTwice[us] & ~pawnControl[them];
        for (Bitboard targets = enemy & attacks[us]; targets;) {
            const int square = popLowest(targets);
            auto on = [&](Bitboard set) { return int(set >> square & 1); };
            const int state = on(pawnControl[us]) + 2 * on(minorAttacks[us]) + 4 * on(rookAttacksOf[us]) + 8 * on(close) + 16 * on(loose) + 32 * on(doubled);
            sum += threatScores[board.squares[square]][state];
        }
        if (us == board.turn) sum += weights[HangingTurnTerm] * std::popcount(officers & (loose | pawnControl[us]));
        for (Bitboard hidden = pinned[them]; hidden;) sum += weights[PinnedTerm + int(board.squares[popLowest(hidden)])];
        aims[us] += sum;
        add(us, TempoTerm, us == board.turn);
    }

    void findPins(Color owner) {
        const int king = board.king(owner);
        for (Bitboard far = board.rays(king, !owner); far;) {
            const Bitboard blockers = between[king][popLowest(far)] & all;
            if (std::popcount(blockers) != 1) continue;
            pinned[owner] |= blockers & board.colors[owner];
            veils[!owner] |= blockers & board.colors[!owner];
        }
    }

    template <Color us>
    void kingDanger() {
        constexpr Color them = !us;
        const int king = board.king(them);
        const Bitboard straight = rookAttacks(king, all), diagonal = bishopAttacks(king, all);
        const Bitboard landing = ~board.colors[us] & ~pawnControl[them];
        const Bitboard backed = landing & attacks[them] & attacksTwice[us] & ~attacksTwice[them];
        const Bitboard checks[] = {knightReach[us] & knightAttacks[king], bishopReach[us] & diagonal, rookAttacksOf[us] & straight,
                                   queenAttacks[us] & (straight | diagonal)};
        for (int row = 0; row < 4; ++row) {
            endanger(us, FreeCheckDanger + row, std::min(std::popcount(checks[row] & landing & ~attacks[them]), 3));
            endanger(us, BackedCheckDanger + row, std::min(std::popcount(checks[row] & backed), 3));
        }
        endanger(us, BareDanger, std::popcount(kingAttacks[king] & attacks[us] & ~army[them]));
        if (!board.of(us, Queen)) endanger(us, NoQueenDanger);
        endanger(us, GuardDanger, std::popcount(kingAttacks[king] & minorAttacks[them]));
        endanger(us, PairDanger, hunters[us] * (hunters[us] - 1) / 2);
        endanger(us, BaseDanger);
        endanger(us, EscapeDanger, std::popcount(kingAttacks[king] & ~board.colors[them] & ~attacks[us]));
        endanger(us, TurnDanger, us == board.turn);
        const Bitboard ring = kingAttacks[king], court = campZone[them][king], officers = ~board.pieces[Pawn] & ~board.pieces[King];
        endanger(us, HostDanger, std::popcount(court & officers & board.colors[us]));
        endanger(us, KeeperDanger, std::popcount(court & officers & board.colors[them]));
        const Bitboard open = ~attacks[us] & ~board.colors[them];
        const Bitboard step = ring & open;
        Bitboard air = step;
        for (Bitboard spots = step; spots;) air |= kingAttacks[popLowest(spots)] & open;
        endanger(us, AirDanger + std::min(std::popcount(air & ~bit(king)) / 3, 3));
        endanger(us, ContactDanger, std::popcount(ring & queenAttacks[us] & attacksTwice[us] & ~army[them] & ~board.colors[us]));
        endanger(us, PressDanger, std::popcount(ring & attacksTwice[us]));
        endanger(us, CastleDanger, bool(board.castling >> (them == White ? 0 : 2) & 3));
        if (const int rank = relative(them, king) / 8) endanger(us, RankDanger + std::min(rank, 3) - 1);
        const Bitboard bishops = board.pieces[Bishop];
        endanger(us, OppositeDanger, std::popcount(bishops) == 2 && std::popcount(bishops & board.colors[us]) == 1 && std::popcount(bishops & darkSquares) == 1);
        const Bitboard heavy = board.colors[us] & (board.pieces[Rook] | board.pieces[Queen]);
        endanger(us, BareFileDanger, std::popcount(heavy & (adjacentFiles[king] | fileA << king % 8) & ~columns(board.of(them, Pawn))));
        const int peril = std::max(danger[us], 0) / 8;
        const int force = peril < dangerKnee ? peril * peril / dangerKnee : 2 * peril - dangerKnee;
        forces[us] = {force, force * dangerEnd / 64};
    }

    int weight(Color color) const {
        int total = 0;
        for (Piece piece : {Knight, Bishop, Rook, Queen}) total += material[piece].end() * std::popcount(board.of(color, piece));
        return total;
    }

    bool cannotWin(Color strong) const {
        const Color weak = !strong;
        const Bitboard pawns = board.of(strong, Pawn), bishops = board.of(strong, Bishop);
        if (board.of(strong, Rook) | board.of(strong, Queen)) return false;
        if (!pawns) {
            const int minors = std::popcount(bishops | board.of(strong, Knight));
            return minors <= 1 || (minors == 2 && !bishops && board.colors[weak] == board.of(weak, King));
        }

        const bool onEdge = !(pawns & ~fileA) || !(pawns & ~(fileA << 7));
        if (!onEdge || board.of(strong, Knight) || board.of(weak, Pawn)) return false;
        const int corner = lowest(pawns) % 8 + (strong == White ? 56 : 0);
        const Bitboard cornerColour = darkSquares & bit(corner) ? darkSquares : ~darkSquares;
        return !(bishops & cornerColour) && distance(board.king(weak), corner) <= 1;
    }

    void structure() {
        const std::uint64_t key = board.pawnKey ^ pieceKeys[White][King][board.king(White)] ^ pieceKeys[Black][King][board.king(Black)];
        PawnEntry& entry = pawnTable[key % std::size(pawnTable)];
        if (entry.key != key) {
            for (Color color : {White, Black}) {
                pawns(color);
                shelter(color);
            }
            entry.key = key;
            entry.passed = passed;
            std::copy_n(totals, 2, entry.totals);
            std::copy_n(danger, 2, entry.danger);
            return;
        }
        passed = entry.passed;
        std::copy_n(entry.totals, 2, totals);
        std::copy_n(entry.danger, 2, danger);
    }

    int run() {
        structure();
        for (Color color : {White, Black}) findPins(color);
        pieces<White>(), pieces<Black>();
        passers<White>(), threats<White>();
        passers<Black>(), threats<Black>();
        kingDanger<White>(), kingDanger<Black>();
        const Score base = totals[White] - totals[Black];
        const Score lead = base + (passes[White] - passes[Black]) + (aims[White] - aims[Black]) + (grips[White] - grips[Black]) + (forces[White] - forces[Black]);
        WideScore placed;
        int phase = 0;
        for (Bitboard men = all; men;) {
            const int square = popLowest(men);
            const Piece piece = board.squares[square];
            placed += placement[board.colors[White] & bit(square) ? White : Black][piece][square];
            phase += phaseWeight[piece];
        }
        const int middleScore = lead.middle() + placed.middle();
        int end = lead.end() + placed.end();
        const Color strong = end > 0 ? White : Black, weak = !strong;
        int scale = 64;
        const Bitboard strongPawns = board.of(strong, Pawn), bishops = board.pieces[Bishop];
        const bool bare = board.colors[weak] == board.of(weak, King);
        if (cannotWin(strong)) scale = 0;
        else if (bare && weight(strong) > material[Bishop].end()) {
            const int king = board.king(weak), other = board.king(strong);
            const int file = std::min(king % 8, 7 - king % 8), rank = std::min(king / 8, 7 - king / 8);
            int corner = file + rank;
            if (weight(strong) <= material[Knight].end() + material[Bishop].end() && board.of(strong, Knight) && !strongPawns) {
                const bool dark = bishops & darkSquares;
                corner = std::min(distance(king, dark ? 0 : 7), distance(king, dark ? 63 : 56)) * 2;
            }
            const int drive = 400 + 15 * (6 - corner) + 8 * (7 - distance(king, other));
            end += strong == White ? drive : -drive;
        }
        else if (!strongPawns) scale = std::clamp((weight(strong) - weight(weak)) / 6 - 30, 6, 64);
        else {
            const int files = std::popcount(columns(strongPawns) & 0xFF);
            scale = std::min(64, 42 + 4 * files + 3 * std::popcount(passed & strongPawns));
            const bool opposite = std::popcount(bishops & board.colors[White]) == 1 && std::popcount(bishops & board.colors[Black]) == 1
                               && std::popcount(bishops & darkSquares) == 1;
            if (opposite) scale -= board.pieces[Knight] | board.pieces[Rook] | board.pieces[Queen] ? 8 : 26;
        }
        if (!scale) return 0;
        const int late = scale;
        end = end * scale / 64;

        const int middle = std::min(phase, fullPhase);
        int total = (middleScore * middle + end * (fullPhase - middle)) / fullPhase;
        const Color us = board.turn, them = !us;
        core = us == White ? total : -total;
        lone = bare;
        if (lone) return core;
        using Whole [[gnu::vector_size(32)]] = std::int32_t;
        using Real [[gnu::vector_size(32)]] = float;
        const Score mine[] = {grips[us], grips[them], passes[us], passes[them], aims[us], aims[them], forces[us], forces[them]};
        const float early = float(middle) / (200 * fullPhase), final = float((fullPhase - middle) * late) / (200 * 64 * fullPhase), sign = us == White ? 1 : -1;
        Whole packed;
        std::memcpy(&packed, mine, sizeof packed);
        const Whole ends = packed << 16 >> 16, middles = (packed - ends) >> 16;
        const Real mixed = __builtin_convertvector(middles, Real) * early + __builtin_convertvector(ends, Real) * final;
        std::memcpy(hints, &mixed, sizeof mixed);
        hints[8] = sign * (float(base.middle() + placed.middle()) * early + float(base.end() + placed.end()) * final);
        hints[9] = early * 200;
        hints[10] = final * 200;
        hints[11] = float(core) / 200;
        for (float& hint : hints) hint = std::min(std::max(hint, -4.f), 4.f);
        return core + polisher.score(board, hints);
    }

    int core = 0;
    bool lone = false;
    alignas(32) float hints[12] = {};
};
