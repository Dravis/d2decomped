// SPDX-License-Identifier: GPL-3.0-or-later
// test-links: dcc font game net
// test-sources: apps/d2d/netgame.cpp apps/d2d/session/item_reconcile.cpp apps/d2d/session/roster_click.cpp
// test-includes: apps/d2d
// Whether another player's pet on a joined host is friendly goes by its owner's word toward us (S->C 0x8c), in sight or
// not, and not by ours toward them (FUN_004791b0: FUN_004dc440(the owner, us, 8)).
#include "joined_host.hpp"
#include "netgame.hpp"

#include <cstdint>
#include <cstdio>
#include <exception>
#include <filesystem>

int main() try {
    using d2d::test::Packet;
    d2d::test::JoinedHost host(std::filesystem::temp_directory_path() / "d2d_joined_pets.log");
    auto& game = *host.game;
    constexpr std::uint8_t kSelf = d2d::test::JoinedHost::kSelf, kOther = 9, kPet = 30;
    const auto joins = [&](std::uint8_t id, char letter) {
        Packet packet(36, 0);
        packet[0] = 0x5b; packet[1] = 36; packet[3] = id;
        packet[8] = packet[9] = std::uint8_t(letter);
        packet[0x18] = 1; packet[0x1a] = packet[0x1b] = 0xff;
        host.say(packet);
    };
    const auto relation = [&](std::uint8_t from, std::uint8_t toward, std::uint8_t flags) { host.say({ 0x8c, from, 0, 0, 0, toward, 0, 0, 0, flags, 0 }); };
    joins(kSelf, 'T');
    joins(kOther, 'A');
    host.say({ 0x7a, 1, 5, 0x10, 1, kOther, 0, 0, 0, kPet, 0, 0, 0 });
    int failed = 0;
    const auto check = [&](bool friendly, const char* what) {
        if (game.friendly_pet(kPet) == friendly) return;
        std::fprintf(stderr, "%s\n", what);
        ++failed;
    };
    check(true, "a pet whose owner isn't hostile isn't friendly");
    relation(kSelf, kOther, 8);
    check(true, "our own hostility toward the owner made its pet hostile");
    relation(kOther, kSelf, 8);
    check(false, "the pet of an owner hostile to us is friendly");
    relation(kSelf, kOther, 0);
    check(false, "... with ours toward them off");
    relation(kOther, kSelf, 0);
    check(true, "the pet stays hostile after its owner's hostility ends");
    std::printf("%s\n", failed == 0 ? "OK: a pet goes by its owner's word toward us" : "FAILED");
    return failed == 0 ? 0 : 1;
} catch (const std::exception& error) {
    std::fprintf(stderr, "test_joined_pets: %s\n", error.what());
    return 1;
}
