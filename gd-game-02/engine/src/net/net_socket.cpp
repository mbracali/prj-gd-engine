// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#include "net/net_socket.h"

#include <algorithm>
#include <chrono>
#include <cstring>

#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
using socklen = int;
#define GD_CLOSE closesocket
#define GD_ERRNO WSAGetLastError()
#define GD_WOULDBLOCK(e) ((e) == WSAEWOULDBLOCK)
#define GD_INPROGRESS(e) ((e) == WSAEWOULDBLOCK)
#else
#include <arpa/inet.h>
#include <cerrno>
#include <fcntl.h>
#include <ifaddrs.h>
#include <netdb.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <sys/socket.h>
#include <sys/types.h>
#include <unistd.h>
using socklen = socklen_t;
using SOCKET = int;  // Winsock's type, so one code path serves both
#define GD_CLOSE ::close
#define GD_ERRNO errno
#define GD_WOULDBLOCK(e) ((e) == EAGAIN || (e) == EWOULDBLOCK || (e) == EINTR)
#define GD_INPROGRESS(e) ((e) == EINPROGRESS || (e) == EINTR)
#endif

namespace net {

namespace {

std::string errorText(const char* what, int code) {
    return std::string(what) + " (erro " + std::to_string(code) + ")";
}

bool makeNonBlocking(int fd) {
#ifdef _WIN32
    u_long mode = 1;
    return ioctlsocket(SOCKET(fd), FIONBIO, &mode) == 0;
#else
    const int flags = fcntl(fd, F_GETFL, 0);
    return flags >= 0 && fcntl(fd, F_SETFL, flags | O_NONBLOCK) == 0;
#endif
}

void tune(int fd) {
    // Tiny messages must leave at once (no Nagle); a dead peer must be noticed.
    int one = 1;
    setsockopt(SOCKET(fd), IPPROTO_TCP, TCP_NODELAY, reinterpret_cast<const char*>(&one), sizeof one);
    setsockopt(SOCKET(fd), SOL_SOCKET, SO_KEEPALIVE, reinterpret_cast<const char*>(&one), sizeof one);
#ifdef SO_NOSIGPIPE
    setsockopt(fd, SOL_SOCKET, SO_NOSIGPIPE, &one, sizeof one);
#endif
}

}  // namespace

bool init(std::string& error) {
#ifdef _WIN32
    static bool done = false;
    if (done) return true;
    WSADATA data;
    const int rc = WSAStartup(MAKEWORD(2, 2), &data);
    if (rc != 0) {
        error = errorText("o Winsock não pôde iniciar", rc);
        return false;
    }
    done = true;
#else
    (void)error;
#endif
    return true;
}

std::vector<std::string> localAddresses() {
    std::vector<std::string> out;
    auto add = [&](const in_addr& a) {
        char text[64] = {};
        if (!inet_ntop(AF_INET, &a, text, sizeof text)) return;
        const std::string s = text;
        if (s.rfind("127.", 0) == 0 || s.rfind("169.254.", 0) == 0 || s == "0.0.0.0") return;
        if (std::find(out.begin(), out.end(), s) == out.end()) out.push_back(s);
    };
#ifdef _WIN32
    std::string err;
    if (!init(err)) return out;
    char name[256] = {};
    if (gethostname(name, sizeof name) != 0) return out;
    addrinfo hints{};
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_STREAM;
    addrinfo* res = nullptr;
    if (getaddrinfo(name, nullptr, &hints, &res) == 0) {
        for (addrinfo* p = res; p; p = p->ai_next) add(reinterpret_cast<sockaddr_in*>(p->ai_addr)->sin_addr);
        freeaddrinfo(res);
    }
#else
    ifaddrs* list = nullptr;
    if (getifaddrs(&list) == 0) {
        for (ifaddrs* p = list; p; p = p->ifa_next)
            if (p->ifa_addr && p->ifa_addr->sa_family == AF_INET && (p->ifa_flags & 1u /*IFF_UP*/))
                add(reinterpret_cast<sockaddr_in*>(p->ifa_addr)->sin_addr);
        freeifaddrs(list);
    }
#endif
    // The VPN's address first: that is the one a friend types.
    std::stable_sort(out.begin(), out.end(), [](const std::string& a, const std::string& b) {
        return (a.rfind("26.", 0) == 0) > (b.rfind("26.", 0) == 0);
    });
    return out;
}

uint64_t nowNs() {
    using namespace std::chrono;
    return uint64_t(duration_cast<nanoseconds>(steady_clock::now().time_since_epoch()).count());
}

TcpSocket& TcpSocket::operator=(TcpSocket&& o) noexcept {
    if (this != &o) {
        close();
        fd_ = o.fd_;
        o.fd_ = -1;
    }
    return *this;
}

void TcpSocket::close() {
    if (fd_ >= 0) GD_CLOSE(SOCKET(fd_));
    fd_ = -1;
}

bool TcpSocket::listen(uint16_t port, std::string& error) {
    if (!init(error)) return false;
    close();
    const int fd = int(::socket(AF_INET, SOCK_STREAM, 0));
    if (fd < 0) {
        error = errorText("não foi possível criar o soquete", GD_ERRNO);
        return false;
    }
    int one = 1;
    setsockopt(SOCKET(fd), SOL_SOCKET, SO_REUSEADDR, reinterpret_cast<const char*>(&one), sizeof one);
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_ANY);
    addr.sin_port = htons(port);
    if (::bind(SOCKET(fd), reinterpret_cast<sockaddr*>(&addr), sizeof addr) != 0) {
        error = errorText(("a porta " + std::to_string(port) + " está em uso ou bloqueada").c_str(), GD_ERRNO);
        GD_CLOSE(SOCKET(fd));
        return false;
    }
    if (::listen(SOCKET(fd), 1) != 0 || !makeNonBlocking(fd)) {
        error = errorText("não foi possível escutar a porta", GD_ERRNO);
        GD_CLOSE(SOCKET(fd));
        return false;
    }
    fd_ = fd;
    return true;
}

bool TcpSocket::connectTo(const std::string& host, uint16_t port, std::string& error) {
    if (!init(error)) return false;
    close();
    addrinfo hints{};
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_STREAM;
    addrinfo* res = nullptr;
    if (getaddrinfo(host.c_str(), std::to_string(port).c_str(), &hints, &res) != 0 || !res) {
        error = "não encontrei '" + host + "': confira o endereço IP";
        return false;
    }
    const int fd = int(::socket(res->ai_family, res->ai_socktype, res->ai_protocol));
    if (fd < 0 || !makeNonBlocking(fd)) {
        error = errorText("não foi possível criar o soquete", GD_ERRNO);
        if (fd >= 0) GD_CLOSE(SOCKET(fd));
        freeaddrinfo(res);
        return false;
    }
    tune(fd);
    const int rc = ::connect(SOCKET(fd), res->ai_addr, socklen(res->ai_addrlen));
    freeaddrinfo(res);
    if (rc != 0 && !GD_INPROGRESS(GD_ERRNO)) {
        error = errorText("não foi possível conectar", GD_ERRNO);
        GD_CLOSE(SOCKET(fd));
        return false;
    }
    fd_ = fd;
    return true;
}

TcpSocket TcpSocket::accept() {
    if (fd_ < 0) return {};
    sockaddr_in addr{};
    socklen len = sizeof addr;
    const int fd = int(::accept(SOCKET(fd_), reinterpret_cast<sockaddr*>(&addr), &len));
    if (fd < 0) return {};
    if (!makeNonBlocking(fd)) {
        GD_CLOSE(SOCKET(fd));
        return {};
    }
    tune(fd);
    return TcpSocket(fd);
}

TcpSocket::Connect TcpSocket::connected(std::string& error) {
    if (fd_ < 0) return Connect::Failed;
#ifdef _WIN32
    fd_set wr, ex;
    // Separate statements: with MinGW FD_SET is a do { } while (0) macro, which a comma cannot join.
    FD_ZERO(&wr);
    FD_ZERO(&ex);
    FD_SET(SOCKET(fd_), &wr);
    FD_SET(SOCKET(fd_), &ex);
    timeval tv{0, 0};
    const int n = select(0, nullptr, &wr, &ex, &tv);
    if (n == 0) return Connect::Pending;
#else
    pollfd p{fd_, POLLOUT, 0};
    const int n = ::poll(&p, 1, 0);
    if (n == 0) return Connect::Pending;
#endif
    int soError = 0;
    socklen len = sizeof soError;
    getsockopt(SOCKET(fd_), SOL_SOCKET, SO_ERROR, reinterpret_cast<char*>(&soError), &len);
    if (n < 0 || soError != 0) {
        error = soError == 0 ? "a conexão falhou"
                             : errorText("ninguém respondeu nesse endereço (o anfitrião está esperando? a VPN está ligada?)", soError);
        return Connect::Failed;
    }
    return Connect::Done;
}

long TcpSocket::send(const uint8_t* data, size_t size) {
    if (fd_ < 0) return -1;
#ifdef MSG_NOSIGNAL
    constexpr int flags = MSG_NOSIGNAL;
#else
    constexpr int flags = 0;
#endif
    const auto n = ::send(SOCKET(fd_), reinterpret_cast<const char*>(data), int(size), flags);
    if (n >= 0) return long(n);
    return GD_WOULDBLOCK(GD_ERRNO) ? 0 : -1;
}

long TcpSocket::recv(uint8_t* data, size_t size) {
    if (fd_ < 0) return -1;
    const auto n = ::recv(SOCKET(fd_), reinterpret_cast<char*>(data), int(size), 0);
    if (n > 0) return long(n);
    if (n == 0) return -1;  // the peer closed
    return GD_WOULDBLOCK(GD_ERRNO) ? 0 : -1;
}

std::string TcpSocket::peer() const {
    if (fd_ < 0) return {};
    sockaddr_in addr{};
    socklen len = sizeof addr;
    if (getpeername(SOCKET(fd_), reinterpret_cast<sockaddr*>(&addr), &len) != 0) return {};
    char text[64] = {};
    inet_ntop(AF_INET, &addr.sin_addr, text, sizeof text);
    return std::string(text) + ":" + std::to_string(ntohs(addr.sin_port));
}

}  // namespace net
