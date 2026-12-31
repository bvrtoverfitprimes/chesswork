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
constexpr int lowest(Bitboard squares) { return std::countr_zero(squares); }
constexpr int fileOf(int square) { return square % 8; }
constexpr int rankOf(int square) { return square / 8; }

inline int popLowest(Bitboard& squares) {
    const int square = lowest(squares);
    squares &= squares - 1;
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

inline Magic rookMagics[64];
inline Magic bishopMagics[64];
inline Reach rookTable[102400];
inline Reach bishopTable[5248];

inline Bitboard pawnAttacks[2][64];
inline Bitboard knightAttacks[64];
inline Bitboard kingAttacks[64];
inline Bitboard straightRays[64];
inline Bitboard diagonalRays[64];
inline Bitboard between[64][64];
inline Bitboard line[64][64];

inline std::uint64_t pieceKeys[2][6][64];
inline std::uint64_t castlingKeys[16];
inline std::uint64_t enPassantKeys[65];
inline std::uint64_t turnKey;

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

struct Step {
    int file;
    int rank;
};

struct Entry {
    Bitboard blockers;
    Bitboard attacks;
};

using Steps = std::initializer_list<Step>;

constexpr Steps rookSteps = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
constexpr Steps bishopSteps = {{1, 1}, {1, -1}, {-1, 1}, {-1, -1}};
constexpr Steps knightSteps = {{1, 2}, {2, 1}, {2, -1}, {1, -2}, {-1, -2}, {-2, -1}, {-2, 1}, {-1, 2}};

inline bool onBoard(int file, int rank) { return file >= 0 && file < 8 && rank >= 0 && rank < 8; }

constexpr int squareAt(int file, int rank) { return rank * 8 + file; }

inline Bitboard leap(int square, Steps steps) {
    Bitboard attacks = 0;
    for (auto [fileStep, rankStep] : steps) {
        const int file = fileOf(square) + fileStep;
        const int rank = rankOf(square) + rankStep;
        if (onBoard(file, rank)) attacks |= bit(squareAt(file, rank));
    }
    return attacks;
}

inline Bitboard slide(int square, Bitboard occupied, Steps steps) {
    Bitboard attacks = 0;
    for (auto [fileStep, rankStep] : steps) {
        int file = fileOf(square) + fileStep;
        int rank = rankOf(square) + rankStep;
        while (onBoard(file, rank)) {
            const Bitboard reached = bit(squareAt(file, rank));
            attacks |= reached;
            if (occupied & reached) break;
            file += fileStep;
            rank += rankStep;
        }
    }
    return attacks;
}

inline Bitboard blockerMask(int square, Steps steps) {
    Bitboard mask = 0;
    for (auto [fileStep, rankStep] : steps) {
        int file = fileOf(square) + fileStep;
        int rank = rankOf(square) + rankStep;
        while (onBoard(file + fileStep, rank + rankStep)) {
            mask |= bit(squareAt(file, rank));
            file += fileStep;
            rank += rankStep;
        }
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

        do {
            magic.factor = random() & random() & random();
        } while (!fillTable(magic, entries));
        table += entries.size();
    }
}

inline void initKeys() {
    std::mt19937_64 random(64);
    for (auto& color : pieceKeys) {
        for (auto& piece : color) {
            for (auto& key : piece) key = random();
        }
    }
    for (auto& key : castlingKeys) key = random();
    for (int square = 0; square < 64; ++square) enPassantKeys[square] = random();
    turnKey = random();
}

}

inline void initBoard() {
    using namespace setup;
    initKeys();
    initMagics(rookMagics, rookTable, rookSteps);
    initMagics(bishopMagics, bishopTable, bishopSteps);

    for (int square = 0; square < 64; ++square) {
        pawnAttacks[White][square] = leap(square, {{-1, 1}, {1, 1}});
        pawnAttacks[Black][square] = leap(square, {{-1, -1}, {1, -1}});
        knightAttacks[square] = leap(square, knightSteps);
        kingAttacks[square] = leap(square, rookSteps) | leap(square, bishopSteps);
        straightRays[square] = rookAttacks(square, 0);
        diagonalRays[square] = bishopAttacks(square, 0);

        for (Piece piece : {Bishop, Rook}) {
            Bitboard targets = pieceAttacks(piece, square, 0);
            while (targets) {
                const int target = popLowest(targets);
                const Bitboard ends = bit(square) | bit(target);
                const Bitboard fromHere = pieceAttacks(piece, square, bit(target));
                const Bitboard fromThere = pieceAttacks(piece, target, bit(square));
                between[square][target] = fromHere & fromThere;
                line[square][target] = (pieceAttacks(piece, square, 0) & pieceAttacks(piece, target, 0)) | ends;
            }
        }
    }
}

constexpr Bitboard darkSquares = 0xAA55AA55AA55AA55ULL;

constexpr std::string_view pieceLetters = "pnbrqk";
constexpr std::string_view castlingLetters = "KQkq";
constexpr const char* startFen = "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1";
constexpr int noSquare = 64;

enum MoveKind { Quiet, DoublePush, Castle, EnPassant, Promotion };

enum CastlingRight {
    WhiteShort = 1,
    WhiteLong = 2,
    BlackShort = 4,
    BlackLong = 8
};

inline std::string squareName(int square) {
    return {char('a' + fileOf(square)), char('1' + rankOf(square))};
}

struct Move {
    std::uint16_t data;

    Move() = default;
    constexpr Move(int from, int to, int kind = Quiet, Piece promotion = Knight)
        : data(std::uint16_t(from | to << 6 | (kind + (kind == Promotion ? promotion - Knight : 0)) << 12)) {}

    int from() const { return data & 63; }
    int to() const { return data >> 6 & 63; }
    MoveKind kind() const { return MoveKind(std::min(data >> 12, int(Promotion))); }
    bool passes() const { return data >> 12 == EnPassant; }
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

constexpr auto menWorths = [] {
    std::array<std::array<std::uint64_t, 6>, 2> worths{};
    std::uint64_t worth = 1;
    for (int side : {Black, White}) {
        for (int piece = Queen; piece >= Pawn; --piece) {
            worths[side][piece] = worth;
            worth *= 11;
        }
    }
    return worths;
}();

struct Board {
    Bitboard pieces[6] = {};
    Bitboard colors[2] = {};
    std::uint64_t key = 0;
    std::uint64_t pawnKey = 0;
    std::uint64_t heavyKey = 0;
    std::uint64_t men = 0;
    Piece squares[64];
    Color turn = White;
    std::uint8_t castling = 0;
    std::uint8_t enPassant = noSquare;
    int halfmoves = 0;
    int sinceNull = 0;

    explicit Board(const std::string& fen = startFen) {
        std::fill_n(squares, 64, Empty);
        std::istringstream stream(fen);
        std::string placement, side, rights, target;
        stream >> placement >> side >> rights >> target >> halfmoves;

        int square = 56;
        for (char letter : placement) {
            if (letter == '/') square -= 16;
            else if (std::isdigit(letter)) square += letter - '0';
            else {
                const Color color = std::isupper(letter) ? White : Black;
                put(color, Piece(pieceLetters.find(char(std::tolower(letter)))), square);
                ++square;
            }
        }

        turn = side == "b" ? Black : White;
        for (int i = 0; i < 4; ++i) {
            const int kingSquare = i < 2 ? 4 : 60;
            const int rookSquare = (i < 2 ? 0 : 56) + (i % 2 ? 0 : 7);
            if (rights.find(castlingLetters[i]) != std::string::npos
                && squares[kingSquare] == King
                && squares[rookSquare] == Rook) castling |= 1 << i;
        }
        key ^= castlingKeys[castling] ^ (turn == Black ? turnKey : 0);

        const char targetRank = turn == White ? '6' : '3';
        if (target.size() == 2 && target[0] >= 'a' && target[0] <= 'h' && target[1] == targetRank) {
            const int passed = (target[1] - '1') * 8 + target[0] - 'a';
            const Bitboard jumper = bit(turn == White ? passed - 8 : passed + 8);
            if (squares[passed] == Empty && of(!turn, Pawn) & jumper) setEnPassant(passed);
        }
    }

    static bool legible(const std::string& fen) {
        const std::string placement = fen.substr(0, fen.find(' '));
        int squares = 0;
        int rows = 1;
        for (char letter : placement) {
            if (letter == '/') {
                if (squares != 8 * rows) return false;
                ++rows;
            }
            else if (std::isdigit(letter)) squares += letter - '0';
            else {
                const std::size_t piece = pieceLetters.find(char(std::tolower(letter)));
                if (piece > King) return false;
                if (piece == Pawn && (rows == 1 || rows == 8)) return false;
                ++squares;
            }
            if (squares > 8 * rows) return false;
        }
        if (squares != 64) return false;
        if (std::ranges::count(placement, 'K') != 1) return false;
        if (std::ranges::count(placement, 'k') != 1) return false;

        const Board board(fen);
        return !board.isAttacked(board.king(!board.turn), board.turn, board.occupied());
    }

    Bitboard occupied() const { return colors[White] | colors[Black]; }
    Bitboard of(Color color, Piece piece) const { return colors[color] & pieces[piece]; }
    int king(Color color) const { return lowest(of(color, King)); }
    bool inCheck() const { return isAttacked(king(turn), !turn, occupied()); }
    bool hasPieces(Color color) const { return colors[color] & ~pieces[Pawn] & ~pieces[King]; }

    Bitboard straightMovers() const { return pieces[Rook] | pieces[Queen]; }
    Bitboard diagonalMovers() const { return pieces[Bishop] | pieces[Queen]; }
    Bitboard straightMovers(Color color) const { return of(color, Rook) | of(color, Queen); }
    Bitboard diagonalMovers(Color color) const { return of(color, Bishop) | of(color, Queen); }

    Bitboard attackers(int square, Color by, Bitboard occupied) const {
        return colors[by] & ((pawnAttacks[!by][square] & pieces[Pawn])
                           | (knightAttacks[square] & pieces[Knight])
                           | (kingAttacks[square] & pieces[King])
                           | (bishopAttacks(square, occupied) & diagonalMovers())
                           | (rookAttacks(square, occupied) & straightMovers()));
    }

    struct Sight {
        Bitboard squares[6];
        Bitboard screens;
    };

    Sight sight() const {
        const int rival = king(!turn);
        const Bitboard all = occupied();
        const Bitboard straight = rookAttacks(rival, all);
        const Bitboard diagonal = bishopAttacks(rival, all);

        Sight found = {{pawnAttacks[!turn][rival], knightAttacks[rival], diagonal, straight, straight | diagonal, 0}, 0};
        Bitboard snipers = rays(rival, turn);
        while (snipers) {
            const Bitboard gap = between[rival][popLowest(snipers)] & all;
            if (std::popcount(gap) == 1) found.screens |= gap & colors[turn];
        }
        return found;
    }

    bool givesCheck(Move move, const Sight& known) const {
        const int from = move.from();
        const int to = move.to();
        if (move.kind() == Castle || move.kind() == EnPassant || move.kind() == Promotion) {
            Board next = *this;
            next.play(move);
            return next.inCheck();
        }
        if (known.squares[squares[from]] & bit(to)) return true;
        return known.screens & bit(from) && !(line[king(!turn)][from] & bit(to));
    }

    Piece captured(Move move) const { return move.passes() ? Pawn : squares[move.to()]; }
    bool takes(Move move) const { return squares[move.to()] != Empty || move.passes(); }

    bool isNoisy(Move move) const {
        return takes(move) || (move.kind() == Promotion && move.promotion() == Queen);
    }

    bool legal(Move move, bool attacked) const {
        if (!attacked && surelyLegal(move)) return true;
        if (!(colors[turn] & bit(move.from()))) return false;
        for (Move one : moves(attacked)) {
            if (one == move) return true;
        }
        return false;
    }

    bool isAttacked(int square, Color by, Bitboard occupied) const {
        return pawnAttacks[!by][square] & of(by, Pawn)
            || knightAttacks[square] & of(by, Knight)
            || kingAttacks[square] & of(by, King)
            || (diagonalRays[square] & diagonalMovers(by) && bishopAttacks(square, occupied) & diagonalMovers(by))
            || (straightRays[square] & straightMovers(by) && rookAttacks(square, occupied) & straightMovers(by));
    }

    Bitboard rays(int square, Color by) const {
        return colors[by] & ((straightRays[square] & straightMovers()) | (diagonalRays[square] & diagonalMovers()));
    }

    void play(Move move) {
        const int from = move.from();
        const int to = move.to();
        const MoveKind kind = move.kind();
        const Piece piece = squares[from];
        const int behind = turn == White ? -8 : 8;

        ++halfmoves;
        ++sinceNull;
        if (piece == Pawn || squares[to] != Empty) halfmoves = 0;

        if (squares[to] != Empty) remove(!turn, to);
        if (kind == EnPassant) remove(!turn, to + behind);
        remove(turn, from);
        put(turn, kind == Promotion ? move.promotion() : piece, to);

        if (kind == Castle) {
            const bool isShort = to > from;
            remove(turn, isShort ? to + 1 : to - 2);
            put(turn, Rook, isShort ? to - 1 : to + 1);
        }

        key ^= castlingKeys[castling];
        castling &= ~(rightsLostAt(from) | rightsLostAt(to));
        key ^= castlingKeys[castling];
        pass();
        if (kind == DoublePush) setEnPassant(to + behind);
    }

    void playNull() {
        ++halfmoves;
        sinceNull = 0;
        pass();
    }

    bool surelyLegal(Move move) const {
        const int from = move.from();
        const int to = move.to();
        const int forward = turn == White ? 8 : -8;
        const Bitboard all = occupied();
        const Piece piece = squares[from];
        if (!(colors[turn] & bit(from)) || colors[turn] & bit(to) || piece == King) return false;

        if (piece == Pawn) {
            if (move.kind() == Quiet) {
                if (rankOf(to) == 0 || rankOf(to) == 7) return false;
                if (!(pawnAttacks[turn][from] & colors[!turn] & bit(to))
                    && !(to == from + forward && squares[to] == Empty)) return false;
            }
            else if (move.kind() != DoublePush
                     || rankOf(from) != (turn == White ? 1 : 6)
                     || to != from + 2 * forward
                     || squares[from + forward] != Empty
                     || squares[to] != Empty) return false;
        }
        else if (move.kind() != Quiet || !(pieceAttacks(piece, from, all) & bit(to))) return false;

        const int home = king(turn);
        if (!((straightRays[home] | diagonalRays[home]) & bit(from)) || line[home][from] & bit(to)) return true;

        const Bitboard rest = all ^ bit(from);
        return !(rookAttacks(home, rest) & straightMovers() & colors[!turn] & ~bit(to))
            && !(bishopAttacks(home, rest) & diagonalMovers() & colors[!turn] & ~bit(to));
    }

    [[gnu::always_inline]] std::uint64_t roughKey(Move move) const {
        const int from = move.from();
        const int to = move.to();
        const auto& keys = pieceKeys[turn][squares[from]];
        const std::uint64_t taken = squares[to] == Empty ? 0 : pieceKeys[!turn][squares[to]][to];
        const int rightsLeft = castling & ~(rightsLostAt(from) | rightsLostAt(to));
        const std::uint64_t rights = castlingKeys[castling] ^ castlingKeys[rightsLeft];
        return key ^ keys[from] ^ keys[to] ^ taken ^ rights ^ enPassantKeys[enPassant] ^ turnKey;
    }

    MoveList moves() const { return moves(inCheck()); }

    enum Choice { All, Noisy, Calm };

    template <Choice choice = All>
    MoveList moves(bool attacked) const {
        MoveList list;
        const Color us = turn;
        const Color them = !turn;
        const Bitboard own = colors[us];
        const Bitboard enemy = colors[them];
        const Bitboard all = occupied();
        const Bitboard wanted = choice == Noisy ? enemy : choice == Calm ? ~all : ~own;
        const int kingSquare = king(us);
        const Bitboard checkers = attacked ? attackers(kingSquare, them, all) : 0;

        Bitboard kingTargets = kingAttacks[kingSquare] & wanted;
        while (kingTargets) {
            const int to = popLowest(kingTargets);
            if (!isAttacked(to, them, all ^ bit(kingSquare))) list.add({kingSquare, to});
        }
        if (std::popcount(checkers) > 1) return list;

        const Bitboard evasions = checkers ? checkers | between[kingSquare][lowest(checkers)] : ~0ULL;

        Bitboard pinned = 0;
        Bitboard pinners = rays(kingSquare, them);
        while (pinners) {
            const Bitboard blockers = between[kingSquare][popLowest(pinners)] & all;
            if (std::popcount(blockers) == 1) pinned |= blockers & own;
        }
        auto allowed = [&](int from) {
            return pinned & bit(from) ? evasions & line[kingSquare][from] : evasions;
        };

        for (Piece piece : {Knight, Bishop, Rook, Queen}) {
            Bitboard movers = own & pieces[piece];
            while (movers) {
                const int from = popLowest(movers);
                Bitboard targets = pieceAttacks(piece, from, all) & wanted & allowed(from);
                while (targets) list.add({from, popLowest(targets)});
            }
        }

        const int forward = us == White ? 8 : -8;
        const int startRank = us == White ? 1 : 6;
        const int lastRank = us == White ? 7 : 0;
        Bitboard pawns = own & pieces[Pawn];
        while (pawns) {
            const int from = popLowest(pawns);
            Bitboard targets = choice == Calm ? 0 : pawnAttacks[us][from] & enemy;

            const int push = from + forward;
            if (squares[push] == Empty && (choice != Noisy || rankOf(push) == lastRank)) {
                targets |= bit(push);
                const int jump = push + forward;
                if (choice != Noisy && rankOf(from) == startRank && squares[jump] == Empty && allowed(from) & bit(jump)) {
                    list.add({from, jump, DoublePush});
                }
            }

            targets &= allowed(from);
            while (targets) {
                const int to = popLowest(targets);
                if (rankOf(to) != lastRank) {
                    list.add({from, to});
                    continue;
                }
                for (Piece promotion : {Queen, Rook, Bishop, Knight}) {
                    const bool noisy = promotion == Queen || squares[to] != Empty;
                    if (choice == All || noisy == (choice == Noisy)) list.add({from, to, Promotion, promotion});
                }
            }

            if (choice != Calm && enPassant != noSquare && pawnAttacks[us][from] & bit(enPassant)) {
                const Bitboard taken = bit(enPassant - forward);
                const Bitboard after = (all ^ bit(from) ^ taken) | bit(enPassant);
                if (!(attackers(kingSquare, them, after) & ~taken)) list.add({from, enPassant, EnPassant});
            }
        }

        if (choice != Noisy && !checkers) {
            auto castle = [&](int right, int rookSquare, int step) {
                if (castling & right && !(between[kingSquare][rookSquare] & all)
                    && !isAttacked(kingSquare + step, them, all) && !isAttacked(kingSquare + 2 * step, them, all)) {
                    list.add({kingSquare, kingSquare + 2 * step, Castle});
                }
            };
            castle(us == White ? WhiteShort : BlackShort, kingSquare + 3, 1);
            castle(us == White ? WhiteLong : BlackLong, kingSquare - 4, -1);
        }
        return list;
    }

private:
    static constexpr std::array<std::uint8_t, 64> lostRights = [] {
        std::array<std::uint8_t, 64> lost{};
        lost[0] = WhiteLong;
        lost[4] = WhiteShort | WhiteLong;
        lost[7] = WhiteShort;
        lost[56] = BlackLong;
        lost[60] = BlackShort | BlackLong;
        lost[63] = BlackShort;
        return lost;
    }();

    static int rightsLostAt(int square) { return lostRights[square]; }

    void put(Color color, Piece piece, int square) {
        pieces[piece] |= bit(square);
        colors[color] |= bit(square);
        squares[square] = piece;
        men += menWorths[color][piece];
        toggleKeys(color, piece, square);
    }

    void remove(Color color, int square) {
        const Piece piece = squares[square];
        pieces[piece] ^= bit(square);
        colors[color] ^= bit(square);
        squares[square] = Empty;
        men -= menWorths[color][piece];
        toggleKeys(color, piece, square);
    }

    void toggleKeys(Color color, Piece piece, int square) {
        const std::uint64_t change = pieceKeys[color][piece][square];
        key ^= change;
        if (piece == Pawn) pawnKey ^= change;
        else if (piece != Knight && piece != Bishop) heavyKey ^= change;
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
