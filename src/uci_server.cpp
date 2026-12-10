#include "uci_server.h"

#include <iostream>
#include <mutex>
#include <streambuf>
#include <string>

#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
using Socket = SOCKET;
static void closeSocket(Socket socket) { closesocket(socket); }
#else
#include <csignal>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
using Socket = int;
constexpr Socket INVALID_SOCKET = -1;
static void closeSocket(Socket socket) { close(socket); }
#endif

class SocketBuffer : public std::streambuf {
public:
    explicit SocketBuffer(Socket socket) : socket(socket) { setg(input, input, input); }

protected:
    /**
     * Refills the read buffer from the socket.
     * @return (int) next character, or end of file when the client has gone
     */
    int underflow() override {
        int got = recv(socket, input, sizeof(input), 0);
        if (got <= 0) return traits_type::eof();
        setg(input, input, input + got);
        return traits_type::to_int_type(input[0]);
    }
    /**
     * Queues text for the next flush; safe while the search thread also writes.
     * @param text (const char*) characters to send
     * @param count (std::streamsize) number of characters
     * @return (std::streamsize) characters queued
     */
    std::streamsize xsputn(const char *text, std::streamsize count) override {
        std::lock_guard<std::mutex> lock(mutex);
        pending.append(text, (size_t)count);
        return count;
    }
    /**
     * Queues one character for the next flush.
     * @param c (int) character
     * @return (int) the character, or a non-eof value
     */
    int overflow(int c) override {
        std::lock_guard<std::mutex> lock(mutex);
        if (c != traits_type::eof()) pending.push_back((char)c);
        return traits_type::not_eof(c);
    }
    /**
     * Sends all queued text.
     * @return (int) 0 on success, -1 when the client has gone
     */
    int sync() override {
        std::lock_guard<std::mutex> lock(mutex);
        size_t at = 0;
        while (at < pending.size()) {
            int sent = send(socket, pending.data() + at, (int)(pending.size() - at), 0);
            if (sent <= 0) { pending.clear(); return -1; }
            at += (size_t)sent;
        }
        pending.clear();
        return 0;
    }

private:
    Socket socket;
    char input[4096];
    std::string pending;
    std::mutex mutex;
};

/**
 * Listens on a TCP port and runs a UCI session for each client in turn, with std::cin and std::cout bound to its socket.
 * @param port (int) port to listen on, on every interface
 * @param session (const std::function<void()>&) UCI loop that returns when the client quits or disconnects
 * @return (int) 1 when the port cannot be opened; otherwise it serves forever
 */
int serveUci(int port, const std::function<void()> &session) {
#ifdef _WIN32
    WSADATA data;
    if (WSAStartup(MAKEWORD(2, 2), &data)) { std::cerr << "cannot start sockets" << std::endl; return 1; }
#else
    std::signal(SIGPIPE, SIG_IGN);
#endif
    Socket server = socket(AF_INET, SOCK_STREAM, 0);
    int reuse = 1;
    setsockopt(server, SOL_SOCKET, SO_REUSEADDR, (const char *)&reuse, sizeof(reuse));
    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = htonl(INADDR_ANY);
    address.sin_port = htons((unsigned short)port);
    if (server == INVALID_SOCKET || bind(server, (sockaddr *)&address, sizeof(address)) || listen(server, 1)) {
        std::cerr << "cannot listen on port " << port << std::endl;
        return 1;
    }
    std::cerr << "listening for UCI on port " << port << std::endl;
    for (;;) {
        Socket client = accept(server, nullptr, nullptr);
        if (client == INVALID_SOCKET) continue;
        SocketBuffer buffer(client);
        std::streambuf *oldInput = std::cin.rdbuf(&buffer), *oldOutput = std::cout.rdbuf(&buffer);
        std::cin.clear();
        session();
        std::cout.flush();
        std::cin.rdbuf(oldInput);
        std::cout.rdbuf(oldOutput);
        std::cin.clear();
        std::cout.clear();
        closeSocket(client);
    }
}
