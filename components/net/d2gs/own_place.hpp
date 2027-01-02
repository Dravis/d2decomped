// SPDX-License-Identifier: GPL-3.0-or-later
// Where a joined game's own player is: the host's word of it against ours (docs/research/re/net-join.md "Where we are").
// game.exe's client never takes the host's spot from that word; too far off, it says where it is (C->S 0x5f).
#pragma once

#include <cstdint>
#include <utility>

namespace d2d::net::d2gs {

// One word of it (S->C 0x16, 0x18, 0x95, 0x96), act subtiles: the host's spot, and `behind` it, as far again the other
// way from where the host's player is walking to (FUN_00548760 sends place - goal); 0, 0 when the packet has none.
struct HostPlace { int x = 0, y = 0, behind_x = 0, behind_y = 0; };

// 0x18's two last bytes added to its place, as FUN_0045d9b0 does: negative above 0x80, the sums 16 bits.
constexpr auto host_place(std::uint16_t x, std::uint16_t y, std::uint8_t dx, std::uint8_t dy) -> HostPlace {
    const auto moved = [](int from, int step) { return int(std::uint16_t(from + (step > 0x80 ? step - 0x100 : step))); };
    return { x, y, moved(x, dx), moved(y, dy) };
}

// How many subtiles the two may differ on an axis, by PlrMode row (1 NU, standing outside a town; 3 RN) and the ping.
constexpr auto place_tolerance(int mode, std::uint32_t ping_ms) -> int {
    constexpr int kStanding = 1, kRunning = 3;
    return int((ping_ms + 50U) >> 7) + (mode == kStanding ? 3 : mode == kRunning ? 7 : 5);
}

// FUN_004804e0 for the client's own player, alive, in a room it has: whether it sends its spot.
// Within the tolerance it also asks whether either spot is on the screen: ours always is.
constexpr auto sends_place(std::pair<int, int> ours, const HostPlace& host, int mode, std::uint32_t ping_ms) -> bool {
    if (host.x == 0 || host.y == 0) return false;
    const int across = ours.first - host.x, down = ours.second - host.y, most = place_tolerance(mode, ping_ms);
    if (across <= most && across >= -most && down <= most && down >= -most) return false;
    if (host.behind_x <= 0) return true;
    const auto apart = [](std::int64_t dx, std::int64_t dy) { return dx * dx + dy * dy; };
    const auto from_host = apart(across, down);
    return from_host >= 100 || apart(ours.first - host.behind_x, ours.second - host.behind_y) >= from_host;
}

// When d2d's client answers with its spot. game.exe's plays its skills itself, d2d's only some: one that moves the
// player (Leap, Whirlwind) moves the host's alone, and our old spot sent then would undo it.
// ponytail: after any skill, not only those, nothing is sent till kSkillMs on a word of the host's has us in place.
class OwnPlace {
public:
    static constexpr std::uint32_t kSkillMs = 2000;
    static constexpr std::uint32_t kAnswerMs = 10000;   // the host says where it has us at most 4 s apart (FUN_0052d980)

    auto skill_sent(std::uint32_t now_ms) -> void { host_moves_ = true; skill_ms_ = now_ms; asked_ = false; }
    auto settle() -> void { host_moves_ = asked_ = false; }   // the host put us somewhere (0x15), or we went to its spot
    auto hold(bool held) -> void { held_ = held; }   // our player isn't its own: dead, or taken to an NPC or a warp
    // A word of the host's: true to answer it.
    auto heard(const HostPlace& host, std::pair<int, int> ours, int mode, std::uint32_t ping_ms, std::uint32_t now_ms) -> bool {
        if (held_) return false;
        if (!sends_place(ours, host, mode, ping_ms)) {
            asked_ = false;
            if (now_ms - skill_ms_ >= kSkillMs) host_moves_ = false;
            return false;
        }
        if (host_moves_) return false;
        if (!asked_) { asked_ = true; asked_ms_ = now_ms; }
        return true;
    }
    // Ours far from the host's is to go to it: the host moved it, or hasn't come to us (too far, a wall between).
    [[nodiscard]] auto refused(std::uint32_t now_ms) const -> bool { return host_moves_ || held_ || (asked_ && now_ms - asked_ms_ >= kAnswerMs); }

private:
    bool host_moves_ = false, held_ = false, asked_ = false;
    std::uint32_t skill_ms_ = 0, asked_ms_ = 0;
};

} // namespace d2d::net::d2gs
