#pragma once

#include <algorithm>
#include <array>
#include <bit>
#include <cctype>
#include <cstdint>
#include <initializer_list>
#include <random>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

#ifdef __BMI2__
#include <immintrin.h>
#endif

using Bitboard = std::uint64_t;

enum Color : std::uint8_t { White, Black };
enum Piece : std::uint8_t { Pawn, Knight, Bishop, Rook, Queen, King, Empty };

constexpr Color operator!(Color color) { return color == White ? Black : White; }
constexpr Bitboard bit(int square) { return 1ULL << square; }
constexpr int lowest(Bitboard b) { return std::countr_zero(b); }

inline int popLowest(Bitboard& b) {
    int square = lowest(b);
    b &= b - 1;
    return square;
}

#ifdef __BMI2__

using Reach = std::uint16_t;

struct Magic {
    Bitboard mask, rays, factor;
    Reach* table;
    int shift;

    Reach& slot(Bitboard occupied) const { return table[_pext_u64(occupied, mask)]; }
    Reach pack(Bitboard attacks) const { return Reach(_pext_u64(attacks, rays)); }
    Bitboard operator[](Bitboard occupied) const { return _pdep_u64(slot(occupied), rays); }
};

#else

using Reach = Bitboard;

struct Magic {
    Bitboard mask, rays, factor;
    Reach* table;
    int shift;

    Reach& slot(Bitboard occupied) const { return table[(occupied & mask) * factor >> shift]; }
    Reach pack(Bitboard attacks) const { return attacks; }
    Bitboard operator[](Bitboard occupied) const { return slot(occupied); }
};

#endif

inline Magic rookMagics[64], bishopMagics[64];
inline Reach rookTable[102400], bishopTable[5248];
inline Bitboard pawnAttacks[2][64], knightAttacks[64], kingAttacks[64];
inline Bitboard between[64][64], line[64][64];
inline std::uint64_t pieceKeys[2][6][64], castlingKeys[16], enPassantKeys[65], turnKey;

inline Bitboard rookAttacks(int square, Bitboard occupied) { return rookMagics[square][occupied]; }
inline Bitboard bishopAttacks(int square, Bitboard occupied) { return bishopMagics[square][occupied]; }

inline Bitboard pieceAttacks(Piece piece, int square, Bitboard occupied) {
    switch (piece) {
        case Knight: return knightAttacks[square];
        case Bishop: return bishopAttacks(square, occupied);
        case Rook: return rookAttacks(square, occupied);
        case Queen: return bishopAttacks(square, occupied) | rookAttacks(square, occupied);
        default: return kingAttacks[square];
    }
}

namespace setup {

struct Step { int file, rank; };
struct Entry { Bitboard blockers, attacks; };
using Steps = std::initializer_list<Step>;

constexpr Steps rookSteps = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
constexpr Steps bishopSteps = {{1, 1}, {1, -1}, {-1, 1}, {-1, -1}};
constexpr Steps knightSteps = {{1, 2}, {2, 1}, {2, -1}, {1, -2}, {-1, -2}, {-2, -1}, {-2, 1}, {-1, 2}};

inline bool onBoard(int file, int rank) { return file >= 0 && file < 8 && rank >= 0 && rank < 8; }

inline Bitboard leap(int square, Steps steps) {
    Bitboard attacks = 0;
    for (auto [df, dr] : steps) {
        int file = square % 8 + df, rank = square / 8 + dr;
        if (onBoard(file, rank)) attacks |= bit(rank * 8 + file);
    }
    return attacks;
}

inline Bitboard slide(int square, Bitboard occupied, Steps steps) {
    Bitboard attacks = 0;
    for (auto [df, dr] : steps) {
        int file = square % 8 + df, rank = square / 8 + dr;
        for (; onBoard(file, rank); file += df, rank += dr) {
            attacks |= bit(rank * 8 + file);
            if (occupied & bit(rank * 8 + file)) break;
        }
    }
    return attacks;
}

inline Bitboard blockerMask(int square, Steps steps) {
    Bitboard mask = 0;
    for (auto [df, dr] : steps) {
        int file = square % 8 + df, rank = square / 8 + dr;
        for (; onBoard(file + df, rank + dr); file += df, rank += dr) mask |= bit(rank * 8 + file);
    }
    return mask;
}

inline bool fillTable(const Magic& magic, const std::vector<Entry>& entries) {
    std::fill_n(magic.table, entries.size(), 0);
    for (auto [blockers, attacks] : entries) {
        Reach& slot = magic.slot(blockers);
        if (slot && slot != magic.pack(attacks)) return false;
        slot = magic.pack(attacks);
    }
    return true;
}

inline void initMagics(Magic (&magics)[64], Reach* table, Steps steps) {
    std::mt19937_64 random(2026);
    for (int square = 0; square < 64; ++square) {
        Magic& magic = magics[square];
        magic.mask = blockerMask(square, steps);
        magic.rays = slide(square, 0, steps);
        magic.shift = 64 - std::popcount(magic.mask);
        magic.table = table;

        std::vector<Entry> entries;
        Bitboard blockers = 0;
        do {
            entries.push_back({blockers, slide(square, blockers, steps)});
            blockers = (blockers - magic.mask) & magic.mask;
        } while (blockers);

        do magic.factor = random() & random() & random();
        while (!fillTable(magic, entries));
        table += entries.size();
    }
}

inline void initKeys() {
    std::mt19937_64 random(64);
    for (auto& color : pieceKeys)
        for (auto& piece : color)
            for (auto& key : piece) key = random();
    for (auto& key : castlingKeys) key = random();
    for (int square = 0; square < 64; ++square) enPassantKeys[square] = random();
    turnKey = random();
}

}

inline Bitboard straightRays[64], diagonalRays[64];

inline void initBoard() {
    using namespace setup;
    initKeys();
    initMagics(rookMagics, rookTable, rookSteps);
    initMagics(bishopMagics, bishopTable, bishopSteps);

    for (int a = 0; a < 64; ++a) {
        pawnAttacks[White][a] = leap(a, {{-1, 1}, {1, 1}});
        pawnAttacks[Black][a] = leap(a, {{-1, -1}, {1, -1}});
        knightAttacks[a] = leap(a, knightSteps);
        kingAttacks[a] = leap(a, rookSteps) | leap(a, bishopSteps);
        straightRays[a] = rookAttacks(a, 0);
        diagonalRays[a] = bishopAttacks(a, 0);
        for (Piece piece : {Bishop, Rook}) {
            for (Bitboard targets = pieceAttacks(piece, a, 0); targets;) {
                int b = popLowest(targets);
                between[a][b] = pieceAttacks(piece, a, bit(b)) & pieceAttacks(piece, b, bit(a));
                line[a][b] = (pieceAttacks(piece, a, 0) & pieceAttacks(piece, b, 0)) | bit(a) | bit(b);
            }
        }
    }
}

template <class Whole>
struct Pair {
    static constexpr int half = sizeof(Whole) * 4;
    Whole both = 0;

    constexpr Pair() = default;
    constexpr Pair(int middle, int end) : both(Whole(middle) * (Whole(1) << half) + end) {}

    constexpr int end() const { return half == 16 ? std::int16_t(both) : std::int32_t(both); }
    constexpr int middle() const { return int((both - end()) >> half); }
    constexpr Pair operator+(Pair other) const { return both + other.both; }
    constexpr Pair operator-(Pair other) const { return both - other.both; }
    constexpr Pair operator*(int factor) const { return both * factor; }
    constexpr Pair& operator+=(Pair other) { return *this = *this + other; }

private:
    constexpr Pair(Whole both) : both(both) {}
};

using Score = Pair<std::int32_t>;
using WideScore = Pair<std::int64_t>;

constexpr Score material[] = {{85, 115}, {325, 295}, {335, 320}, {480, 540}, {970, 980}, {0, 0}};

inline WideScore placement[2][6][64];
constexpr int phaseWeight[] = {0, 1, 1, 2, 4, 0};

constexpr std::string_view pieceLetters = "pnbrqk";
constexpr std::string_view castlingLetters = "KQkq";
constexpr const char* startFen = "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1";
constexpr int noSquare = 64;

enum MoveKind { Quiet, DoublePush, Castle, EnPassant, Promotion };
enum CastlingRight { WhiteShort = 1, WhiteLong = 2, BlackShort = 4, BlackLong = 8 };

inline std::string squareName(int square) {
    return {char('a' + square % 8), char('1' + square / 8)};
}

struct Move {
    std::uint16_t data;

    Move() = default;
    constexpr Move(int from, int to, int kind = Quiet, Piece promotion = Knight)
        : data(std::uint16_t(from | to << 6 | (kind + (kind == Promotion ? promotion - Knight : 0)) << 12)) {}

    int from() const { return data & 63; }
    int to() const { return data >> 6 & 63; }
    MoveKind kind() const { return MoveKind(std::min(data >> 12, int(Promotion))); }
    Piece promotion() const { return Piece((data >> 12) - Promotion + Knight); }
    bool operator==(const Move&) const = default;

    std::string text() const {
        std::string text = squareName(from()) + squareName(to());
        if (kind() == Promotion) text += pieceLetters[promotion()];
        return text;
    }
};

constexpr Move noMove(0, 0);

struct MoveList {
    Move moves[256];
    int size = 0;

    void add(Move move) { moves[size++] = move; }
    const Move* begin() const { return moves; }
    const Move* end() const { return moves + size; }
};

struct Board {
    Bitboard pieces[6] = {};
    Bitboard colors[2] = {};
    std::uint64_t key = 0, pawnKey = 0;
    WideScore placed;
    int phase = 0;
    Piece squares[64];
    Color turn = White;
    std::uint8_t castling = 0;
    std::uint8_t enPassant = noSquare;
    int halfmoves = 0;

    explicit Board(const std::string& fen = startFen) {
        std::fill_n(squares, 64, Empty);
        std::istringstream stream(fen);
        std::string placement, side, rights, target;
        stream >> placement >> side >> rights >> target >> halfmoves;

        int square = 56;
        for (char c : placement) {
            if (c == '/') square -= 16;
            else if (std::isdigit(c)) square += c - '0';
            else put(std::isupper(c) ? White : Black, Piece(pieceLetters.find(char(std::tolower(c)))), square++);
        }

        turn = side == "b" ? Black : White;
        for (int i = 0; i < 4; ++i)
            if (rights.find(castlingLetters[i]) != std::string::npos && squares[i < 2 ? 4 : 60] == King
                && squares[(i < 2 ? 0 : 56) + (i % 2 ? 0 : 7)] == Rook) castling |= 1 << i;
        key ^= castlingKeys[castling] ^ (turn == Black ? turnKey : 0);
        if (target.size() == 2 && target[0] >= 'a' && target[0] <= 'h' && target[1] == (turn == White ? '6' : '3')) {
            const int passed = (target[1] - '1') * 8 + target[0] - 'a';
            const Bitboard jumper = bit(turn == White ? passed - 8 : passed + 8);
            if (squares[passed] == Empty && of(!turn, Pawn) & jumper) setEnPassant(passed);
        }
    }

    static bool legible(const std::string& fen) {
        const std::string placement = fen.substr(0, fen.find(' '));
        int squares = 0, rows = 1;
        for (char c : placement) {
            if (c == '/') {
                if (squares != 8 * rows++) return false;
            }
            else if (std::isdigit(c)) squares += c - '0';
            else {
                const std::size_t piece = pieceLetters.find(char(std::tolower(c)));
                if (piece > King || (piece == Pawn && (rows == 1 || rows == 8))) return false;
                ++squares;
            }
            if (squares > 8 * rows) return false;
        }
        if (squares != 64 || std::ranges::count(placement, 'K') != 1 || std::ranges::count(placement, 'k') != 1) return false;
        const Board board(fen);
        return !board.isAttacked(board.king(!board.turn), board.turn, board.occupied());
    }

    Bitboard occupied() const { return colors[White] | colors[Black]; }
    Bitboard of(Color color, Piece piece) const { return colors[color] & pieces[piece]; }
    int king(Color color) const { return lowest(of(color, King)); }
    bool inCheck() const { return isAttacked(king(turn), !turn, occupied()); }
    bool hasPieces(Color color) const { return colors[color] & ~pieces[Pawn] & ~pieces[King]; }

    Bitboard attackers(int square, Color by, Bitboard occupied) const {
        return colors[by] & ((pawnAttacks[!by][square] & pieces[Pawn])
                           | (knightAttacks[square] & pieces[Knight])
                           | (kingAttacks[square] & pieces[King])
                           | (bishopAttacks(square, occupied) & (pieces[Bishop] | pieces[Queen]))
                           | (rookAttacks(square, occupied) & (pieces[Rook] | pieces[Queen])));
    }

    bool isAttacked(int square, Color by, Bitboard occupied) const {
        return pawnAttacks[!by][square] & of(by, Pawn)
            || knightAttacks[square] & of(by, Knight)
            || kingAttacks[square] & of(by, King)
            || (diagonalRays[square] & (of(by, Bishop) | of(by, Queen)) && bishopAttacks(square, occupied) & (of(by, Bishop) | of(by, Queen)))
            || (straightRays[square] & (of(by, Rook) | of(by, Queen)) && rookAttacks(square, occupied) & (of(by, Rook) | of(by, Queen)));
    }

    struct Checks { Bitboard squares[6], screens; };

    Checks checks() const {
        const int rival = king(!turn);
        const Bitboard straight = rookAttacks(rival, occupied()), diagonal = bishopAttacks(rival, occupied());
        Checks found = {{pawnAttacks[!turn][rival], knightAttacks[rival], diagonal, straight, straight | diagonal, 0}, 0};
        const Bitboard own = colors[turn], near = (straight | diagonal) & own;
        for (Bitboard snipers = rays(rival, turn); snipers;) {
            const Bitboard gap = between[rival][popLowest(snipers)] & occupied();
            if (std::popcount(gap) == 1) found.screens |= gap & near;
        }
        return found;
    }

    bool givesCheck(Move move, const Checks& known) const {
        const int from = move.from(), to = move.to();
        if (move.kind() == Castle || move.kind() == EnPassant || move.kind() == Promotion) {
            Board next = *this;
            next.play(move);
            return next.inCheck();
        }
        return known.squares[squares[from]] & bit(to) || (known.screens & bit(from) && !(line[king(!turn)][from] & bit(to)));
    }

    Bitboard rays(int square, Color by) const {
        return colors[by] & ((straightRays[square] & (pieces[Rook] | pieces[Queen])) | (diagonalRays[square] & (pieces[Bishop] | pieces[Queen])));
    }

    Piece captured(Move move) const { return move.kind() == EnPassant ? Pawn : squares[move.to()]; }
    bool isQuiet(Move move) const { return captured(move) == Empty && move.kind() != Promotion; }

    void play(Move move) {
        const int from = move.from(), to = move.to();
        const MoveKind kind = move.kind();
        const Piece piece = squares[from];
        const int behind = turn == White ? -8 : 8;

        ++halfmoves;
        if (piece == Pawn || squares[to] != Empty) halfmoves = 0;

        if (squares[to] != Empty) remove(!turn, to);
        if (kind == EnPassant) remove(!turn, to + behind);
        remove(turn, from);
        put(turn, kind == Promotion ? move.promotion() : piece, to);

        if (kind == Castle) {
            bool isShort = to > from;
            remove(turn, isShort ? to + 1 : to - 2);
            put(turn, Rook, isShort ? to - 1 : to + 1);
        }

        key ^= castlingKeys[castling];
        castling &= ~(rightsLostAt(from) | rightsLostAt(to));
        key ^= castlingKeys[castling];
        pass();
        if (kind == DoublePush) setEnPassant(to + behind);
    }

    bool surelyLegal(Move move) const {
        const int from = move.from(), to = move.to(), forward = turn == White ? 8 : -8;
        const Bitboard all = occupied();
        const Piece piece = squares[from];
        if (!(colors[turn] & bit(from)) || colors[turn] & bit(to) || piece == King) return false;
        if (piece == Pawn) {
            if (move.kind() == Quiet) {
                if (to / 8 == 0 || to / 8 == 7) return false;
                if (!(pawnAttacks[turn][from] & colors[!turn] & bit(to)) && !(to == from + forward && squares[to] == Empty)) return false;
            }
            else if (move.kind() != DoublePush || from / 8 != (turn == White ? 1 : 6) || to != from + 2 * forward
                     || squares[from + forward] != Empty || squares[to] != Empty) return false;
        }
        else if (move.kind() != Quiet || !(pieceAttacks(piece, from, all) & bit(to))) return false;
        const int home = king(turn);
        if (!((straightRays[home] | diagonalRays[home]) & bit(from)) || line[home][from] & bit(to)) return true;
        const Bitboard rest = all ^ bit(from);
        return !(rookAttacks(home, rest) & (pieces[Rook] | pieces[Queen]) & colors[!turn] & ~bit(to))
            && !(bishopAttacks(home, rest) & (pieces[Bishop] | pieces[Queen]) & colors[!turn] & ~bit(to));
    }

    [[gnu::always_inline]] std::uint64_t roughKey(Move move) const {
        const int from = move.from(), to = move.to();
        const auto& keys = pieceKeys[turn][squares[from]];
        const std::uint64_t taken = squares[to] == Empty ? 0 : pieceKeys[!turn][squares[to]][to];
        const std::uint64_t rights = castlingKeys[castling] ^ castlingKeys[castling & ~(rightsLostAt(from) | rightsLostAt(to))];
        return key ^ keys[from] ^ keys[to] ^ taken ^ rights ^ enPassantKeys[enPassant] ^ turnKey;
    }

    void playNull() {
        ++halfmoves;
        pass();
    }

    MoveList moves() const { return moves(inCheck()); }

    template <bool NoisyOnly = false>
    MoveList moves(bool attacked, Bitboard unsafe = ~0ULL) const {
        MoveList list;
        const Color us = turn, them = !turn;
        const Bitboard own = colors[us], enemy = colors[them], all = occupied();
        const Bitboard wanted = NoisyOnly ? enemy : ~own;
        const int kingSquare = king(us);
        const Bitboard checkers = attacked ? attackers(kingSquare, them, all) : 0;

        for (Bitboard targets = kingAttacks[kingSquare] & wanted; targets;) {
            int to = popLowest(targets);
            const bool clear = !attacked && !(unsafe & bit(to));
            if (clear || !isAttacked(to, them, all ^ bit(kingSquare))) list.add({kingSquare, to});
        }
        if (std::popcount(checkers) > 1) return list;

        const Bitboard evasions = checkers ? checkers | between[kingSquare][lowest(checkers)] : ~0ULL;

        Bitboard pinned = 0;
        for (Bitboard pinners = rays(kingSquare, them); pinners;) {
            Bitboard blockers = between[kingSquare][popLowest(pinners)] & all;
            if (std::popcount(blockers) == 1) pinned |= blockers & own;
        }
        auto allowed = [&](int from) { return pinned & bit(from) ? evasions & line[kingSquare][from] : evasions; };

        for (Piece piece : {Knight, Bishop, Rook, Queen}) {
            for (Bitboard movers = own & pieces[piece]; movers;) {
                int from = popLowest(movers);
                for (Bitboard targets = pieceAttacks(piece, from, all) & wanted & allowed(from); targets;)
                    list.add({from, popLowest(targets)});
            }
        }

        const int forward = us == White ? 8 : -8;
        const int startRank = us == White ? 1 : 6;
        const int lastRank = us == White ? 7 : 0;
        for (Bitboard pawns = own & pieces[Pawn]; pawns;) {
            int from = popLowest(pawns);
            Bitboard targets = pawnAttacks[us][from] & enemy;
            int push = from + forward;
            if (squares[push] == Empty && (!NoisyOnly || push / 8 == lastRank)) {
                targets |= bit(push);
                int jump = push + forward;
                if (!NoisyOnly && from / 8 == startRank && squares[jump] == Empty && allowed(from) & bit(jump))
                    list.add({from, jump, DoublePush});
            }
            targets &= allowed(from);
            while (targets) {
                int to = popLowest(targets);
                if (to / 8 != lastRank) list.add({from, to});
                else for (Piece promotion : {Queen, Rook, Bishop, Knight})
                    list.add({from, to, Promotion, promotion});
            }

            if (enPassant != noSquare && pawnAttacks[us][from] & bit(enPassant)) {
                Bitboard taken = bit(enPassant - forward);
                Bitboard after = (all ^ bit(from) ^ taken) | bit(enPassant);
                if (!(attackers(kingSquare, them, after) & ~taken)) list.add({from, enPassant, EnPassant});
            }
        }

        if (!NoisyOnly && !checkers) {
            auto castle = [&](int right, int rookSquare, int step) {
                if (castling & right && !(between[kingSquare][rookSquare] & all)
                    && !isAttacked(kingSquare + step, them, all) && !isAttacked(kingSquare + 2 * step, them, all))
                    list.add({kingSquare, kingSquare + 2 * step, Castle});
            };
            castle(us == White ? WhiteShort : BlackShort, kingSquare + 3, 1);
            castle(us == White ? WhiteLong : BlackLong, kingSquare - 4, -1);
        }
        return list;
    }

private:
    static constexpr std::array<std::uint8_t, 64> lostRights = [] {
        std::array<std::uint8_t, 64> lost{};
        lost[0] = WhiteLong, lost[4] = WhiteShort | WhiteLong, lost[7] = WhiteShort;
        lost[56] = BlackLong, lost[60] = BlackShort | BlackLong, lost[63] = BlackShort;
        return lost;
    }();

    static int rightsLostAt(int square) { return lostRights[square]; }

    void put(Color color, Piece piece, int square) {
        pieces[piece] |= bit(square);
        colors[color] |= bit(square);
        squares[square] = piece;
        toggleKeys(color, piece, square);
        placed += placement[color][piece][square];
        phase += phaseWeight[piece];
    }

    void remove(Color color, int square) {
        Piece piece = squares[square];
        pieces[piece] ^= bit(square);
        colors[color] ^= bit(square);
        squares[square] = Empty;
        toggleKeys(color, piece, square);
        placed += WideScore{} - placement[color][piece][square];
        phase -= phaseWeight[piece];
    }

    void toggleKeys(Color color, Piece piece, int square) {
        const std::uint64_t change = pieceKeys[color][piece][square];
        key ^= change;
        if (piece == Pawn) pawnKey ^= change;
    }

    void pass() {
        key ^= enPassantKeys[enPassant] ^ turnKey;
        enPassant = noSquare;
        turn = !turn;
    }

    void setEnPassant(int square) {
        if (!(pawnAttacks[!turn][square] & of(turn, Pawn))) return;
        enPassant = std::uint8_t(square);
        key ^= enPassantKeys[enPassant];
    }
};
