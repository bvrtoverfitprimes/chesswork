#include "engine.h"

constexpr int defaultReserve = 30;
constexpr int maxReserve = 5000;
constexpr int maxMegabytes = 16384;

constexpr int benchDepth = 13;
constexpr const char* benchPositions[] = {
    "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1",
    "r1bqk2r/pp3ppp/2nbpn2/2pp4/3P4/2PBPN2/PP1N1PPP/R1BQK2R w KQkq - 0 7",
    "2kr3r/ppp2ppp/2n1bn2/2b1p3/4P1q1/2NP1N2/PPP1BPPP/R1BQ1RK1 b - - 0 9",
    "r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1",
    "r4rk1/1pp1qppp/p1np1n2/2b1p1B1/2B1P1b1/P1NP1N2/1PP1QPPP/R4RK1 w - - 0 10",
    "r3k2r/Pppp1ppp/1b3nbN/nP6/BBP1P3/q4N2/Pp1P2PP/R2Q1RK1 w kq - 0 1",
    "4k3/P2r2p1/1p3p2/2p1pP2/2P1P1P1/1P6/6K1/R7 w - - 0 40",
    "8/2p5/3p4/KP5r/1R3p1k/8/4P1P1/8 w - - 0 1",
    "8/8/4k3/3n4/8/3BK3/4P3/8 w - - 0 1",
};

std::string spin(const std::string& name, int usual, int least, int most) {
    return "option name " + name + " type spin"
         + " default " + std::to_string(usual)
         + " min " + std::to_string(least)
         + " max " + std::to_string(most);
}

void bench(Search& search) {
    std::uint64_t nodes = 0;
    const auto start = std::chrono::steady_clock::now();
    for (const char* position : benchPositions) {
        const Board board(position);
        Limits limits;
        limits.depth = benchDepth;
        search.reset();
        search.stopped = false;
        search.think(board, {board.key}, limits);
        nodes += search.searched();
    }
    const auto passed = std::chrono::steady_clock::now() - start;
    const auto time = std::chrono::duration_cast<std::chrono::milliseconds>(passed).count();
    search.reset();

    const std::uint64_t speed = nodes * 1000 / std::max<std::uint64_t>(time, 1);
    say(std::to_string(nodes) + " nodes " + std::to_string(speed) + " nps");
}

int main(int count, char** words) {
    init();
    static Search search;
    Game game;
    int reserve = defaultReserve;
    std::thread worker;
    bool endless = false;
    auto finish = [&] {
        if (endless) search.stopped = true;
        if (worker.joinable()) worker.join();
    };

    std::string text;
    for (int i = 1; i < count; ++i) text += std::string(words[i]) + ' ';
    std::istringstream given(text + "\nquit\n");
    std::istream& source = count > 1 ? given : std::cin;

    while (std::getline(source, text)) {
        std::istringstream input(text);
        std::string command;
        input >> command;

        if (command == "uci") {
            say("id name Birbal 04.02\nid author Himaghna");
            say(spin("Hash", tableMegabytes, 1, maxMegabytes));
            say(spin("Threads", 1, 1, 1));
            say(spin("Move Overhead", defaultReserve, 0, maxReserve));
            say("uciok");
        }
        else if (command == "setoption") {
            finish();
            std::string word, name;
            input >> word;
            while (input >> word && word != "value") name += word;
            int value = 0;
            if (!(input >> value)) continue;
            std::transform(name.begin(), name.end(), name.begin(), [](unsigned char letter) {
                return std::tolower(letter);
            });
            if (name == "hash") search.resize(std::clamp(value, 1, maxMegabytes));
            else if (name == "moveoverhead") reserve = std::clamp(value, 0, maxReserve);
        }
        else if (command == "isready") say("readyok");
        else if (command == "stop" || command == "quit") {
            search.stopped = true;
            finish();
            if (command == "quit") return 0;
        }
        else if (command == "ucinewgame") {
            finish();
            search.reset();
        }
        else if (command == "position") {
            finish();
            game.set(input);
        }
        else if (command == "go") {
            finish();
            const Limits limits = parseLimits(input, game.board.turn, reserve);
            endless = limits.endless();
            search.stopped = false;
            worker = std::thread([game, limits] {
                Move move = search.think(game.board, game.keys, limits);
                say("bestmove " + (move == noMove ? "0000" : move.text()));
            });
        }
        else if (command == "bench") {
            finish();
            bench(search);
        }
        else if (command == "eval") say("eval " + std::to_string(evaluate(game.board)));
        else if (command == "perft") {
            int depth = 1;
            input >> depth;
            say("nodes " + std::to_string(perft(game.board, depth)));
        }
    }
    finish();
}
