#include <iostream>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

#include "eval.h"
#include "search.h"
#include "tt.h"

Game game;

/**
 * Finds the legal move matching a UCI string.
 * @param pos (const Position&) position
 * @param text (const std::string&) move text such as "e2e4"
 * @return (Move) the move, 0 when illegal
 */
static Move parseMove(const Position &pos, const std::string &text) {
    MoveList moves = legalMoves(pos);
    for (int i = 0; i < moves.size; i++)
        if (moveStr(moves.move[i]) == text) return moves.move[i];
    return 0;
}

/**
 * Handles the UCI position command.
 * @param ss (std::istringstream&) arguments after "position"
 */
static void setPosition(std::istringstream &ss) {
    std::string token, fen;
    ss >> token;
    if (token == "startpos") { fen = START_FEN; ss >> token; }
    else if (token == "fen") { while (ss >> token && token != "moves") fen += token + " "; }
    game.set(fen);
    if (token == "moves")
        while (ss >> token) {
            Move m = parseMove(game.pos, token);
            if (!m) break;
            game.pos.make(m);
            game.history.push_back(game.pos.key);
        }
}

/**
 * Handles the UCI setoption command, including the search tunables.
 * @param ss (std::istringstream&) arguments after "setoption"
 */
static void setOption(std::istringstream &ss) {
    std::string rest;
    std::getline(ss, rest);
    size_t from = rest.find("name ") + 5, at = rest.find(" value ");
    std::string name = rest.substr(from, at - from), value = at == std::string::npos ? "" : rest.substr(at + 7);
    if (name == "Hash") tt.resize(std::stoul(value));
    else if (name == "Threads") numThreads = std::max(1, std::stoi(value));
    else if (name == "Move Overhead") moveOverhead = std::max(0, std::stoi(value));
    else
        for (auto &tunable : TUNE)
            if (name == tunable.name) { tunable.value = std::clamp(std::stoi(value), tunable.min, tunable.max); initLMR(); }
}

/**
 * Handles the UCI go command: runs perft, or sets time limits and starts the search thread.
 * @param ss (std::istringstream&) arguments after "go"
 * @param searchThread (std::thread&) receives the running search
 */
static void go(std::istringstream &ss, std::thread &searchThread) {
    std::string token;
    long long wtime = 0, btime = 0, winc = 0, binc = 0, movetime = 0, movestogo = 0;
    int depth = MAXPLY - 1, perftDepth = 0;
    bool infinite = false;
    while (ss >> token) {
        if (token == "wtime") ss >> wtime; else if (token == "btime") ss >> btime;
        else if (token == "winc") ss >> winc; else if (token == "binc") ss >> binc;
        else if (token == "movetime") ss >> movetime; else if (token == "movestogo") ss >> movestogo;
        else if (token == "depth") ss >> depth; else if (token == "infinite") infinite = true;
        else if (token == "perft") ss >> perftDepth;
    }
    if (perftDepth) {
        auto start = Clock::now();
        U64 n = perft(game.pos, perftDepth);
        long long ms = msSince(start);
        std::cout << "perft " << perftDepth << ": " << n << " (" << ms << " ms, " << n * 1000 / ms << " nps)" << std::endl;
        return;
    }
    long long mytime = game.pos.side == WHITE ? wtime : btime, inc = game.pos.side == WHITE ? winc : binc;
    long long soft = 0, hard = 0;
    if (movetime) soft = hard = std::max(1LL, movetime - moveOverhead);
    else if (mytime) {
        long long avail = std::max(1LL, mytime - moveOverhead);
        long long base = movestogo ? avail / (movestogo + 2) : avail / 20 + inc * 3 / 4;
        soft = std::max(1LL, std::min(base, avail / 3));
        hard = std::max(1LL, std::min(base * 3, avail / 2));
    }
    setLimits(depth, soft, hard, infinite, !movetime && mytime);
    searchThread = std::thread([] { runSearch(game, true); });
}

/**
 * Searches a fixed set of positions to depth 13 and prints total nodes and speed.
 */
static void bench() {
    const char *fens[] = {
        START_FEN,
        "r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1",
        "8/2p5/3p4/KP5r/1R3p1k/8/4P1P1/8 w - - 0 1",
        "r1bq1rk1/pp2bppp/2n1pn2/3p4/2PP4/2N1PN2/PP3PPP/R2QKB1R w KQ - 0 8",
        "r3k2r/Pppp1ppp/1b3nbN/nP6/BBP1P3/q4N2/Pp1P2PP/R2Q1RK1 w kq - 0 1",
        "r4rk1/1pp1qppp/p1np1n2/2b1p1B1/2B1P1b1/P1NP1N2/1PP1QPPP/R4RK1 w - - 0 10"};
    silent = true;
    U64 total = 0;
    auto start = Clock::now();
    for (auto f : fens) {
        game.set(f);
        tt.clear();
        setLimits(13, 0, 0, false, false);
        runSearch(game, false);
        total += totalNodes();
    }
    silent = false;
    long long ms = msSince(start);
    std::cout << "bench: " << total << " nodes " << total * 1000 / ms << " nps " << ms << " ms" << std::endl;
}

/**
 * Prints the eval parameters, one "group mg eg" line each; the tuner freezes by group.
 */
static void dumpParams() {
    for (int i = 0; i < NPARAMS; i++) {
        std::string group = i < P_MOB ? "pst" : i < P_DANGER_Q ? "mobility" + std::to_string((i - P_MOB) / 28)
                          : i < P_PASSED ? "danger" : i < P_DOUBLED ? "passed" : "scalar";
        std::cout << group << ' ' << PARAMS[i].mg << ' ' << PARAMS[i].eg << '\n';
    }
}

/**
 * Prints "result phase idx:coef..." for each quiet "fen|result" line on stdin, for offline tuning.
 */
static void trace() {
    std::string line;
    std::vector<int> coefs(NPARAMS);
    while (std::getline(std::cin, line)) {
        size_t bar = line.find('|');
        if (bar == std::string::npos) continue;
        Position pos;
        pos.setFen(line.substr(0, bar));
        if (pos.inCheck()) continue;
        MoveList moves;
        pos.generate(moves, true);
        bool noisy = false;
        for (int i = 0; i < moves.size && !noisy; i++) noisy = movePromo(moves.move[i]) || pos.see(moves.move[i], 1);
        if (noisy) continue;
        std::fill(coefs.begin(), coefs.end(), 0);
        evaluate(pos, nullptr, coefs.data());
        std::cout << line.substr(bar + 1) << ' ' << std::min(pos.phase, 24);
        for (int i = 0; i < NPARAMS; i++)
            if (coefs[i]) std::cout << ' ' << i << ':' << coefs[i];
        std::cout << '\n';
    }
}

/**
 * Reads UCI commands from stdin; a first argument of "bench", "trace" or "params" runs that tool and exits.
 * @param argc (int) argument count
 * @param argv (char**) arguments
 * @return (int) exit code
 */
int main(int argc, char **argv) {
    std::ios::sync_with_stdio(false);
    initTables(); initEval(); initLMR();
    tt.resize(64);
    game.set(START_FEN);
    std::string mode = argc > 1 ? argv[1] : "";
    if (mode == "bench") { bench(); return 0; }
    if (mode == "trace") { trace(); return 0; }
    if (mode == "params") { dumpParams(); return 0; }
    std::thread searchThread;
    auto joinSearch = [&] { if (searchThread.joinable()) { stopFlag = true; infiniteSearch = false; searchThread.join(); } };
    std::string line;
    while (std::getline(std::cin, line)) {
        std::istringstream ss(line);
        std::string command; ss >> command;
        if (command == "uci") {
            std::cout << "id name Bilota\nid author the Bilota authors\n"
                      << "option name Hash type spin default 64 min 1 max 65536\n"
                      << "option name Threads type spin default 1 min 1 max 256\n"
                      << "option name Move Overhead type spin default 50 min 0 max 5000\n";
            for (auto &tunable : TUNE) std::cout << "option name " << tunable.name << " type spin default " << tunable.value << " min " << tunable.min << " max " << tunable.max << '\n';
            std::cout << "uciok" << std::endl;
        } else if (command == "isready") std::cout << "readyok" << std::endl;
        else if (command == "ucinewgame") { joinSearch(); tt.clear(); clearSearch(); }
        else if (command == "setoption") { joinSearch(); setOption(ss); }
        else if (command == "position") { joinSearch(); setPosition(ss); }
        else if (command == "go") { joinSearch(); go(ss, searchThread); }
        else if (command == "stop") joinSearch();
        else if (command == "quit") { joinSearch(); break; }
        else if (command == "eval") std::cout << "eval (stm): " << evaluate(game.pos) << std::endl;
        else if (command == "bench") { joinSearch(); bench(); }
    }
    joinSearch();
    return 0;
}
