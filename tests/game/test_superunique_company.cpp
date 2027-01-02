// SPDX-License-Identifier: GPL-3.0-or-later
// test-links: game
// Who comes with a superunique. FUN_005a49b0's switch makes some of them units besides their minions: each row's against
// game.exe (superunique_company, tools/emu/superunique_company.py). Then the quests' bosses (World::seal_boss: the
// seals', the Ancients, Nihlathak, Baal's waves) on their own levels: everyone who stands there on each difficulty, as
// `superunique_company.py --live` counts them in a game of game.exe's, all in the boss's group, nobody in another or closed in by walls
// (the pack's own middle can be, for a moment: game.exe's stand 3 apart too).
// Needs the game data; SKIPs without it.
#include <ai.hpp>
#include <ai/units.hpp>
#include <character.hpp>
#include <character_store.hpp>
#include <d2s.hpp>
#include <fight.hpp>
#include <gamedata.hpp>
#include <gamedata_load.hpp>
#include <level.hpp>
#include <npc.hpp>
#include <quests.hpp>
#include <quests_act5.hpp>
#include <rules.hpp>
#include <uniques.hpp>
#include <world.hpp>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <filesystem>
#include <memory>
#include <utility>
#include <vector>

namespace fs = std::filesystem;
using namespace d2d::game;
using d2d::rules::Boss;

namespace {
struct Group { int row, count; };
struct Case {
    int row, difficulty, level;
    std::uint32_t seed;
    bool once, corpse_noselect;
    int attached;
    std::array<Group, 5> groups;
    int radius;
    std::uint32_t after_low, after_high;
};
constexpr Case kCases[] = {
#include "../superunique_company_cases.inc"
};

// A quest's boss: its level, the object he's made at (0: the open floor), everyone made on Normal / Nightmare / Hell, the
// company among them (MonStats hcIdx, count).
struct Fixed { int super, level, object; std::array<int, 3> made; Group company; };
constexpr Fixed kFixed[] = {
    { 0x24, 108, 0, { 10, 11, 12 }, {} }, { 0x25, 108, 0, { 6, 7, 8 }, {} }, { 0x26, 108, 0, { 10, 11, 12 }, {} },
    { 0x2b, 120, 474, { 1, 1, 1 }, {} }, { 0x2c, 120, 475, { 1, 1, 1 }, {} }, { 0x2d, 120, 476, { 1, 1, 1 }, {} },
    { 0x3c, 124, 462, { 21, 21, 21 }, { 458, 20 } },
    { 61, 131, 0, { 6, 7, 8 }, {} }, { 62, 131, 0, { 14, 15, 16 }, { 381, 10 } }, { 63, 131, 0, { 6, 7, 8 }, {} },
    { 64, 131, 0, { 9, 10, 11 }, {} }, { 65, 131, 0, { 6, 7, 8 }, {} },
};
constexpr int kSeeds = 10;

int g_bad = 0;
void check(bool good, const char* what, int super, int difficulty) {
    if (good) return;
    std::printf("FAIL: superunique %d, difficulty %d: %s\n", super, difficulty, what);
    ++g_bad;
}

void cases(const GameData& data, World& world) {
    const Level nowhere{};
    for (const auto& want : kCases) {
        const auto* level = want.level ? data.level(want.level) : &nowhere;
        if (!level) { check(false, "no level", want.row, want.difficulty); continue; }
        std::vector<int> rows;
        for (const auto& group : want.groups) rows.insert(rows.end(), std::size_t(group.count), group.count ? int(data.mon_bin[std::size_t(group.row)]) : 0);
        d2d::rules::Rng own{ want.seed };
        const auto company = superunique_company(data, *level, want.row, own);
        check(company.rows == rows && (rows.empty() || company.radius == want.radius), "its company", want.row, want.difficulty);
        check(own.low == want.after_low && own.high == want.after_high, "his seed after it", want.row, want.difficulty);
        const auto& super = data.superuniques[std::size_t(want.row)];
        check(super.stacks != want.once, "once a game", want.row, want.difficulty);
        // State 118 on him (FUN_00639db0), and who is in his group (FUN_0058f030).
        auto boss = make_monster(data, super.type, 10.f, 10.f, world.fight.rng, want.difficulty);
        const bool before = boss.half_freeze;
        make_boss(data, boss, Boss::superunique, {}, want.row, 0, want.difficulty, boss.seed, 1);
        check(!before && boss.half_freeze == want.corpse_noselect, "state 118", want.row, want.difficulty);
        world.fight.monsters.clear();
        const int leader = world.fight.add_monster(std::move(boss));
        for (const int row : rows) {
            auto unit = make_monster(data, row, 12.f, 10.f, world.fight.rng, want.difficulty);
            unit.leader = leader;
            world.fight.add_monster(std::move(unit));
        }
        check(std::ranges::count(world.fight.monsters, world.fight.monsters.front().id, &Monster::party_owner) == want.attached, "his group", want.row, want.difficulty);
    }
}

// No neighbouring subtile takes it, `all` standing.
bool walled_in(const Level& level, const Crowd& all, const Monster& monster) {
    for (int row = -1; row <= 1; ++row)
        for (int column = -1; column <= 1; ++column) {
            const float to_x = monster.unit.x + float(column) * 0.2f, to_y = monster.unit.y + float(row) * 0.2f;
            if ((row || column) && !level.unit_blocked(to_x, to_y, monster.unit.shape) && !all.at(to_x, to_y, &monster.unit)) return false;
        }
    return true;
}

void fixed(const GameData& data, World& world) {
    for (const auto& want : kFixed) {
        const auto* level = data.level(want.level);
        if (!level) { check(false, "no level", want.super, 0); continue; }
        auto [x, y] = level->nearest_free(float(level->ds1.width()) / 2, float(level->ds1.height()) / 2);
        world.arrive(level, x, y, "a test");                     // its objects are laid as it's come to
        if (want.object) {
            world.fight.rooms_up(*level, x, y, true);
            auto found = std::ranges::find(level->npcs, want.object, &Npc::object_id);
            for (std::size_t room = 0; room < level->rooms.size() && found == level->npcs.end(); ++room) {   // its room comes up as it's walked to
                const auto& area = level->rooms[room];
                world.fight.rooms_up(*level, float(area.x) + float(area.width) / 2, float(area.y) + float(area.height) / 2, false);
                found = std::ranges::find(level->npcs, want.object, &Npc::object_id);
            }
            if (found == level->npcs.end()) { check(false, "no marker", want.super, 0); continue; }
            x = found->x; y = found->y;
        }
        for (int difficulty = 0; difficulty < 3; ++difficulty) {
            auto& header = world.actor->character.header;
            header.difficulty = {};
            header.difficulty[std::size_t(difficulty)] = 0x80;
            int fewest = 1000, most = 0, packed = 0;
            for (int seed = 1; seed <= kSeeds; ++seed) {
                auto& made = world.fight.monsters;
                made.clear();
                world.fight.spawning.game = d2d::rules::Rng{ std::uint32_t(seed) };
                check(world.seal_boss(*level, want.super, int(x * 5), int(y * 5)), "not made", want.super, difficulty);
                if (made.empty()) continue;
                fewest = std::min(fewest, int(made.size())); most = std::max(most, int(made.size()));
                int company = 0, others = 0, walled = 0, overlaps = 0, steps = 0;
                Crowd before, all;
                for (const auto& monster : made) all.units.push_back(&monster.unit);
                for (const auto& monster : made) {
                    const bool plain = monster.boss == Boss::none;
                    company += plain && monster.type == int(data.mon_bin[std::size_t(want.company.row)]);
                    others += &monster != &made.front() && monster.party_owner != made.front().id;
                    walled += plain && walled_in(*level, {}, monster);
                    packed += plain && walled_in(*level, all, monster);
                    overlaps += before.at(monster.unit.x, monster.unit.y, monster.unit.shape, nullptr);
                    before.units.push_back(&monster.unit);
                    check(!plain || (monster.mods.empty() && monster.alive() && monster.align == made.front().align), "a plain one of his side", want.super, difficulty);
                }
                // Each unit takes one draw of the game's seed (an Ancient's gear two more a piece).
                d2d::rules::Rng stream{ std::uint32_t(seed) };
                while (steps < 1000 && (stream.low != world.fight.spawning.game.low || stream.high != world.fight.spawning.game.high)) { stream.next(); ++steps; }
                check(want.level == 120 || steps == int(made.size()), "the game seed's steps", want.super, difficulty);
                check(company == want.company.count, "his company's count", want.super, difficulty);
                check(!others, "one out of his group", want.super, difficulty);
                check(!overlaps, "two on one spot", want.super, difficulty);
                check(!walled, "one of the company walled in", want.super, difficulty);
            }
            std::printf("%-22s difficulty %d: %d..%d stand there (game.exe %d), %d in the pack's middle in %d goes\n", data.superuniques[std::size_t(want.super)].name.c_str(), difficulty, fewest, most, want.made[std::size_t(difficulty)], packed, kSeeds);
            check(fewest == want.made[std::size_t(difficulty)] && most == fewest, "how many stand there", want.super, difficulty);
        }
    }
}

// Achmel's wave with him and his minions dead: Baal's next one waits for the mages (BaalThrone's think, FUN_005ef320:
// any other living monster of his side within 64), and comes once they're dead.
void next_wave(const GameData& data, World& world) {
    const auto* throne = data.level(131);
    const auto [x, y] = throne->nearest_free(float(throne->ds1.width()) / 2, float(throne->ds1.height()) / 2);
    auto& pack = world.fight.monsters;
    pack.clear();
    auto baal = make_monster(data, int(data.mon_bin[543]), x, y, world.fight.rng, 0);
    baal.ai_state = 2;                                          // two waves sent
    world.fight.add_monster(std::move(baal));
    static_cast<void>(world.seal_boss(*throne, 62, int(x * 5), int(y * 5) + 13));
    const auto sends = [&] {                                     // whether he starts on the next wave
        auto trial = pack;
        std::vector<Missile> shots;
        const Crowd crowd;
        std::vector<Foe> nobody(1);   // monster_update takes one at least: a dead one
        nobody[0].alive = false;
        d2d::rules::Rng rng{ 1 };
        monster_update(data, *throne, trial[0], nobody, rng, 1000000, 0.04f, crowd, shots, trial);
        return trial[0].mode == "S3";
    };
    const auto fall = [&](bool mages) {
        for (std::size_t i = 1; i < pack.size(); ++i)
            if (mages == (pack[i].type == int(data.mon_bin[381]))) { pack[i].hit_points = 0; pack[i].mode = "DD"; }
    };
    check(!sends(), "the next wave with this one alive", 62, 0);
    fall(false);
    check(!sends(), "the next wave with the mages alive", 62, 0);
    fall(true);
    check(sends(), "no next wave with all dead", 62, 0);
}

// Nihlathak's quest is bound to him alone (FUN_005436b0(0x22)): his company's deaths do nothing, his does it with them alive.
void nihlathak_quest(const GameData& data, World& world) {
    using Quest = d2d::rules::BetrayalQuest;
    world.betrayal = {};
    world.betrayal.open = true;
    auto& bits = world.actor->character.header.quests[0];
    world.actor->character.header.difficulty = { 0x80, 0, 0 };
    bits = {};
    const auto told = [&] { return d2d::rules::quest::bit(bits, Quest::kQuest, 13) || d2d::rules::quest::bit(bits, Quest::kQuest, 14); };
    const auto kill = [&](int hc_idx) { world.act5_kill({ .type = int(data.mon_bin[std::size_t(hc_idx)]), .x = 5, .y = 5, .level = 124, .killer = world.actor->id }, 1000); };
    for (int i = 0; i < 20; ++i) kill(458);
    check(!told(), "his company finishes his quest", 0x3c, 0);
    kill(526);
    check(told(), "his death doesn't finish his quest", 0x3c, 0);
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
    auto fresh = new_character(*data, d2d::d2s::kSorceress, "Company", false, true, rng);
    character.character_class = d2d::d2s::kSorceress;
    character.name = "Company";
    character.header = std::move(fresh.header);
    character.stats = fresh.stats;
    character.items = std::move(fresh.items);
    character.panel = panel_stats(*data, character.header, character.items, character.stats);
    auto world = std::make_unique<World>(&*data, -1, -1);
    world->enter(character);
    cases(*data, *world);
    fixed(*data, *world);
    next_wave(*data, *world);
    nihlathak_quest(*data, *world);
    if (g_bad) { std::printf("%d checks failed\n", g_bad); return 1; }
    std::puts("OK: a superunique's company is game.exe's (FUN_005a49b0)");
    return 0;
} catch (const std::exception& error) {
    std::printf("test_superunique_company: %s\n", error.what());
    return 1;
}
