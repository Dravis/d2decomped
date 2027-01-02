// SPDX-License-Identifier: GPL-3.0-or-later
// test-links: dcc font game net
// test-sources: apps/d2d/netgame.cpp apps/d2d/session/item_reconcile.cpp apps/d2d/session/roster_click.cpp
// test-includes: apps/d2d
// A skill on a unit with shift held goes to a joined host as C->S 0x07 / 0x0e, which don't walk the player up to it,
// and without it as 0x06 / 0x0d.
#include "joined_host.hpp"
#include "netgame.hpp"

#include <cstdint>
#include <cstdio>
#include <exception>
#include <filesystem>

int main() try {
    d2d::test::JoinedHost host(std::filesystem::temp_directory_path() / "d2d_joined_stand.log");
    struct Cast { bool left, stand; std::uint8_t id; };
    host.game->hand(36, true);
    host.game->hand(36, false);
    static_cast<void>(host.heard());                   // the skills picked
    std::uint32_t target = 20;
    for (const auto& cast : { Cast{ true, false, 0x06 }, Cast{ true, true, 0x07 }, Cast{ false, false, 0x0d }, Cast{ false, true, 0x0e } }) {
        host.game->skill_on(36, cast.left, 1, ++target, 0xffffffff, cast.stand);
        if (host.heard() != d2d::test::Packet{ cast.id, 1, 0, 0, 0, std::uint8_t(target), 0, 0, 0 }) {
            std::fprintf(stderr, "a skill on a unit (left %d, stand %d) isn't 0x%02x\n", int(cast.left), int(cast.stand), unsigned(cast.id));
            return 1;
        }
    }
    std::puts("OK: shift held goes along with a skill on a unit");
    return 0;
} catch (const std::exception& error) {
    std::fprintf(stderr, "test_joined_stand: %s\n", error.what());
    return 1;
}
