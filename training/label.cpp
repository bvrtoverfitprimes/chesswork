#define TRAINING
#include "../engine/engine.cpp"

#include <algorithm>
#include <fstream>
#include <random>

constexpr int collectNodes = 12000, glanceNodes = 800, labelNodes = 6000, playNodes = 6000;
constexpr int treeShare = 400, perRoot = 14, scoreLimit = 1500, oldest = 40;

std::mt19937_64 chance;
std::vector<Board> seen;
bool collecting = false;

void observe(const Board& board) {
    if (collecting && chance() % treeShare == 0 && std::popcount(board.occupied()) > 7) seen.push_back(board);
}

std::string describe(const Board& board) {
    std::string text;
    for (int rank = 7; rank >= 0; --rank) {
        int gap = 0;
        for (int file = 0; file < 8; ++file) {
            const int square = rank * 8 + file;
            if (board.squares[square] == Empty) {
                ++gap;
                continue;
            }
            if (gap) text += char('0' + gap);
            gap = 0;
            const char letter = "pnbrqk"[board.squares[square]];
            text += board.colors[White] >> square & 1 ? char(std::toupper(letter)) : letter;
        }
        if (gap) text += char('0' + gap);
        if (rank) text += '/';
    }
    text += board.turn == White ? " w " : " b ";
    std::string rights;
    for (int i = 0; i < 4; ++i)
        if (board.castling >> i & 1) rights += "KQkq"[i];
    return text + (rights.empty() ? "-" : rights) + " - " + std::to_string(board.halfmoves) + " 1";
}

struct Judge {
    Search search;

    Judge() { search.resize(8); }

    Move think(const Board& board, std::uint64_t nodes, const std::vector<std::uint64_t>& keys) {
        Limits limits;
        limits.nodes = nodes;
        search.stopped = false;
        return search.think(board, keys, limits);
    }

    bool label(const Board& board, int& score) {
        if (board.inCheck()) return false;
        const Move move = think(board, labelNodes, {board.key});
        if (move == noMove || search.lines.empty() || !board.isQuiet(move)) return false;
        score = search.lines[0].score;
        if (std::abs(score) > scoreLimit) return false;
        if (board.turn == Black) score = -score;
        return true;
    }
};

struct Clock {
    std::chrono::steady_clock::time_point start = std::chrono::steady_clock::now();
    double seconds;

    bool over() const { return std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count() > seconds; }
};

std::vector<std::string> readLines(int count, char** names) {
    std::vector<std::string> lines;
    for (int i = 0; i < count; ++i) {
        std::ifstream file(names[i]);
        for (std::string line; std::getline(file, line);) {
            if (!line.empty() && line.back() == '\r') line.pop_back();
            if (!line.empty()) lines.push_back(line);
        }
    }
    return lines;
}

void labelTree(Judge& judge, const Clock& clock, std::ostream& out, std::vector<std::string> roots) {
    std::shuffle(roots.begin(), roots.end(), chance);
    for (const std::string& root : roots) {
        if (clock.over()) return;
        const Board board(root.substr(0, root.find(" | ")));
        judge.search.reset();
        seen.clear();
        collecting = true;
        judge.think(board, collectNodes, {board.key});
        collecting = false;
        std::vector<Board> picked;
        std::swap(picked, seen);
        std::shuffle(picked.begin(), picked.end(), chance);
        int kept = 0, score = 0;
        for (const Board& position : picked) {
            if (kept == perRoot) break;
            if (position.inCheck() || position.halfmoves > oldest) continue;
            const Move first = judge.think(position, glanceNodes, {position.key});
            if (first == noMove || !position.isQuiet(first) || !judge.label(position, score)) continue;
            out << describe(position) << " | " << score << " | " << 1 / (1 + std::pow(10, -score / 400.0)) << '\n';
            ++kept;
        }
    }
}

void labelGames(Judge& judge, const Clock& clock, std::ostream& out, const std::vector<std::string>& lines) {
    for (const std::string& line : lines) {
        if (clock.over()) return;
        const std::size_t first = line.find(" | "), last = line.rfind(" | ");
        if (first == last) continue;
        const Board board(line.substr(0, first));
        int score = 0;
        if (std::popcount(board.occupied()) > 7 && judge.label(board, score)) out << line.substr(0, first) << " | " << score << line.substr(last) << '\n';
    }
}

void playGames(Judge& judge, const Clock& clock, std::ostream& out) {
    while (!clock.over()) {
        Board board("rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1");
        std::vector<std::uint64_t> keys = {board.key};
        std::vector<std::pair<std::string, int>> positions;
        judge.search.reset();
        const int opening = 6 + int(chance() % 5);
        double result = 0.5;
        for (int ply = 0; ply < 400; ++ply) {
            const MoveList moves = board.moves();
            if (!moves.size) {
                if (board.inCheck()) result = board.turn == White ? 0 : 1;
                break;
            }
            if (board.halfmoves >= 100 || std::count(keys.begin(), keys.end(), board.key) > 2 || std::popcount(board.occupied()) < 4) break;
            Move move = moves.moves[chance() % moves.size];
            if (ply >= opening) {
                move = judge.think(board, playNodes, keys);
                const int score = judge.search.lines[0].score, forWhite = board.turn == White ? score : -score;
                if (std::abs(score) > 3000) {
                    result = forWhite > 0;
                    break;
                }
                if (!board.inCheck() && board.isQuiet(move) && std::abs(score) <= scoreLimit && std::popcount(board.occupied()) > 7) positions.emplace_back(describe(board), forWhite);
            }
            board.play(move);
            keys.push_back(board.key);
        }
        for (const auto& [text, score] : positions) out << text << " | " << score << " | " << result << '\n';
    }
}

int main(int count, char** words) {
    const std::string mode = count > 4 ? words[1] : "";
    if (mode != "play" && mode != "games" && mode != "tree") {
        std::cerr << "label play|games|tree SEED SECONDS OUTPUT [INPUT...]\n";
        return 1;
    }
    init();
    chance.seed(std::stoull(words[2]));
    static Judge judge;
    std::ofstream out(words[4]);
    std::cout.setstate(std::ios::failbit);
    const Clock clock{.seconds = std::stod(words[3])};
    if (mode == "play") playGames(judge, clock, out);
    else if (mode == "games") labelGames(judge, clock, out, readLines(count - 5, words + 5));
    else labelTree(judge, clock, out, readLines(count - 5, words + 5));
}
