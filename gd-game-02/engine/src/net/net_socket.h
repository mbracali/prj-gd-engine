// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

// Online play (docs/online.md): a thin, portable, non-blocking IPv4 TCP layer
// (BSD sockets on Linux / macOS / Android, Winsock on Windows). Nothing here
// blocks the frame: every call returns at once and the session polls it.
// Added by the online face-off mod; not part of the original project.
namespace net {

// Winsock start-up (a no-op elsewhere). Safe to call more than once.
bool init(std::string& error);

class TcpSocket {
public:
    TcpSocket() = default;
    ~TcpSocket() { close(); }
    TcpSocket(const TcpSocket&) = delete;
    TcpSocket& operator=(const TcpSocket&) = delete;
    TcpSocket(TcpSocket&& o) noexcept : fd_(o.fd_) { o.fd_ = -1; }
    TcpSocket& operator=(TcpSocket&& o) noexcept;

    bool valid() const { return fd_ >= 0; }
    void close();

    // Listens on every interface (the VPN's included).
    bool listen(uint16_t port, std::string& error);
    // Starts a connection to a numeric IPv4 address or a host name; `connected()`
    // then tells when it is done.
    bool connectTo(const std::string& host, uint16_t port, std::string& error);
    // A new connection waiting on a listening socket, or an invalid socket.
    TcpSocket accept();

    enum class Connect { Pending, Done, Failed };
    // After connectTo(): whether the connection finished (Done) or failed.
    Connect connected(std::string& error);

    // Non-blocking. send / recv return the bytes moved (0 = nothing now) or -1
    // when the connection is gone.
    long send(const uint8_t* data, size_t size);
    long recv(uint8_t* data, size_t size);

    // The peer's address as text (for the log).
    std::string peer() const;

private:
    explicit TcpSocket(int fd) : fd_(fd) {}
    int fd_ = -1;
};

// This machine's IPv4 addresses (not 127.x), for the host to read out: the
// VPN's (RadminVPN's start with 26.) among them.
std::vector<std::string> localAddresses();

// A monotonic clock in nanoseconds, the same on both ends' own machines but
// with no shared origin (the session estimates the offset).
uint64_t nowNs();

}  // namespace net
