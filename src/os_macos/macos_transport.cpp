// NOT ORIGINAL - BSD sockets behind the engine's Winsock-shaped transport interface.

#include "os_macos/macos_transport.h"

#include <array>
#include <cerrno>
#include <limits>
#include <memory>
#include <string>
#include <string_view>

#include <arpa/inet.h>
#include <fcntl.h>
#include <netdb.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <unistd.h>

#include "engine/net/transport.h"

namespace net {

struct HostEntry {
    std::string name;
    uint32_t address;
};

namespace macos {
namespace {

int descriptor(SocketId socket)
{
    return socket > static_cast<SocketId>(std::numeric_limits<int>::max()) ? -1 : static_cast<int>(socket);
}

sockaddr_in native_address(const SocketAddress& address)
{
    sockaddr_in native{};
    native.sin_len = sizeof(native);
    native.sin_family = address.family == kFamilyIpv4 ? AF_INET : AF_UNSPEC;
    native.sin_port = address.port;
    native.sin_addr.s_addr = address.ip;
    return native;
}

void copy_address(const sockaddr_in& native, SocketAddress* address, int* length)
{
    *address = {.family = kFamilyIpv4, .port = native.sin_port, .ip = native.sin_addr.s_addr};
    *length = static_cast<int>(kSocketAddressSize);
}

bool valid_address_output(SocketAddress* address, int* length)
{
    if (address != nullptr && length != nullptr && *length >= static_cast<int>(kSocketAddressSize)) {
        return true;
    }
    errno = EFAULT;
    return false;
}

int receive_datagram(SocketId socket, void* buffer, int size, int flags, SocketAddress* from, int* from_length)
{
    if (size < 0) {
        errno = EINVAL;
        return kSocketError;
    }
    sockaddr_in source{};
    iovec data{.iov_base = buffer, .iov_len = static_cast<size_t>(size)};
    msghdr message{};
    message.msg_iov = &data;
    message.msg_iovlen = 1;
    if (from != nullptr) {
        message.msg_name = &source;
        message.msg_namelen = sizeof(source);
    }
    const ssize_t count = ::recvmsg(descriptor(socket), &message, flags);
    if (count < 0) {
        return kSocketError;
    }
    if (from != nullptr) {
        copy_address(source, from, from_length);
    }
    // Winsock reports a truncated UDP datagram as an error after copying the bytes that fit.
    if ((message.msg_flags & MSG_TRUNC) != 0) {
        errno = EMSGSIZE;
        return kSocketError;
    }
    return static_cast<int>(count);
}

class MacTransport final : public Transport {
public:
    explicit MacTransport(bool numeric_hosts_only = false) : numeric_hosts_only_(numeric_hosts_only) {}

    SocketId open_datagram() override
    {
        const int fd = ::socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
        if (fd < 0) {
            return kNoSocket;
        }
        if (::fcntl(fd, F_SETFD, FD_CLOEXEC) == -1) {
            const int error = errno;
            ::close(fd);
            errno = error;
            return kNoSocket;
        }
        return static_cast<SocketId>(fd);
    }

    int set_non_blocking(SocketId socket) override
    {
        int enabled = 1;
        return ::ioctl(descriptor(socket), FIONBIO, &enabled);
    }

    int allow_broadcast(SocketId socket) override
    {
        const int enabled = 1;
        return ::setsockopt(descriptor(socket), SOL_SOCKET, SO_BROADCAST, &enabled, sizeof(enabled));
    }

    int bind(SocketId socket, const SocketAddress& address) override
    {
        const auto native = native_address(address);
        return ::bind(descriptor(socket), reinterpret_cast<const sockaddr*>(&native), sizeof(native));
    }

    int name_of(SocketId socket, SocketAddress* address, int* length) override
    {
        if (!valid_address_output(address, length)) {
            return kSocketError;
        }
        sockaddr_in native{};
        socklen_t native_length = sizeof(native);
        const int result = ::getsockname(descriptor(socket), reinterpret_cast<sockaddr*>(&native), &native_length);
        if (result == 0) {
            copy_address(native, address, length);
        }
        return result;
    }

    int connect(SocketId socket, const SocketAddress& address) override
    {
        const auto native = native_address(address);
        return ::connect(descriptor(socket), reinterpret_cast<const sockaddr*>(&native), sizeof(native));
    }

    int send(SocketId socket, const void* data, int length, int flags) override
    {
        if (length < 0) {
            errno = EINVAL;
            return kSocketError;
        }
        return static_cast<int>(::send(descriptor(socket), data, static_cast<size_t>(length), flags));
    }

    int send_to(SocketId socket, const void* data, int length, int flags, const SocketAddress& to) override
    {
        if (length < 0) {
            errno = EINVAL;
            return kSocketError;
        }
        const auto native = native_address(to);
        const int fd = descriptor(socket);
        const auto sent = ::sendto(fd, data, static_cast<size_t>(length), flags,
                                   reinterpret_cast<const sockaddr*>(&native), sizeof(native));
        if (sent < 0 && errno == EISCONN) {
            // Darwin can reject sendto on a connected datagram socket. Never
            // redirect a packet intended for a different endpoint.
            sockaddr_in peer{};
            socklen_t bytes = sizeof(peer);
            if (::getpeername(fd, reinterpret_cast<sockaddr*>(&peer), &bytes) == 0 &&
                peer.sin_family == native.sin_family && peer.sin_addr.s_addr == native.sin_addr.s_addr &&
                peer.sin_port == native.sin_port) {
                return send(socket, data, length, flags);
            }
            errno = EISCONN;
        }
        return static_cast<int>(sent);
    }

    int receive(SocketId socket, void* buffer, int size, int flags) override
    {
        return receive_datagram(socket, buffer, size, flags, nullptr, nullptr);
    }

    int receive_from(SocketId socket, void* buffer, int size, int flags, SocketAddress* from, int* from_length) override
    {
        if (!valid_address_output(from, from_length)) {
            return kSocketError;
        }
        return receive_datagram(socket, buffer, size, flags, from, from_length);
    }

    int close(SocketId socket) override { return ::close(descriptor(socket)); }

    int last_error() override
    {
        switch (errno) {
        case EWOULDBLOCK:
            return kErrorWouldBlock;
        case EINPROGRESS:
            return kErrorInProgress;
        case EBADF:
        case ENOTSOCK:
            return kErrorNotSocket;
        case EMSGSIZE:
            return kErrorMessageSize;
        case EADDRINUSE:
            return kErrorAddressInUse;
        case ENOTCONN:
        case EDESTADDRREQ:
            return kErrorNotConnected;
        default:
            return errno;
        }
    }

    uint32_t parse_address(const char* text) override { return ::inet_addr(text); }

    const char* address_text(uint32_t address) override
    {
        thread_local std::array<char, INET_ADDRSTRLEN> text{};
        const in_addr ip{.s_addr = address};
        return ::inet_ntop(AF_INET, &ip, text.data(), text.size());
    }

    const HostEntry* find_host(const char* name) override
    {
        addrinfo hints{};
        hints.ai_family = AF_INET;
        hints.ai_socktype = SOCK_DGRAM;
        hints.ai_flags = AI_CANONNAME;
        if (numeric_hosts_only_) {
            if (name && std::string_view(name) == "localhost") {
                name = "127.0.0.1";
            }
            hints.ai_flags |= AI_NUMERICHOST;
        }
        addrinfo* addresses = nullptr;
        if (::getaddrinfo(name, nullptr, &hints, &addresses) != 0) {
            return nullptr;
        }
        const std::unique_ptr<addrinfo, decltype(&::freeaddrinfo)> owned(addresses, ::freeaddrinfo);
        thread_local HostEntry entry;
        const auto* address = reinterpret_cast<const sockaddr_in*>(addresses->ai_addr);
        entry.name = addresses->ai_canonname != nullptr ? addresses->ai_canonname : name;
        entry.address = address->sin_addr.s_addr;
        return &entry;
    }

    const char* host_name(const HostEntry* host) override { return host->name.c_str(); }
    uint32_t host_first_address(const HostEntry* host) override { return host->address; }

private:
    bool numeric_hosts_only_;
};

} // namespace

Transport& transport()
{
    static MacTransport transport;
    return transport;
}

Transport& local_names()
{
    static MacTransport names(true);
    return names;
}

} // namespace macos
} // namespace net
