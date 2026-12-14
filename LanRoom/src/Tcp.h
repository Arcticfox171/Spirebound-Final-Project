#pragma once

#include <cstdint>
#include <string>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <netinet/in.h>
#endif

namespace lan {
namespace net {

constexpr std::size_t maxLine = 65536;
enum class Status { Pending, Ok, Closed, Error, TooLong };

class Socket {
public:
    Socket() = default;
    ~Socket() { close(); }
    Socket(const Socket&) = delete;
    Socket& operator=(const Socket&) = delete;

    bool valid() const { return handle_ != invalid; }
    void close();
    bool listenOn(std::uint16_t& port);
    bool acceptOne(Socket& other);
    Status connectTo(const std::string& ip, std::uint16_t port);
    Status checkConnect();
    bool queue(const std::string& line);
    Status flush();
    Status readLine(std::string& line);

private:
#ifdef _WIN32
    using Handle = SOCKET;
    static constexpr Handle invalid = INVALID_SOCKET;
#else
    using Handle = int;
    static constexpr Handle invalid = -1;
#endif
    Handle handle_ = invalid;
    std::string input_;
    std::string output_;
    bool create();
    bool configure();
};

}  // namespace net
}  // namespace lan
