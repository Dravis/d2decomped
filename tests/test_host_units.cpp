// SPDX-License-Identifier: GPL-3.0-or-later
// test-links: dcc font game net
// test-sources: apps/d2d/netgame.cpp apps/d2d/session/item_reconcile.cpp apps/d2d/session/roster_click.cpp
// test-includes: apps/d2d
// A joined game's 0xab and 0x3e on the units and items we have (session/host_units.hpp), as FUN_0045f120 and
// FUN_004c1f30 do them. What the packets hold is test_s2c_decoders.cpp's.
#include "joined_host.hpp"
#include "netgame.hpp"
#include "panels/party.hpp"
#include "session/host_units.hpp"

#include <d2gs/s2c_units.hpp>
#include <d2s_items.hpp>

#include <cstdint>
#include <cstdio>
#include <exception>
#include <filesystem>
#include <optional>
#include <unordered_map>
#include <vector>

namespace {

int failed = 0;
void check(bool holds, const char* what) {
    if (holds) return;
    std::fprintf(stderr, "%s\n", what);
    ++failed;
}

auto unit_of(int type, std::uint32_t id) -> std::uint64_t { return std::uint64_t(type) << 32 | id; }

void lives(d2d::test::JoinedHost& host) {
    constexpr std::uint8_t kSelf = d2d::test::JoinedHost::kSelf, kOther = 9, kMonster = 30;
    auto& game = *host.game;
    for (const std::uint32_t id : { std::uint32_t{ kSelf }, std::uint32_t{ kOther } }) game.roster.join(id, "player");
    game.units[unit_of(0, kOther)] = {};
    game.units[unit_of(1, kMonster)] = {};
    const auto life = [&](std::uint8_t type, std::uint8_t id, std::uint8_t of_128) { host.say({ 0xab, type, id, 0, 0, 0, of_128 }); };
    life(0, kOther, 64);
    check(game.roster.find(kOther)->life == 50 && game.units[unit_of(0, kOther)].life == 64, "0xab: another player's life isn't in the roster");
    const int ours = game.roster.find(kSelf)->life;
    life(0, kSelf, 64);
    check(game.roster.find(kSelf)->life == ours && game.units[unit_of(0, kSelf)].life == 128, "0xab: ours was touched");
    life(1, kMonster, 32);
    check(game.units[unit_of(1, kMonster)].life == 32, "0xab: a monster's life");
    life(1, 99, 32);
    check(!game.units.contains(unit_of(1, 99)), "0xab: a unit we haven't was made");
}

void item_stats() {
    std::unordered_map<std::uint32_t, d2d::d2s::Item> host;
    auto& arrows = host[7];
    arrows.code = "aqv";
    arrows.location = d2d::d2s::item_location::kEquipped;
    arrows.slot = d2d::d2s::body_location::kLeftArm;
    arrows.quantity = 40;
    arrows.durability = 12;
    std::vector<d2d::d2s::Item> shown{ d2d::d2s::Item{}, arrows };
    shown[0].code = "hp1";
    std::optional<d2d::d2s::Item> held;
    const auto say = [&](std::uint32_t id, bool set, std::uint16_t stat, std::uint32_t value) {
        const d2d::net::d2gs::s2c::ItemStat heard{ id, set, stat, value, 0 };
        if (!d2d::client::item_stat_heard(host, heard)) return false;
        d2d::client::item_stat_shown(shown, held, host, heard);
        return true;
    };
    check(say(7, true, 0x46, 39) && say(7, true, 0x48, 11), "0x3e: one of ours isn't");
    check(host[7].quantity == 39 && host[7].durability == 11, "0x3e: the stat isn't set");
    check(shown[1].quantity == 39 && shown[1].durability == 11 && shown[0].quantity == -1, "0x3e: the item shown hasn't the stat");
    check(!say(7, false, 0x46, 5) && !say(8, true, 0x46, 5), "0x3e: one that doesn't set, or not ours");
    check(host[7].quantity == 39 && host.size() == 1, "0x3e: set without being told to, or on an item we haven't");
}

}  // namespace

int main() try {
    d2d::test::JoinedHost host(std::filesystem::temp_directory_path() / "d2d_host_units.log");
    lives(host);
    item_stats();
    std::printf("%s\n", failed == 0 ? "OK: 0xab and 0x3e applied" : "FAILED");
    return failed == 0 ? 0 : 1;
} catch (const std::exception& error) {
    std::fprintf(stderr, "test_host_units: %s\n", error.what());
    return 1;
}
