#include "Tcp.h"
#include "lan/Session.h"

#ifdef _WIN32
#include <windows.h>
#include <iphlpapi.h>
#else
#include <arpa/inet.h>
#include <cerrno>
#include <fcntl.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

namespace lan {

std::vector<std::string> localIPv4Addresses() {
    std::vector<std::string> addresses;
#ifdef _WIN32
    ULONG size = 0;
    if (GetAdaptersInfo(nullptr, &size) != ERROR_BUFFER_OVERFLOW) return addresses;
    std::vector<unsigned char> buffer(size);
    auto* list = reinterpret_cast<IP_ADAPTER_INFO*>(buffer.data());
    if (GetAdaptersInfo(list, &size) != ERROR_SUCCESS) return addresses;
    for (auto* adapter = list; adapter; adapter = adapter->Next) {
        for (auto* ip = &adapter->IpAddressList; ip; ip = ip->Next) {
            std::string address = ip->IpAddress.String;
            if (address != "0.0.0.0" && address.compare(0, 4, "127.") != 0)
                addresses.push_back(address);
        }
    }
#else
    ifaddrs* list = nullptr;
    if (getifaddrs(&list) != 0) return addresses;
    for (auto* item = list; item; item = item->ifa_next) {
        if (!item->ifa_addr || item->ifa_addr->sa_family != AF_INET ||
            !(item->ifa_flags & IFF_UP) || (item->ifa_flags & IFF_LOOPBACK)) continue;
        const auto* ip = reinterpret_cast<const sockaddr_in*>(item->ifa_addr);
        char address[INET_ADDRSTRLEN];
        if (inet_ntop(AF_INET, &ip->sin_addr, address, sizeof(address))) addresses.emplace_back(address);
    }
    freeifaddrs(list);
#endif
    return addresses;
}

namespace net {
namespace {
#ifdef _WIN32
struct Winsock {
    WSADATA data{};
    bool ready = WSAStartup(MAKEWORD(2, 2), &data) == 0;
    ~Winsock() { if (ready) WSACleanup(); }
};
using Length = int;
bool retryable() {
    const int error = WSAGetLastError();
    return error == WSAEWOULDBLOCK || error == WSAEINPROGRESS || error == WSAEINTR;
}
#else
using Length = socklen_t;
bool retryable() {
    return errno == EAGAIN || errno == EWOULDBLOCK || errno == EINPROGRESS || errno == EINTR;
}
#endif
}  // namespace

void Socket::close() {
    if (valid()) {
#ifdef _WIN32
        closesocket(handle_);
#else
        ::close(handle_);
#endif
        handle_ = invalid;
    }
    input_.clear();
    output_.clear();
}

bool Socket::configure() {
#ifdef _WIN32
    u_long enabled = 1;
    return ioctlsocket(handle_, FIONBIO, &enabled) == 0;
#else
    const int flags = fcntl(handle_, F_GETFL, 0);
    return flags >= 0 && fcntl(handle_, F_SETFL, flags | O_NONBLOCK) == 0;
#endif
}

bool Socket::create() {
    close();
#ifdef _WIN32
    static Winsock runtime;
    if (!runtime.ready) return false;
#endif
    handle_ = ::socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (valid() && configure()) return true;
    close();
    return false;
}

bool Socket::listenOn(std::uint16_t& port) {
    if (!create()) return false;
    const int enabled = 1;
#ifdef _WIN32
    const int option = SO_EXCLUSIVEADDRUSE;
#else
    const int option = SO_REUSEADDR;
#endif
    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = htonl(INADDR_ANY);
    address.sin_port = htons(port);
    Length size = sizeof(address);
    if (setsockopt(handle_, SOL_SOCKET, option, reinterpret_cast<const char*>(&enabled),
                   sizeof(enabled)) != 0 ||
        ::bind(handle_, reinterpret_cast<sockaddr*>(&address), size) != 0 ||
        ::listen(handle_, 4) != 0 ||
        getsockname(handle_, reinterpret_cast<sockaddr*>(&address), &size) != 0) {
        close();
        return false;
    }
    port = ntohs(address.sin_port);
    return true;
}

bool Socket::acceptOne(Socket& other) {
    if (other.valid()) return false;
    other.handle_ = ::accept(handle_, nullptr, nullptr);
    if (!other.valid()) return false;
    if (other.configure()) return true;
    other.close();
    return false;
}

Status Socket::connectTo(const std::string& ip, std::uint16_t port) {
    if (!create()) return Status::Error;
    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_port = htons(port);
    if (ip.find('\0') != std::string::npos ||
        inet_pton(AF_INET, ip.c_str(), &address.sin_addr) != 1) return Status::Error;
    if (::connect(handle_, reinterpret_cast<sockaddr*>(&address), sizeof(address)) == 0)
        return Status::Ok;
    return retryable() ? Status::Pending : Status::Error;
}

Status Socket::checkConnect() {
#ifdef _WIN32
    fd_set writable, failed;
    FD_ZERO(&writable);
    FD_ZERO(&failed);
    FD_SET(handle_, &writable);
    FD_SET(handle_, &failed);
    timeval timeout{};
    const int count = select(0, nullptr, &writable, &failed, &timeout);
#else
    pollfd descriptor{handle_, POLLOUT, 0};
    const int count = ::poll(&descriptor, 1, 0);
#endif
    if (count == 0 || (count < 0 && retryable())) return Status::Pending;
    if (count < 0) return Status::Error;
    int error = 0;
    Length length = sizeof(error);
    if (getsockopt(handle_, SOL_SOCKET, SO_ERROR, reinterpret_cast<char*>(&error), &length) != 0)
        return Status::Error;
    return error == 0 ? Status::Ok : Status::Error;
}

bool Socket::queue(const std::string& line) {
    if (!valid() || line.empty() || line.size() > maxLine ||
        line.find_first_of("\r\n\0", 0, 3) != std::string::npos ||
        output_.size() + line.size() + 1 > maxLine * 4) return false;
    output_ += line;
    output_ += '\n';
    return true;
}

Status Socket::flush() {
    if (output_.empty()) return Status::Ok;
#ifdef _WIN32
    const int flags = 0;
#else
    const int flags = MSG_NOSIGNAL;
#endif
    const auto sent = ::send(handle_, output_.data(), static_cast<int>(output_.size()), flags);
    if (sent < 0) return retryable() ? Status::Pending : Status::Error;
    if (sent == 0) return Status::Closed;
    output_.erase(0, static_cast<std::size_t>(sent));
    return output_.empty() ? Status::Ok : Status::Pending;
}

Status Socket::readLine(std::string& line) {
    // Leave bytes after the first newline for subsequent calls.
    auto end = input_.find('\n');
    while (end == std::string::npos && input_.size() <= maxLine) {
        char buffer[4096];
        const auto bytes = ::recv(handle_, buffer, sizeof(buffer), 0);
        if (bytes < 0) return retryable() ? Status::Pending : Status::Error;
        if (bytes == 0) return Status::Closed;
        input_.append(buffer, static_cast<std::size_t>(bytes));
        end = input_.find('\n');
    }
    if (end > maxLine) return Status::TooLong;
    line.assign(input_, 0, end);
    input_.erase(0, end + 1);
    if (line.empty() || line.find_first_of("\r\0", 0, 2) != std::string::npos)
        return Status::Error;
    return Status::Ok;
}

}  // namespace net
}  // namespace lan
