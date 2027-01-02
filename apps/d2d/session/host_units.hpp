// SPDX-License-Identifier: GPL-3.0-or-later
// A joined game's packets about units and items we already have (d2gs/s2c_units.hpp), applied to NetGame's: 0xab and
// 0x3e. One we haven't is left out, as in game.exe. Without a NetGame, so a test can call them (test_host_units.cpp).
#pragma once

#include "netgame.hpp"
#include "panels/party.hpp"
#include "session/item_reconcile.hpp"

#include <d2gs/s2c_units.hpp>
#include <d2s_items.hpp>

#include <cstdint>
#include <optional>
#include <unordered_map>
#include <vector>

namespace d2d::client {

using HostUnits = std::unordered_map<std::uint64_t, NetGame::Unit>;   // NetGame::units, by type << 32 | id

// FUN_0045f120: a monster's life, or another player's in the roster (FUN_0047a690); ours isn't touched.
inline void life_heard(HostUnits& units, PartyRoster& roster, const d2d::net::d2gs::s2c::UnitLife& heard, std::uint32_t self) {
    const auto found = units.find(std::uint64_t{ heard.type } << 32 | heard.id);
    if (found == units.end() || (heard.type == 0 && heard.id == self)) return;
    found->second.life = heard.life;
    if (heard.type != 1) roster.life_heard(heard.id, heard.percent);
}

// FUN_004c1f30's set of the stat (FUN_0045e130).
// ponytail: quantity (0x46) and durability (0x48) alone; a charged skill's charges (0xcc, FUN_004c1e40) and the rest
// wait for the item to come again.
inline void item_stat_set(d2d::d2s::Item& item, const d2d::net::d2gs::s2c::ItemStat& heard) {
    if (heard.stat == 0x46) item.quantity = int(heard.value);
    if (heard.stat == 0x48) item.durability = int(heard.value);
}

// On the host's copy of ours; false: not ours, or the packet doesn't set it.
inline bool item_stat_heard(std::unordered_map<std::uint32_t, d2d::d2s::Item>& items, const d2d::net::d2gs::s2c::ItemStat& heard) {
    const auto found = items.find(heard.id);
    if (found == items.end() || !heard.set) return false;
    item_stat_set(found->second, heard);
    return true;
}

// Then on the one we show for it: where the host has that item (host_match).
inline void item_stat_shown(std::vector<d2d::d2s::Item>& items, std::optional<d2d::d2s::Item>& held,
                            const std::unordered_map<std::uint32_t, d2d::d2s::Item>& host, const d2d::net::d2gs::s2c::ItemStat& heard) {
    for (auto& item : items)
        if (host_match(item, host) == heard.id) { item_stat_set(item, heard); return; }
    if (held && host_match(*held, host) == heard.id) item_stat_set(*held, heard);
}

}  // namespace d2d::client
