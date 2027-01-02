// SPDX-License-Identifier: GPL-3.0-or-later
// test-links: game
// A usable corpse (FUN_0063a770, 0x63a770): the corpse searches refuse one
// with a udead state, shatter (107) among them. The chill's end
// (LAB_0057ad80) takes shatter off only while the unit lives (0x57ada5),
// so a monster that dies chilled keeps it; the REAL Fight::monster_states.
// State 118 (corpse_noselect) is another: FUN_005a49b0 and FUN_005b1cf0 put
// it on the Countess, Shenk and Blood Raven as they're made.
// Needs the game data.

#include <ai.hpp>
#include <ai/units.hpp>
#include <character.hpp>
#include <character_store.hpp>
#include <fight.hpp>
#include <gamedata.hpp>
#include <gamedata_load.hpp>
#include <monsters.hpp>
#include <rules.hpp>
#include <uniques.hpp>
#include <world.hpp>

#include <array>
#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <filesystem>
#include <utility>

using namespace d2d::game;

int main() try {
    const char* mpq_dir = std::getenv("D2_MPQ_DIR");
    const char* home = std::getenv("HOME");
    const fs::path data_dir = mpq_dir ? fs::path(mpq_dir) : fs::path(home ? home : "") / "Workspace/private/diablo2";
    if (!fs::exists(data_dir / "d2data.mpq")) { std::printf("SKIP: no d2data.mpq in %s\n", data_dir.string().c_str()); return D2D_TEST_SKIPPED; }
    const char* patch = std::getenv("D2_PATCH_INSTALLER");
    auto data = load_game_data(data_dir, patch ? fs::path(patch) : fs::path{}, 0x1234);
    assert(data);
    if (!data->patched) { std::printf("SKIP: 1.14d's tables: set D2_PATCH_INSTALLER\n"); return D2D_TEST_SKIPPED; }
    d2d::rules::Rng made_rng{ 7 };
    auto made_character = new_character(*data, 3, "Headless", false, true, made_rng);
    Character character;
    character.character_class = 3;
    character.name = "Headless";
    character.header = made_character.header;
    character.stats = made_character.stats;
    character.items = made_character.items;
    character.panel = panel_stats(*data, character.header, character.items, character.stats);
    World world(&*data, -1, -1);
    world.enter(character);
    d2d::rules::Rng rng{ 3 };
    const auto fallen = data->monsters.by_id.find("fallen1");
    assert(fallen != data->monsters.by_id.end());
    world.fight.monsters.clear();
    // 0: alive, chilled until 500 with shatter rolled on; 1: died while
    // chilled (its chill ran out after); 2: a plain corpse.
    for (int k = 0; k < 3; ++k) {
        Monster monster = make_monster(*data, fallen->second, world.actor->player.x + 3.f * float(k + 1), world.actor->player.y, rng, 0);
        monster.chill_until = 500;
        monster.shatter = k < 2;
        if (k > 0) { monster.hit_points = 0; monster.mode = "DD"; }
        world.fight.add_monster(std::move(monster));
    }
    world.fight.monster_states(400);
    assert(world.fight.monsters[0].shatter);          // still chilled
    world.fight.monster_states(1000);
    assert(!world.fight.monsters[0].shatter);         // the chill ended alive
    assert(world.fight.monsters[1].shatter);          // a dead one keeps it
    assert(!world.fight.monsters[1].usable_corpse());
    assert(world.fight.monsters[2].usable_corpse());
    world.fight.monsters[2].corpse_used = true;
    assert(!world.fight.monsters[2].usable_corpse());
    // SuperUniques rows 6 (the Countess), 42 (Shenk), 0 (Bishibosh), then Blood Raven (MonStats 0x10b), dead.
    const auto body = [&](int type, int super) {
        Monster monster = make_monster(*data, type, world.actor->player.x + 3.f, world.actor->player.y, rng, 0);
        if (type == int(data->mon_bin[0x10b])) {                 // an act boss: as the room's spawns are made (spawn_monsters)
            const std::array<d2d::rules::Spawn, 1> spawns{ { { .type = type } } };
            monster = std::move(spawn_monsters(*data, spawns, {}, rng, 0).front());
        }
        if (super >= 0) make_boss(*data, monster, d2d::rules::Boss::superunique, {}, super, 0, 0, monster.seed, 1);
        monster.hit_points = 0;
        monster.mode = "DD";
        return monster.usable_corpse();
    };
    const auto super_body = [&](int super) { return body(data->superuniques[std::size_t(super)].type, super); };
    const bool countess = super_body(6), shenk = super_body(0x2a), bishibosh = super_body(0), blood_raven = body(int(data->mon_bin[0x10b]), -1);
    std::printf("usable: Countess %d, Shenk %d, Bishibosh %d, Blood Raven %d\n", int(countess), int(shenk), int(bishibosh), int(blood_raven));
    if (countess || shenk || blood_raven || !bishibosh) return 1;
    std::printf("usable_corpse: ok\n");
    return 0;
} catch (const std::exception& error) {
    std::fprintf(stderr, "test_usable_corpse: %s\n", error.what());
    return 1;
}
