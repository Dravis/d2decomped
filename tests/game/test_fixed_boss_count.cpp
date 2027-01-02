// SPDX-License-Identifier: GPL-3.0-or-later
// test-links: game
// A quest's superunique (World::seal_boss) is one of its level's uniques: FUN_005a09e0 -> FUN_005a0320 counts it at region
// +0x2c8, and FUN_005be020 makes a random unique in a room still to come up only under MonUMax (rules for a room's
// population, objgroups.cpp). With MonUMax of a seal's boss made in the Chaos Sanctuary (Nightmare: 5) before its rooms come
// up, only the start's rooms have any. Needs the game data; SKIPs without it.
#include <ai/units.hpp>
#include <character.hpp>
#include <character_store.hpp>
#include <d2s.hpp>
#include <fight.hpp>
#include <gamedata.hpp>
#include <gamedata_load.hpp>
#include <level.hpp>
#include <rules.hpp>
#include <uniques.hpp>
#include <world.hpp>

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <filesystem>
#include <memory>
#include <utility>

namespace fs = std::filesystem;
using namespace d2d::game;
using d2d::rules::Boss;

namespace {
constexpr int kSanctuary = 108, kInfector = 0x24, kGames = 4;

// The random uniques and champions of the whole level once its rooms are up, in games where `bosses` Infectors came first.
int random_uniques(const GameData& data, const Character& hero, const Level& level, int bosses) {
    int found = 0;
    for (int game = 1; game <= kGames; ++game) {
        auto world = std::make_unique<World>(&data, -1, -1);
        world->enter(hero);
        world->fight.spawning.game = d2d::rules::Rng{ std::uint32_t(game) };
        const auto [x, y] = level.nearest_free(float(level.ds1.width()) / 2, float(level.ds1.height()) / 2);
        world->fight.rooms_up(level, x, y, true);                // he comes to a room in play
        for (int boss = 0; boss < bosses; ++boss)
            if (!world->seal_boss(level, kInfector, int(x * 5), int(y * 5))) return -1;
        world->fight.spawning.game = d2d::rules::Rng{ std::uint32_t(game) };
        for (const auto& room : level.rooms) world->fight.rooms_up(level, float(room.x) + float(room.width) / 2, float(room.y) + float(room.height) / 2, false);
        const auto count = [&](const auto& list) { found += int(std::ranges::count_if(list, [](const Monster& monster) { return monster.boss == Boss::unique || monster.boss == Boss::champion; })); };
        count(world->fight.monsters);
        for (const auto& [where, list] : world->fight.kept)
            if (where == &level) count(list);
    }
    return found;
}
}  // namespace

int main() try {
    const char* mpq_dir = std::getenv("D2_MPQ_DIR");
    const char* patch = std::getenv("D2_PATCH_INSTALLER");
    if (!mpq_dir || !fs::exists(fs::path(mpq_dir) / "d2data.mpq")) { std::puts("SKIP: no d2data.mpq (D2_MPQ_DIR)"); return D2D_TEST_SKIPPED; }
    auto data = load_game_data(mpq_dir, patch ? fs::path(patch) : fs::path{}, 0x1234);
    if (!data || !data->patched) { std::puts("SKIP: needs the 1.14d data (D2_PATCH_INSTALLER)"); return D2D_TEST_SKIPPED; }
    d2d::rules::Rng rng{ 7 };
    Character character;
    auto fresh = new_character(*data, d2d::d2s::kSorceress, "Counted", false, true, rng);
    character.character_class = d2d::d2s::kSorceress;
    character.name = "Counted";
    character.header = std::move(fresh.header);
    character.stats = fresh.stats;
    character.items = std::move(fresh.items);
    character.header.difficulty = { 0, 0x80, 0 };              // Nightmare
    character.panel = panel_stats(*data, character.header, character.items, character.stats);
    const auto* level = data->level(kSanctuary);
    if (!level) { std::puts("FAIL: no Chaos Sanctuary"); return 1; }
    const int most = level->mon.umax[1];
    const int alone = random_uniques(*data, character, *level, 0), with = random_uniques(*data, character, *level, most);
    std::printf("%d games, MonUMax %d: %d random uniques and champions; %d with that many quest bosses made first\n", kGames, most, alone, with);
    if (most <= 0 || alone <= 0) { std::puts("FAIL: no random unique to hold back"); return 1; }
    if (with) { std::puts("FAIL: a quest's boss isn't counted"); return 1; }
    std::puts("OK: a quest's superunique counts as one of its level's uniques (FUN_005a0320)");
    return 0;
} catch (const std::exception& error) {
    std::printf("test_fixed_boss_count: %s\n", error.what());
    return 1;
}
