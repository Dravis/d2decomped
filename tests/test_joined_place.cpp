// SPDX-License-Identifier: GPL-3.0-or-later
// test-links: dcc font game net
// test-sources: apps/d2d/netgame.cpp apps/d2d/session/item_reconcile.cpp apps/d2d/session/roster_click.cpp
// test-includes: apps/d2d
// The host's word of where our player is (S->C 0x16, 0x18, 0x95, 0x96) and the spot we answer with (C->S 0x5f), against
// what game.exe's client sent for the same packets (own_place_cases.inc, tools/emu/own_place.py), then the answers of a
// joined game: none while a skill may be moving us or the host's player is walked elsewhere, and when to give way.
#include "joined_host.hpp"
#include "netgame.hpp"

#include <d2gs/c2s.hpp>
#include <d2gs/own_place.hpp>

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <exception>
#include <filesystem>
#include <iterator>
#include <string_view>
#include <utility>

namespace {

using d2d::test::Packet;

// What the host said, our spot, PlrMode row and ping, and what went back ("" nothing).
struct PlaceCase { std::string_view packet; int x, y, mode; std::uint32_t ping_ms; std::string_view sent; };
constexpr PlaceCase kCases[] = {
#include "own_place_cases.inc"
};

auto bytes_of(std::string_view hex) -> Packet {
    const auto digit = [](char letter) { return letter <= '9' ? letter - '0' : letter - 'a' + 10; };
    Packet out;
    for (std::size_t at = 0; at + 1 < hex.size(); at += 2) out.push_back(std::uint8_t(digit(hex[at]) * 16 + digit(hex[at + 1])));
    return out;
}

int failed = 0;
void check(bool holds, const char* what) {
    if (holds) return;
    std::fprintf(stderr, "%s\n", what);
    ++failed;
}

// 0x95's word at (x, y), the host's player standing: life, mana and stamina 15 bits each, then the place and no walk.
auto stands_at(std::uint32_t x, std::uint32_t y) -> Packet {
    Packet packet(13, 0);
    std::size_t bit = 0;
    const auto put = [&](std::uint32_t value, int count) {
        for (int i = 0; i < count; ++i, ++bit)
            if (value >> i & 1) packet[bit / 8] |= std::uint8_t(1U << (bit % 8));
    };
    put(0x95, 8);
    for (int stat = 0; stat < 3; ++stat) put(100, 15);
    put(x, 16);
    put(y, 16);
    return packet;
}

// game.exe's packets through a joined game.
void frozen(d2d::test::JoinedHost& host) {
    for (const auto& row : kCases) {
        host.game->went_to_host();
        host.game->set_ping(row.ping_ms);
        host.say(bytes_of(row.packet));
        host.game->answer_place(row.x, row.y, row.mode, true);
        const auto sent = host.heard();
        if (sent == bytes_of(row.sent)) continue;
        std::fprintf(stderr, "packet %.*s at %d, %d, mode %d, ping %u: %zu bytes sent, game.exe's %.*s\n", int(row.packet.size()), row.packet.data(),
                     row.x, row.y, row.mode, row.ping_ms, sent.size(), int(row.sent.size()), row.sent.data());
        ++failed;
    }
}

void joined(d2d::test::JoinedHost& host) {
    auto& game = *host.game;
    constexpr int kStand = 1;
    const Packet ours = d2d::net::d2gs::c2s::where_i_am(120, 100);
    const auto answer = [&](bool free) {
        host.say(stands_at(100, 100));
        game.answer_place(120, 100, kStand, free);
        return host.heard();
    };
    game.went_to_host();
    game.set_ping(0);
    check(answer(true) == ours, "twenty subtiles off isn't answered");
    check(!game.place_refused(), "we give way before the host has had time");
    game.answer_place(120, 100, kStand, true);
    check(host.heard().empty(), "one word is answered twice");
    check(answer(false).empty(), "answered while the host's player is walked elsewhere");
    check(game.place_refused(), "no way back to the host's spot meanwhile");
    game.skill_at(0, true, 130, 100);
    static_cast<void>(host.heard());
    check(answer(true).empty(), "answered after a skill: one that moved the host's player would be undone");
    check(game.place_refused(), "no way back to the host's spot after a skill");
}

// The times, without a host.
void times() {
    using d2d::net::d2gs::OwnPlace;
    constexpr d2d::net::d2gs::HostPlace kFar{ 100, 100, 100, 100 };
    constexpr std::pair kOurs{ 120, 100 };
    OwnPlace place;
    check(place.heard(kFar, kOurs, 1, 0, 1000) && !place.refused(1000 + OwnPlace::kAnswerMs - 1), "given up early");
    check(place.heard(kFar, kOurs, 1, 0, 5000) && place.refused(1000 + OwnPlace::kAnswerMs), "a host that never comes isn't given way to");
    check(!place.heard(kFar, { 101, 100 }, 1, 0, 12000) && !place.refused(12000), "a host that came is still given way to");
    place.skill_sent(20000);
    check(!place.heard(kFar, { 100, 100 }, 1, 0, 20000 + OwnPlace::kSkillMs - 1) && place.refused(22000), "a skill is over at once");
    check(!place.heard(kFar, { 100, 100 }, 1, 0, 20000 + OwnPlace::kSkillMs) && !place.refused(23000), "a skill is never over");
    check(place.heard(kFar, kOurs, 1, 0, 24000), "not answered once the skill's over");
}

}  // namespace

int main() try {
    d2d::test::JoinedHost host(std::filesystem::temp_directory_path() / "d2d_joined_place.log");
    frozen(host);
    joined(host);
    times();
    std::printf("%s (%zu of game.exe's answers)\n", failed == 0 ? "OK: our spot sent as game.exe's client sends it" : "FAILED", std::size(kCases));
    return failed == 0 ? 0 : 1;
} catch (const std::exception& error) {
    std::fprintf(stderr, "test_joined_place: %s\n", error.what());
    return 1;
}
