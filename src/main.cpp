#include <cstdlib>
#include <fstream>
#include <random>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

#include "evaluation.h"
#include "search.h"
#include "self_test.h"
#include "syzygy.h"
#include "transposition_table.h"
#include "uci_server.h"

Game game;
static bool limitStrength = false;
static int limitElo = 1500;

/**
 * Finds the legal move matching a UCI string.
 * @param pos (const Position&) position
 * @param text (const std::string&) move text such as "e2e4"
 * @return (Move) the move, 0 when illegal
 */
static Move parseMove(const Position &pos, const std::string &text) {
    MoveList moves = legalMoves(pos);
    for (int i = 0; i < moves.size; i++)
        if (moveToUci(moves.list[i]) == text) return moves.list[i];
    return 0;
}

/**
 * Handles the UCI position command.
 * @param args (std::istringstream&) arguments after "position"
 */
static void setPosition(std::istringstream &args) {
    std::string token, fen;
    args >> token;
    if (token == "startpos") { fen = START_FEN; args >> token; }
    else if (token == "fen") { while (args >> token && token != "moves") fen += token + " "; }
    game.set(fen);
    if (token == "moves")
        while (args >> token) {
            Move move = parseMove(game.pos, token);
            if (!move) { std::cout << "info string illegal move " << token << ", ignoring the rest" << std::endl; break; }
            game.pos.make(move);
            game.history.push_back(game.pos.key);
        }
}

/**
 * Handles the UCI setoption command, including the search tunables.
 * @param args (std::istringstream&) arguments after "setoption"
 */
static void setOption(std::istringstream &args) {
    std::string rest;
    std::getline(args, rest);
    size_t from = rest.find("name "), at = rest.find(" value ");
    std::string name = from == std::string::npos ? "" : rest.substr(from + 5, at - from - 5), value = at == std::string::npos ? "" : rest.substr(at + 7);
    if (name == "Clear Hash") { transpositionTable.clear(); clearSearch(); return; }
    if (name == "Ponder") return;
    if (name == "Syzygy50MoveRule") { syzygy50MoveRule = value != "false"; return; }
    if (name == "UCI_LimitStrength") { limitStrength = value == "true"; strengthElo = limitStrength ? limitElo : 0; return; }
    if (name == "SyzygyPath") {
        int found = initTablebases(value == "<empty>" ? "" : value);
        if (value != "<empty>" && !value.empty()) std::cout << "info string found " << found << " tablebases, up to " << tablebasePieces << " pieces" << std::endl;
        return;
    }
    int number;
    try { number = std::stoi(value); }
    catch (const std::exception &) { std::cout << "info string bad value '" << value << "' for option " << name << std::endl; return; }
    if (name == "Hash") transpositionTable.resize(std::clamp(number, 1, 65536));
    else if (name == "Threads") numThreads = std::clamp(number, 1, 256);
    else if (name == "MultiPV") multiPv = std::clamp(number, 1, 256);
    else if (name == "UCI_Elo") { limitElo = std::clamp(number, 1320, 2900); strengthElo = limitStrength ? limitElo : 0; }
    else if (name == "Move Overhead") moveOverhead = std::clamp(number, 0, 5000);
    else if (name == "SyzygyProbeDepth") syzygyProbeDepth = std::clamp(number, 1, 100);
    else if (name == "SyzygyProbeLimit") syzygyProbeLimit = std::clamp(number, 0, 7);
    else {
        for (auto &tunable : TUNE)
            if (name == tunable.name) { tunable.value = std::clamp(number, tunable.min, tunable.max); initReductions(); return; }
        std::cout << "info string unknown option " << name << std::endl;
    }
}

/**
 * Handles the UCI go command: runs perft, or sets time limits and starts the search thread.
 * @param args (std::istringstream&) arguments after "go"
 * @param searchThread (SearchThread&) receives the running search
 */
static void go(std::istringstream &args, SearchThread &searchThread) {
    std::string token;
    long long wtime = 0, btime = 0, winc = 0, binc = 0, movetime = 0, movestogo = 0;
    int perftDepth = 0;
    bool readingMoves = false;
    SearchLimits limits;
    while (args >> token) {
        if (Move move = readingMoves ? parseMove(game.pos, token) : 0) { limits.searchMoves.push_back(move); continue; }
        readingMoves = false;
        if (token == "wtime") args >> wtime; else if (token == "btime") args >> btime;
        else if (token == "winc") args >> winc; else if (token == "binc") args >> binc;
        else if (token == "movetime") args >> movetime; else if (token == "movestogo") args >> movestogo;
        else if (token == "depth") args >> limits.depth; else if (token == "infinite") limits.infinite = true;
        else if (token == "ponder") limits.ponder = true;
        else if (token == "nodes") args >> limits.nodes; else if (token == "mate") args >> limits.mate;
        else if (token == "searchmoves") readingMoves = true;
        else if (token == "perft") args >> perftDepth;
    }
    if (perftDepth) {
        auto start = Clock::now();
        U64 nodes = perft(game.pos, perftDepth);
        long long elapsed = msSince(start);
        std::cout << "perft " << perftDepth << ": " << nodes << " (" << elapsed << " ms, " << nodes * 1000 / elapsed << " nps)" << std::endl;
        return;
    }
    long long ourTime = game.pos.side == WHITE ? wtime : btime, increment = game.pos.side == WHITE ? winc : binc;
    long long &soft = limits.soft, &hard = limits.hard;
    if (movetime) soft = hard = std::max(1LL, movetime - moveOverhead);
    else if (ourTime) {
        long long available = std::max(1LL, ourTime - moveOverhead);
        long long baseTime = movestogo ? available / (movestogo + 2) : available / 20 + increment * 3 / 4;
        soft = std::max(1LL, std::min(baseTime, available / 3));
        hard = std::max(1LL, std::min(baseTime * 3, available / 2));
        if (legalMoves(game.pos).size == 1) limits.depth = 1;
    }
    if (strengthElo) limits.nodes = limits.nodes ? std::min(limits.nodes, nodesForElo(strengthElo)) : nodesForElo(strengthElo);
    limits.scale = !movetime && ourTime;
    setLimits(limits);
    searchThread = SearchThread([] { runSearch(game, true); });
}

/**
 * Searches a fixed set of positions to a fixed depth and prints total nodes and speed.
 * @param depth (int) search depth, 13 for the reference node count
 */
static void bench(int depth) {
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
    for (auto fen : fens) {
        game.set(fen);
        transpositionTable.clear();
        SearchLimits limits;
        limits.depth = depth;
        setLimits(limits);
        runSearch(game, false);
        total += totalNodes();
    }
    silent = false;
    long long elapsed = msSince(start);
    std::cout << "bench: " << total << " nodes " << total * 1000 / elapsed << " nps " << elapsed << " ms" << std::endl;
}

/**
 * Prints the eval parameters, one "group mg eg" line each; the tuner freezes by group.
 */
static void dumpParams() {
    for (int i = 0; i < PARAM_COUNT; i++) {
        std::string group = i < P_MOBILITY ? "pst" : i < P_DANGER_QUEEN ? "mobility" + std::to_string((i - P_MOBILITY) / 28)
                          : i < P_PASSED ? "danger" : i < P_DOUBLED ? "passed" : "scalar";
        std::cout << group << ' ' << PARAMS[i].mg << ' ' << PARAMS[i].eg << '\n';
    }
}

/**
 * Prints "result phase idx:coef..." for each quiet "fen|result" line on stdin, for offline tuning.
 */
static void trace() {
    std::string line;
    std::vector<int> coefs(PARAM_COUNT);
    while (std::getline(std::cin, line)) {
        size_t separator = line.find('|');
        if (separator == std::string::npos) continue;
        Position pos;
        pos.setFen(line.substr(0, separator));
        if (pos.inCheck()) continue;
        MoveList moves;
        pos.generate(moves, true);
        bool noisy = false;
        for (int i = 0; i < moves.size && !noisy; i++) noisy = movePromo(moves.list[i]) || pos.see(moves.list[i], 1);
        if (noisy) continue;
        std::fill(coefs.begin(), coefs.end(), 0);
        evaluate(pos, nullptr, coefs.data());
        std::cout << line.substr(separator + 1) << ' ' << std::min(pos.phase, 24);
        for (int i = 0; i < PARAM_COUNT; i++)
            if (coefs[i]) std::cout << ' ' << i << ':' << coefs[i];
        std::cout << '\n';
    }
}

struct __attribute__((packed)) DataRecord { U64 occupied; uint8_t pieces[16]; int16_t score; uint8_t result, side; };

/**
 * Plays self-play games at a fixed node count and appends each quiet position with its white-relative score and result.
 * @param games (int) games to play
 * @param seed (unsigned) seed for the random opening plies
 * @param path (const char*) binary output file
 * @param nodes (U64) nodes per move
 */
static void datagen(int games, unsigned seed, const char *path, U64 nodes) {
    std::ofstream out(path, std::ios::binary | std::ios::app);
    std::mt19937 random(seed);
    silent = true;
    for (int played = 0; played < games;) {
        game.set(START_FEN);
        transpositionTable.clear(); clearSearch();
        for (int ply = 8 + random() % 2; ply > 0 && legalMoves(game.pos).size; ply--) {
            MoveList moves = legalMoves(game.pos);
            game.pos.make(moves.list[random() % moves.size]);
            game.history.push_back(game.pos.key);
        }
        if (!legalMoves(game.pos).size) continue;
        SearchLimits limits;
        limits.nodes = nodes;
        setLimits(limits);
        runSearch(game, false);
        if (std::abs(lastScore()) > 300) continue;
        std::vector<DataRecord> records;
        int result = 1, drawPlies = 0, winPlies = 0;
        for (;;) {
            MoveList legal = legalMoves(game.pos);
            if (!legal.size) { result = game.pos.inCheck() ? (game.pos.side == WHITE ? 0 : 2) : 1; break; }
            if (game.pos.halfmoves >= 100 || std::count(game.history.begin(), game.history.end(), game.pos.key) >= 3 || popCount(game.pos.allPieces()) <= 2) break;
            setLimits(limits);
            Move best = runSearch(game, false);
            int score = lastScore(), white = game.pos.side == WHITE ? score : -score;
            winPlies = std::abs(score) >= 2000 ? winPlies + 1 : 0;
            drawPlies = game.history.size() > 80 && std::abs(score) <= 10 ? drawPlies + 1 : 0;
            if (winPlies >= 4) { result = white > 0 ? 2 : 0; break; }
            if (drawPlies >= 10) break;
            if (!game.pos.inCheck() && game.pos.captured(best) < 0 && !movePromo(best) && std::abs(score) < MATE_BOUND) {
                DataRecord record{game.pos.allPieces(), {}, (int16_t)white, 0, (uint8_t)game.pos.side};
                int count = 0;
                for (U64 bits = record.occupied; bits; count++) { int sq = popLowest(bits); record.pieces[count / 2] |= game.pos.board[sq] << (count % 2 * 4); }
                records.push_back(record);
            }
            game.pos.make(best);
            game.history.push_back(game.pos.key);
        }
        for (auto &record : records) record.result = result;
        out.write(reinterpret_cast<const char *>(records.data()), records.size() * sizeof(DataRecord));
        out.flush();
        played++;
    }
}

static SearchThread searchThread;

/**
 * Stops and joins the running search, if any.
 */
static void joinSearch() {
    if (searchThread.joinable()) { stopFlag = true; infiniteSearch = false; searchThread.join(); }
}

/**
 * Prints the board, the legal moves and whether the game is over, for front ends without move rules.
 */
static void printState() {
    const Position &pos = game.pos;
    std::string board(64, '.');
    for (int sq = 0; sq < 64; sq++)
        if (pos.board[sq] != EMPTY) board[sq] = "PNBRQKpnbrqk"[pos.board[sq]];
    MoveList moves = legalMoves(pos);
    std::cout << "board " << board << ' ' << (pos.side == WHITE ? 'w' : 'b') << "\nlegal";
    for (int i = 0; i < moves.size; i++) std::cout << ' ' << moveToUci(moves.list[i]);
    U64 heavy = 0, minors = 0;
    for (int color = 0; color < 2; color++) {
        heavy |= pos.pieceBB[color][PAWN] | pos.pieceBB[color][ROOK] | pos.pieceBB[color][QUEEN];
        minors |= pos.pieceBB[color][KNIGHT] | pos.pieceBB[color][BISHOP];
    }
    bool drawn = pos.halfmoves >= 100 || std::count(game.history.begin(), game.history.end(), pos.key) >= 3 || (!heavy && popCount(minors) <= 1);
    const char *status = !moves.size ? (pos.inCheck() ? "checkmate" : "stalemate") : drawn ? "draw" : pos.inCheck() ? "check" : "playing";
    std::cout << "\nstatus " << status << std::endl;
}

/**
 * Runs one UCI command line.
 * @param line (std::string) the command
 * @return (bool) false after quit
 */
static bool handleCommand(std::string line) {
    if (!line.empty() && line.back() == '\r') line.pop_back();
    std::istringstream args(line);
    std::string command; args >> command;
    if (command == "uci") {
        std::cout << "id name Bilota\nid author the Bilota authors\n"
                  << "option name Hash type spin default 64 min 1 max 65536\n"
                  << "option name Threads type spin default 1 min 1 max 256\n"
                  << "option name Ponder type check default false\n"
                  << "option name MultiPV type spin default 1 min 1 max 256\n"
                  << "option name UCI_LimitStrength type check default false\n"
                  << "option name UCI_Elo type spin default 1500 min 1320 max 2900\n"
                  << "option name Move Overhead type spin default 50 min 0 max 5000\n"
                  << "option name Clear Hash type button\n"
                  << "option name SyzygyPath type string default <empty>\n"
                  << "option name SyzygyProbeDepth type spin default 1 min 1 max 100\n"
                  << "option name Syzygy50MoveRule type check default true\n"
                  << "option name SyzygyProbeLimit type spin default 7 min 0 max 7\n";
        for (auto &tunable : TUNE) std::cout << "option name " << tunable.name << " type spin default " << tunable.value << " min " << tunable.min << " max " << tunable.max << '\n';
        std::cout << "uciok" << std::endl;
    } else if (command == "isready") std::cout << "readyok" << std::endl;
    else if (command == "ucinewgame") { joinSearch(); transpositionTable.clear(); clearSearch(); }
    else if (command == "setoption") { joinSearch(); setOption(args); }
    else if (command == "position") { joinSearch(); setPosition(args); }
    else if (command == "go") { joinSearch(); go(args, searchThread); }
    else if (command == "stop") joinSearch();
    else if (command == "ponderhit") ponderHit();
    else if (command == "quit") { joinSearch(); return false; }
    else if (command == "eval") std::cout << "eval (stm): " << evaluate(game.pos) << std::endl;
    else if (command == "state") { joinSearch(); printState(); }
    else if (command == "bench") { joinSearch(); int depth; bench(args >> depth ? std::max(1, depth) : 13); }
    return true;
}

/**
 * Reads UCI commands from std::cin until quit or end of input, answering on std::cout.
 */
static void uciLoop() {
    std::string line;
    while (std::getline(std::cin, line) && handleCommand(line)) {}
    joinSearch();
}

static const char PLAY_PAGE[] = {
#embed "../ui/play.html"
};

/**
 * Answers one HTTP request: GET serves the play page, POST /uci runs the body's UCI commands and returns their output once any search ends.
 */
static void httpSession() {
    std::string request, header;
    std::getline(std::cin, request);
    size_t length = 0;
    while (std::getline(std::cin, header) && header != "\r" && !header.empty())
        if (header.rfind("Content-Length:", 0) == 0) length = std::stoul(header.substr(15));
    std::string body(length, '\0'), type = "text/plain", content;
    std::cin.read(body.data(), (std::streamsize)length);
    if (request.rfind("POST /uci ", 0) == 0) {
        std::ostringstream output;
        std::streambuf *socket = std::cout.rdbuf(output.rdbuf());
        std::istringstream commands(body);
        std::string line;
        while (std::getline(commands, line)) handleCommand(line);
        if (searchThread.joinable()) searchThread.join();
        std::cout.rdbuf(socket);
        content = output.str();
    } else {
        type = "text/html; charset=utf-8";
        content.assign(PLAY_PAGE, sizeof(PLAY_PAGE));
    }
    std::cout << "HTTP/1.1 200 OK\r\nContent-Type: " << type << "\r\nContent-Length: " << content.size()
              << "\r\nCache-Control: no-store\r\nConnection: close\r\n\r\n" << content << std::flush;
}

/**
 * Reads UCI commands from stdin; a first argument of "bench", "trace", "params" or "selftest" runs that tool and exits, "listen <port>" serves UCI over TCP, and "play [port]" serves a local page to play against the engine.
 * @param argc (int) argument count
 * @param argv (char**) arguments
 * @return (int) exit code
 */
int main(int argc, char **argv) {
    std::ios::sync_with_stdio(false);
    initTables(); initEval(); initReductions();
    transpositionTable.resize(64);
    game.set(START_FEN);
    std::string mode = argc > 1 ? argv[1] : "";
    if (mode == "bench") { bench(argc > 2 ? std::max(1, std::atoi(argv[2])) : 13); return 0; }
    if (mode == "trace") { trace(); return 0; }
    if (mode == "params") { dumpParams(); return 0; }
    if (mode == "datagen" && argc > 4) { datagen(std::atoi(argv[2]), (unsigned)std::atoi(argv[3]), argv[4], argc > 5 ? std::atoll(argv[5]) : 8000); return 0; }
    if (mode == "selftest") return runSelfTests(argc > 2 ? argv[2] : std::getenv("BILOTA_SYZYGY") ? std::getenv("BILOTA_SYZYGY") : "") ? 1 : 0;
    if (mode == "listen") {
        int port = argc > 2 ? std::atoi(argv[2]) : 0;
        if (port < 1 || port > 65535) { std::cerr << "usage: bilota listen <port>" << std::endl; return 1; }
        std::cerr << "listening for UCI on port " << port << std::endl;
        return serve(port, false, uciLoop);
    }
    if (mode == "play") {
        int port = argc > 2 ? std::atoi(argv[2]) : 8080;
        std::cerr << "open localhost:" << port << " in a browser to play" << std::endl;
        return serve(port, true, httpSession);
    }
    uciLoop();
    return 0;
}
