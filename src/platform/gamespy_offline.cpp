// LAN uses the local challenge-response calculation. GameSpy online services are unavailable on macOS.
#include "platform/gamespy.h"

#include <CommonCrypto/CommonDigest.h>
#include <array>
#include <cstdlib>
#include <string>
#include <string_view>
#include <chrono>
#include <cstring>
#include <thread>

namespace game_spy {

void get_msleep(unsigned milliseconds) { std::this_thread::sleep_for(std::chrono::milliseconds(milliseconds)); }
char* game_strdup(const char* text) { return text ? ::strdup(text) : nullptr; }
void start_available_check(const char*) {}
int available_check_think()
{
    return 2; // GSIACUnavailable
}
const char* get_unique_id() { return ""; }
void set_online_domain(const char*) {}
int cd_key_init(int) { return -1; }
void cd_key_shutdown() {}
void cd_key_think() {}
void cd_key_authenticate_user(int, int, uint32_t, const char*, const char*, HookFn, void*) {}
void cd_key_disconnect_user(int, int) {}
void cd_key_disconnect_all(int) {}
namespace {
// GameSpy's gcdkeyc.c, new-auth wire format. The nonce is public and travels in the response.
void digest_hex(std::string_view text, char* out)
{
    std::array<unsigned char, CC_MD5_DIGEST_LENGTH> digest{};
    // MD5 is specified by the original peer protocol.
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
    CC_MD5(text.data(), static_cast<CC_LONG>(text.size()), digest.data());
#pragma clang diagnostic pop
    constexpr char digits[] = "0123456789abcdef";
    for (auto byte : digest) {
        *out++ = digits[byte >> 4];
        *out++ = digits[byte & 15];
    }
}
} // namespace
void cd_key_compute_response(const char* key, const char* challenge, char* response)
{
    *response = 0;
    if (!key || !*key || !challenge)
        return;
    std::string_view product_key(key), request(challenge);
    if (product_key.size() > 251 || request.size() > 503 || 2 * product_key.size() + request.size() + 8 >= 512)
        return;
    const uint32_t nonce = arc4random();
    std::string input(key);
    input += std::to_string(nonce % 65535);
    input += request;
    digest_hex(product_key, response);
    constexpr char digits[] = "0123456789abcdef";
    for (unsigned i = 0; i < 8; i++)
        response[32 + i] = digits[(nonce >> (28 - 4 * i)) & 15];
    digest_hex(input, response + 40);
    response[72] = 0;
}
int call_qr2_init(void*, const char*, int, const char*, const char*, int, int, HookFn, HookFn, HookFn, HookFn, HookFn,
                  HookFn, void*)
{
    return 1;
}
void get_qr2_think(void*) {}
void qr2_send_state_changed(void*) {}
void get_qr2_shutdown(void*) {}
void call_qr2_register_key(int, const char*) {}
void call_qr2_buffer_add(void*, const char*) {}
void get_qr2_buffer_add_int(void*, int) {}
void qr2_key_buffer_add(void*, int) {}
int nat_begin_with_socket(uintptr_t, int, int, HookFn, NatCompleted, int) { return 1; }
void nat_think() {}
void nat_process_data(char*, int, void*) {}
void nat_cancel(int) {}
void nat_free_negotiations() {}
void* peer_initialize(const PeerCallbacks&) { return nullptr; }
int peer_set_title(void*, const char*, const char*, const char*, const char*, int, int, int, const int*, const int*) { return 0; }
void peer_clear_title(void*) {}
void peer_connect(void*, const char*, int, HookFn, HookFn, void*, int) {}
void peer_retry_with_nick(void*, const char*) {}
void peer_fix_nick(char* new_nick, const char* old_nick) { fix_nick(new_nick, old_nick); }
int peer_is_connected(void*) { return 0; }
bool peer_has_chat(void*) { return false; }
void peer_disconnect(void*) {}
void peer_shutdown(void*) {}
void peer_think(void*) {}
const char* peer_get_nick(void*) { return ""; }
uint32_t peer_get_public_ip(void*) { return 0; }
uint32_t peer_get_private_ip(void*) { return 0; }
void peer_set_quiet_mode(void*, int) {}
void peer_parse_query(void*, char*, int, void*) {}
void peer_send_nat_negotiate_cookie(void*, uint32_t, int, int) {}
void peer_list_group_rooms(void*, const char*, HookFn, void*, int) {}
void peer_join_group_room(void*, int, HookFn, void*, int) {}
void peer_set_group_id(void*, int) {}
void peer_leave_room(void*, int, const char*) {}
void peer_message_room(void*, int, const char*, int) {}
void peer_enum_players(void*, int, HookFn, void*) {}
int peer_get_player_info_no_wait(void*, const char*, uint32_t*, int*) { return 0; }
void peer_set_room_keys(void*, int, const char*, int, const char**, const char**) {}
void peer_get_room_keys(void*, int, const char*, int, const char**, HookFn, void*, int) {}
void peer_start_listing_games(void*, const uint8_t*, int, const char*, HookFn, void*) {}
void peer_stop_listing_games(void*) {}
void peer_update_game(void*, void*, int) {}
int peer_start_reporting_with_socket(void*, uintptr_t, int) { return 0; }
void peer_stop_game(void*) {}
void peer_state_changed(void*) {}
const char* server_get_string_value(void*, const char*, const char* fallback) { return fallback; }
int server_get_int_value(void*, const char*, int fallback) { return fallback; }
int server_get_bool_value(void*, const char*, int fallback) { return fallback; }
const char* server_get_player_string_value(void*, int, const char*, const char* fallback) { return fallback; }
int server_get_player_int_value(void*, int, const char*, int fallback) { return fallback; }
int server_has_basic_keys(void*) { return 0; }
int server_has_full_keys(void*) { return 0; }
int server_direct_connect(void*) { return 0; }
int server_has_private_address(void*) { return 0; }
uint32_t server_get_public_address(void*) { return 0; }
uint32_t server_get_private_address(void*) { return 0; }
uint32_t server_get_public_query_port(void*) { return 0; }
int server_get_ping(void*) { return 0; }
int http_get_ex(const char*, const char*, void*, int, void*, int, int, HookFn, HookFn, void*) { return -1; }
int http_post_ex(const char*, const char*, void*, int, int, HookFn, HookFn, void*) { return -1; }
void* http_new_post() { return nullptr; }
int http_post_add_string(void*, const char*, const char*) { return 0; }
int http_post_add_file_from_memory(void*, const char*, const char*, int, const char*, const char*) { return 0; }
void http_think() {}
void http_cancel_request(int) {}
void http_cleanup() {}
int track_usage(int, int, const char*, int, int) { return -1; }
int gp_initialize(void*, int, int) { return 1; }
int gp_process(void*) { return 1; }
int gp_set_callback(void*, int, HookFn, void*) { return 1; }
int gp_connect(void*, const char*, const char*, const char*, int, int, HookFn, void*) { return 1; }
int gp_connect_new_user(void*, const char*, const char*, const char*, const char*, const char*, int, int, HookFn, void*) { return 1; }
void gp_disconnect(void*) {}
int gp_set_status(void*, int, const char*, const char*) { return 1; }
int gp_send_buddy_request(void*, int, const char*) { return 1; }
int gp_auth_buddy_request(void*, int) { return 1; }
int gp_delete_buddy(void*, int) { return 1; }
int gp_send_buddy_message(void*, int, const char*) { return 1; }
int gp_get_buddy_status(void*, int, void* status)
{
    std::memset(status, 0, kGpBuddyStatusSize);
    return 1;
}
char* stats_game_name()
{
    static char name[256]{};
    return name;
}
char* stats_secret_key()
{
    static char key[256]{};
    return key;
}
int stats_init_connection(int) { return 1; }
int stats_is_connected() { return 0; }
void stats_close_connection() {}
int stats_persist_think() { return 0; }
void* stats_new_game(int) { return nullptr; }
void stats_free_game(void*) {}
const char* stats_get_challenge(void*) { return ""; }
void stats_new_player(void*, int, const char*) {}
void stats_remove_player(void*, int) {}
int stats_send_snap_shot(void*, const char*, int) { return 0; }
void stats_get_persist_data_values(int, int, int, int, const char*, HookFn, void*) {}
void stats_generate_auth(const char*, const char*, char* response) { *response = '\0'; }
void set_server_int_bucket(void*, const char*, int) {}
void set_server_string_bucket(void*, const char*, const char*) {}
void set_player_int_bucket(void*, const char*, int, int) {}
void set_player_string_bucket(void*, const char*, const char*, int) {}

} // namespace game_spy
