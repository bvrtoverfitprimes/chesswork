#include "board.h"

#include <iostream>
#include <sstream>

std::uint64_t perft(const Board& board, int depth) {
    if (depth == 0) return 1;
    MoveList moves = board.legalMoves();
    if (depth == 1) return moves.size;
    std::uint64_t nodes = 0;
    for (Move move : moves) {
        Board next = board;
        next.play(move);
        nodes += perft(next, depth - 1);
    }
    return nodes;
}

Board parsePosition(std::istringstream& input) {
    std::string word, fen;
    input >> word;
    if (word == "fen")
        while (input >> word && word != "moves") fen += word + ' ';
    else input >> word;

    Board board(fen.empty() ? startFen : fen);
    while (input >> word)
        for (Move move : board.legalMoves())
            if (move.text() == word) {
                board.play(move);
                break;
            }
    return board;
}

int main() {
    initAttacks();
    Board board;
    std::string text;
    while (std::getline(std::cin, text)) {
        std::istringstream input(text);
        std::string command;
        input >> command;
        if (command == "uci") std::cout << "id name Birbal 00.00\nid author Himaghna\nuciok" << std::endl;
        else if (command == "isready") std::cout << "readyok" << std::endl;
        else if (command == "position") board = parsePosition(input);
        else if (command == "perft") {
            int depth = 1;
            input >> depth;
            std::cout << "nodes " << perft(board, depth) << std::endl;
        }
        else if (command == "quit") break;
    }
}
