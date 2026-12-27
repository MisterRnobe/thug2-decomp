#include <poll.h>
// Exercise the original LAN packet path, including routing packets from a previously unknown peer.
#include "engine/memory/manager.h"
#include "engine/net/loopback_transport.h"
#include "engine/net/net_client.h"
#include "engine/net/net_manager.h"
#include "engine/net/net_server.h"
#include "formats/byte_stream.h"
#include "os_macos/macos_transport.h"
#include "wire/gamenet_messages.h"
#include "platform/gamespy.h"
#include <string_view>
#include <cstdio>
#include <cerrno>
#include <cstdlib>
#include <cstring>

namespace {
struct Endpoints {
    uint16_t host_port = 5153, browser_port = 5154;
    int listings{};
};
constexpr std::array<uint32_t, 3> search{317, 0, 0};
void require(bool ok, const char* text)
{
    if (!ok) {
        std::fprintf(stderr, "LAN check failed: %s\n", text);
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

int answer(net::InboundMsgCtx* msg)
{
    require(msg->body_size() == sizeof(search) && !std::memcmp(msg->body(), search.data(), sizeof(search)),
            "server received search");
    require(msg->sender_conn()->port_no() == static_cast<Endpoints*>(msg->content())->browser_port,
            "browser return port");
    online::ServerInfo reply{};
    std::memcpy(reply.name.data(), "THUG2 LAN", 10);
    std::memcpy(reply.level.data(), "Boston", 7);
    reply.num_players = 1;
    reply.max_players = 4;
    util::ByteReader query(msg->body(), msg->body_size());
    reply.time = query.u32();
    std::array<uint8_t, online::kServerInfoSize> bytes{};
    util::ByteWriter writer(bytes.data(), bytes.size());
    require(online::write_server_info(writer, reply), "encode listing");
    require(msg->receiver_app()->deliver_to(
                {.msg_id_ = net::wire::MessageId::kServerInfo, .size = sizeof(bytes)}, bytes.data(),
                {.ip = msg->sender_conn()->remote_ip(), .port = msg->sender_conn()->port_no()}, 0),
            "send listing");
    return net::kResultConsumed;
}
int listing(net::InboundMsgCtx* msg)
{
    require(msg->body_size() == online::kServerInfoSize &&
                msg->sender_conn()->port_no() == static_cast<Endpoints*>(msg->content())->host_port,
            "host reply address and size");
    online::ServerInfo info{};
    util::ByteReader reader(msg->body(), msg->body_size());
    require(online::read_server_info(reader, &info) && info.time == search[0] && info.num_players == 1 &&
                info.max_players == 4 && !std::strcmp(info.name.data(), "THUG2 LAN") &&
                !std::strcmp(info.level.data(), "Boston"),
            "decoded listing");
    ++static_cast<Endpoints*>(msg->content())->listings;
    return net::kResultConsumed;
}
int accepted(net::InboundMsgCtx* msg)
{
    require(msg->body_size() == 0, "connection acknowledgment");
    ++*static_cast<int*>(msg->content());
    return net::kResultPassOn;
}
int inspect_connection(net::InboundMsgCtx* msg)
{
    util::ByteReader reader(msg->body(), msg->body_size());
    online::ConnectInfo info{};
    require(online::read_connect_info(reader, &info) && info.version == online::kVersion,
            "original connection request");
    const std::string_view response(info.cd_key_response_.data());
    require(response.size() == 72 && response.starts_with("49a251652bf69f140df580d033cc41ee") &&
                response.find_first_not_of("0123456789abcdef") == std::string_view::npos,
            "GameSpy challenge response on the wire");
    ++*static_cast<int*>(msg->content());
    return net::kResultPassOn;
}
void check_connection(net::HostEnd& host, net::Hub* manager, net::Transport& transport, Endpoints peers, bool native)
{
    net::Guest player(net::AppHost::kSecure | net::AppHost::kAcceptForeign);
    player.set_supervisor(manager);
    require(player.prepare_all(), "initialize player socket");
    player.set_peer_cap(1);
    const auto ip = transport.parse_address("127.0.0.1");
    require(native ? transport.bind(player.sock(), net::ipv4(ip, peers.browser_port)) == 0
                   : player.get_bind(net::kAnyAddress, peers.browser_port),
            "rebind released browser port");
    require(
        player.dial_server({.ip = ip, .port = peers.host_port}) &&
            player.opened_link({.ip = static_cast<int>(ip), .port = peers.host_port, .flags = net::Conn::kFlagRemote}),
        "connect player");
    int received = 0, accepted_count = 0;
    host.dispatcher().append_listener(net::wire::MessageId::kConnectionRequest, inspect_connection,
                                      net::kPacketForeign | net::kPacketLate, &received, 0);
    player.dispatcher().append_listener(net::wire::MessageId::kConnectionAccepted, accepted, net::kPacketLate,
                                        &accepted_count, 0);
    online::ConnectInfo info{};
    info.version = online::kVersion;
    info.broadband = true;
    game_spy::cd_key_compute_response("sample-product-key", "test", info.cd_key_response_.data());
    std::array<uint8_t, online::kConnectInfoSize> bytes{};
    util::ByteWriter writer(bytes.data(), bytes.size());
    require(online::write_connect_info(writer, info), "encode connection request");
    net::NetMessageInfo desc;
    desc.set_ident(net::wire::MessageId::kConnectionRequest);
    desc.set_byte_count(bytes.size());
    desc.set_content(bytes.data());
    player.send_to_host(&desc);
    player.transmit(false);
    host.drop_broken_links();
    await_datagram(host.sock(), native);
    host.pull_inbound();
    require(host.handle_incoming() && received == 1, "dispatch player request");
    await_datagram(player.sock(), native);
    player.pull_inbound();
    require(player.handle_incoming() && accepted_count == 1, "NetLink connection accepted");
    player.tear_down_state();
}

} // namespace
int main(int argc, char** argv)
{
    const bool native = argc == 2 && std::string_view(argv[1]) == "udp";
    auto& transport = native ? net::macos::transport() : net::loopback_transport(net::macos::local_names());
    const auto ip = transport.parse_address("127.0.0.1");
    net::install_transport(transport);
    memory::ensure_manager();
    memory::Hub::get_pull()->init_standard_heaps();
    net::Hub* manager = net::create_manager(true);
    constexpr int flags =
        net::AppHost::kBroadcast | net::AppHost::kSecure | net::AppHost::kAcceptForeign | net::AppHost::kMeasureLatency;
    net::HostEnd host(flags);
    net::Guest browser(flags);
    for (net::AppHost* app : std::array<net::AppHost*, 2>{&host, &browser}) {
        app->set_supervisor(manager);
        require(app->prepare_all(), "initialize NetLink application");
        app->set_peer_cap(4);
    }
    Endpoints peers;
    if (native) {
        for (auto [app, port] : std::array<std::pair<net::AppHost*, uint16_t*>, 2>{
                 {{&host, &peers.host_port}, {&browser, &peers.browser_port}}}) {
            if (transport.bind(app->sock(), net::ipv4(ip, 0)) != 0) {
                const auto error = transport.last_error();
                if (error == EPERM || error == EACCES) {
                    std::fputs("Local UDP bind denied.\n", stderr);
                    return 77;
                }
                require(false, "bind native peer");
            }
            net::SocketAddress address{};
            int length = sizeof(address);
            require(transport.name_of(app->sock(), &address, &length) == 0, "read assigned port");
            *port = net::port_of(address.port);
        }
    } else {
        require(host.get_bind(net::kAnyAddress, peers.host_port) &&
                    browser.get_bind(net::kAnyAddress, peers.browser_port),
                "bind LAN ports");
    }
    const auto flags_for_query = net::kPacketForeign | net::kPacketLate;
    host.dispatcher().append_listener(net::wire::MessageId::kServerQuery, answer, flags_for_query, &peers,
                                      net::kListenerPriority);
    browser.dispatcher().append_listener(net::wire::MessageId::kServerInfo, listing, flags_for_query, &peers,
                                         net::kListenerPriority);
    require(browser.deliver_to({.msg_id_ = net::wire::MessageId::kServerQuery, .size = sizeof(search)}, search.data(),
                               {.ip = native ? ip : net::kBroadcastAddress, .port = peers.host_port}, 0),
            "broadcast search");
    await_datagram(host.sock(), native);
    host.pull_inbound();
    require(host.handle_incoming(), "dispatch search");
    await_datagram(browser.sock(), native);
    browser.pull_inbound();
    require(browser.handle_incoming() && peers.listings == 1, "dispatch server listing");
    browser.tear_down_state();
    check_connection(host, manager, transport, peers, native);
    host.tear_down_state();
    return 0;
}
