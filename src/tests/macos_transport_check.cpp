#include <poll.h>
#include <array>
#include <chrono>
#include <thread>
#include <sys/wait.h>
#include <unistd.h>
#include "engine/net/loopback_transport.h"
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <string_view>

#include "engine/net/transport.h"
#include "os_macos/macos_transport.h"

namespace {

void require(bool condition, const char* message)
{
    if (!condition) {
        std::fprintf(stderr, "%s\n", message);
        std::exit(1);
    }
}

// Native loopback delivery can be asynchronous. Wait for readiness before
// the single non-blocking read, while retaining the payload assertions.
void await_datagram(net::SocketId socket, bool native)
{
    if (!native) return;
    pollfd fd{static_cast<int>(socket), POLLIN, 0};
    require(poll(&fd, 1, 2000) == 1 && (fd.revents & POLLIN), "local UDP datagram arrived");
}


void check_addresses(net::Transport& transport)
{
    const uint32_t loopback = transport.parse_address("127.0.0.1");
    require(loopback != net::kNoAddress && std::string_view(transport.address_text(loopback)) == "127.0.0.1",
            "round-trip a dotted IPv4 address");
    require(transport.parse_address("not-an-address") == net::kNoAddress, "reject malformed IPv4");
    const auto* host = transport.find_host("127.0.0.1");
    require(host != nullptr && transport.host_first_address(host) == loopback &&
                std::string_view(transport.host_name(host)) == "127.0.0.1",
            "resolve a numeric IPv4 host");
    require(transport.set_non_blocking(net::kNoSocket) == net::kSocketError &&
                transport.last_error() == net::kErrorNotSocket,
            "translate an invalid socket error");
}

// A second process cannot inherit the in-process transport's endpoint table.
void check_peer_process(net::Transport& transport, net::SocketId receiver, net::SocketAddress address)
{
    const pid_t child = fork();
    require(child >= 0, "start a second UDP peer");
    if (child == 0) {
        transport.close(receiver);
        const auto client = transport.open_datagram();
        char response = 0;
        alarm(3);
        const bool ok = client != net::kNoSocket && transport.connect(client, address) == 0 &&
                        transport.send(client, "Q", 1, 0) == 1 && transport.receive(client, &response, 1, 0) == 1 &&
                        response == 'R';
        transport.close(client);
        _exit(ok ? 0 : 1);
    }
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(2);
    net::SocketAddress from;
    int length = sizeof(from);
    char request = 0;
    while (std::chrono::steady_clock::now() < deadline) {
        const int n = transport.receive_from(receiver, &request, 1, 0, &from, &length);
        if (n == 1 && request == 'Q') {
            require(transport.send_to(receiver, "R", 1, 0, from) == 1, "reply to peer process");
            break;
        }
        require(n < 0 && transport.last_error() == net::kErrorWouldBlock, "receive peer request");
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    int status = 0;
    require(waitpid(child, &status, 0) == child && WIFEXITED(status) && WEXITSTATUS(status) == 0,
            "UDP round trip between processes");
}

int check_udp(net::Transport& transport, bool native)
{
    const uint32_t loopback = transport.parse_address("127.0.0.1");
    const auto receiver = transport.open_datagram();
    const auto sender = transport.open_datagram();
    require(receiver != net::kNoSocket && sender != net::kNoSocket, "open UDP sockets");
    if (transport.bind(receiver, net::ipv4(loopback, 0)) == net::kSocketError) {
        const int error = transport.last_error();
        transport.close(receiver);
        transport.close(sender);
        if (error == EPERM || error == EACCES) {
            std::fprintf(stderr, "Loopback UDP bind denied by the environment.\n");
            return 77;
        }
        require(false, "bind the loopback receiver");
    }
    require(transport.set_non_blocking(receiver) == 0, "make UDP socket non-blocking");

    std::array<char, 8> buffer{};
    require(transport.receive(receiver, buffer.data(), buffer.size(), 0) == net::kSocketError &&
                transport.last_error() == net::kErrorWouldBlock,
            "translate an empty non-blocking receive");
    net::SocketAddress address;
    int length = sizeof(address);
    require(transport.name_of(receiver, &address, &length) == 0 && address.ip == loopback && address.port != 0 &&
                address.family == net::kFamilyIpv4 && length == sizeof(address),
            "translate the Darwin socket address to the engine layout");
    require(transport.allow_broadcast(sender) == 0, "enable broadcast on the sender");
    require(transport.connect(sender, address) == 0, "connect the UDP sender");

    constexpr std::string_view data = "test";
    require(transport.send(sender, data.data(), data.size(), 0) == data.size(), "send a datagram");
    net::SocketAddress from;
    int from_length = sizeof(from);
    await_datagram(receiver, native);
    require(transport.receive_from(receiver, buffer.data(), buffer.size(), 0, &from, &from_length) == data.size() &&
                std::string_view(buffer.data(), data.size()) == data && from.ip == loopback && from.port != 0,
            "receive a datagram and its source");
    require(transport.send_to(sender, data.data(), data.size(), 0, address) == data.size(), "send to the receiver");
    await_datagram(receiver, native);
    require(transport.receive(receiver, buffer.data(), 1, 0) == net::kSocketError &&
                transport.last_error() == net::kErrorMessageSize,
            "report a truncated datagram using the engine error code");
    if (native) {
        check_peer_process(transport, receiver, address);
    }
    require(transport.close(sender) == 0 && transport.close(receiver) == 0, "close the UDP sockets");
    return 0;
}

} // namespace

int main(int argc, char** argv)
{
    require(argc == 2, "expected address or udp");
    auto& transport = net::macos::transport();
    if (std::string_view(argv[1]) == "udp") {
        return check_udp(transport, true);
    }
    if (std::string_view(argv[1]) == "loopback") {
        return check_udp(net::loopback_transport(net::macos::local_names()), false);
    }
    check_addresses(transport);
}
