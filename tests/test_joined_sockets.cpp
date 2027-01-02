// SPDX-License-Identifier: GPL-3.0-or-later
// test-links: dcc font game net
// test-sources: apps/d2d/netgame.cpp apps/d2d/session/item_reconcile.cpp apps/d2d/session/roster_click.cpp
// test-includes: apps/d2d
// A joined game hears an item with its sockets filled as game.exe's client does: the cap (S->C 0x9c), then what each
// socket holds (0x9d action 0x13, its owner an item: FUN_004c4990), and one used up is gone (0x9c action 0xf: FUN_004c42a0).
#include "joined_host.hpp"
#include "netgame.hpp"

#include <d2s_items.hpp>
#include <d2s_write.hpp>

#include <cstdint>
#include <cstdio>
#include <exception>
#include <filesystem>
#include <initializer_list>
#include <string_view>
#include <vector>

namespace {

using d2d::test::Packet;
constexpr std::uint32_t kIdentified = 0x10, kSocketed = 0x800, kSimple = 0x200000;
constexpr int kInGrid = 0, kInBelt = 2, kInSocket = 6;

int failed = 0;
void check(bool holds, const char* what) {
    if (holds) return;
    std::fprintf(stderr, "%s\n", what);
    ++failed;
}

// The item's head: where it is, and its code.
auto item_bits(std::uint32_t flags, int location, std::string_view code) -> d2d::d2s::detail::BitWriter {
    d2d::d2s::detail::BitWriter bits;
    bits.write(flags, 32);
    bits.write(101, 10);
    bits.write(std::uint32_t(location), 3);
    bits.write(0, 4);                                  // the body slot
    bits.write(3, 4);                                  // the column
    bits.write(0, 4);                                  // the row
    bits.write(location == kInGrid ? 1 : 0, 3);        // the panel
    for (const char letter : code) bits.write(std::uint32_t(letter), 8);
    return bits;
}

auto cap_bits() -> d2d::d2s::detail::BitWriter {
    auto bits = item_bits(kIdentified | kSocketed, kInGrid, "cap ");
    bits.write(0, 3);
    bits.write(30, 7);
    bits.write(2, 4);                                  // normal quality
    bits.write(0, 1);
    bits.write(0, 1);
    bits.write(7 + 10, 11);                            // defence, durability 9 of 12
    bits.write(12, 8);
    bits.write(9, 9);
    bits.write(2, 4);                                  // two sockets
    bits.write(0x1ff, 9);
    return bits;
}

// 0x9c, or 0x9d with its owner.
auto item_packet(int action, std::uint32_t id, const d2d::d2s::detail::BitWriter& bits, std::initializer_list<std::uint8_t> owner = {}) -> Packet {
    Packet packet{ std::uint8_t(owner.size() == 0 ? 0x9c : 0x9d), std::uint8_t(action), 0, 0, std::uint8_t(id), 0, 0, 0 };
    packet.insert(packet.end(), owner);
    for (const auto byte : bits.out) packet.push_back(std::uint8_t(byte));
    packet[2] = std::uint8_t(packet.size());
    return packet;
}

}  // namespace

int main() try {
    d2d::d2s::ItemTables tables;
    tables.armor.insert("cap");
    d2d::test::JoinedHost host(std::filesystem::temp_directory_path() / "d2d_joined_sockets.log", &tables);
    auto& game = *host.game;
    constexpr std::uint32_t kCap = 40, kRune = 41, kPotion = 42;
    game.picking = kCap;                               // one we asked for: the client takes it too
    host.say(item_packet(4, kCap, cap_bits()));
    host.say(item_packet(0x13, kRune, item_bits(kIdentified | kSimple, kInSocket, "r01 "), { 4, std::uint8_t(kCap), 0, 0, 0 }));
    const auto cap = game.own_items.find(kCap);
    check(cap != game.own_items.end() && cap->second.sockets == 2, "the cap isn't ours");
    check(cap != game.own_items.end() && cap->second.socketed_items.size() == 1 && cap->second.socketed_items[0].code == "r01",
          "the rune isn't in the cap's socket");
    check(game.picked.size() == 1 && game.picked[0].socketed_items.size() == 1, "the cap the client takes has an empty socket");

    host.say(item_packet(0xe, kPotion, item_bits(kIdentified | kSimple, kInBelt, "hp1 ")));
    check(game.own_items.contains(kPotion), "the potion isn't in our belt");
    host.say(item_packet(0xf, kPotion, item_bits(kIdentified | kSimple | 0x20, kInBelt, "hp1 ")));
    check(!game.own_items.contains(kPotion), "the potion drunk is still in our belt");

    std::printf("%s\n", failed == 0 ? "OK: the sockets filled, the potion gone" : "FAILED");
    return failed == 0 ? 0 : 1;
} catch (const std::exception& error) {
    std::fprintf(stderr, "test_joined_sockets: %s\n", error.what());
    return 1;
}
