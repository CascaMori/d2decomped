// SPDX-License-Identifier: GPL-3.0-or-later
// test-links: game
// A client unit's first seed (FUN_00465fd0, 0x46606a..0x466093): {1, 666}; with a room at its spot,
// that room's client seed stepped once and {its low word, 666}. Each room's stream starts at its
// room1 seed. Initial object and monster assignments share the room list.

#include <ai.hpp>
#include <ai/units.hpp>
#include <gamedata.hpp>
#include <gamedata_load.hpp>
#include <level.hpp>
#include <level_ids.hpp>
#include <missile_flight.hpp>
#include <rules.hpp>
#include <spawning.hpp>

#include <array>
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <filesystem>
#include <vector>

using namespace d2d::game;

// The original 0x4c packet for skill 299 selects A1. FUN_004af2e0
// requests row 593 on update 9 and FUN_004af4c0 requests 592 on update 10.
static void imp_attack(const GameData& data, const Level& level, int room, bool early, bool interrupt = false) {
    d2d::rules::Rng rng{ 3 };
    std::array pack{ make_monster(data, int(data.mon_bin.at(493)), 30.5f, 82.1f, rng, 0) };
    auto& imp = pack.front();
    imp.skill = 299;
    set_mode(data, imp, "A1", 0);
    imp.next_act = 1000;
    std::array<Foe, 1> foes{};
    foes[0].alive = true;
    foes[0].size = 2;
    foes[0].x = 31.7f;
    foes[0].y = 80.3f;
    std::vector<Missile> shots;
    const Crowd crowd;
    const auto update = [&](std::uint32_t now) {
        monster_update(data, level, imp, foes, rng, now, 0.04f, crowd, shots, pack);
    };
    update(320);
    assert(shots.empty());
    update(360);
    assert(shots.size() == 1 && shots.front().info == &data.missiles.at("impmiss22"));
    // The flight pass seeds the first missile in the room where it was made.
    missiles_update(level, shots, {}, rng, 360, [](float, float) { return std::vector<std::array<int, 4>>{}; },
                    [](Missile&) { return false; }, [](int) { return true; }, [](Missile&) {});
    assert(shots.size() == 1 && shots.front().client_seed.low == 0xf6769f17);
    if (interrupt) {
        set_mode(data, imp, "GH", 380);
        update(400);
        assert(level.client_rooms.at(std::size_t(room)).low == 0xf6769f17);
        return;
    }
    const auto server = rng;
    const auto caster = imp.seed;
    if (early) assert(client_unit_seed(level, room).low == 0x40162c99);
    update(400);
    assert(level.client_rooms.at(std::size_t(room)).low == (early ? 0x0948aabc : 0x40162c99));
    if (!early) assert(client_unit_seed(level, room).low == 0x0948aabc);
    update(440);
    assert(level.client_rooms.at(std::size_t(room)).low == 0x0948aabc);
    assert(shots.size() == 1);
    assert(rng.low == server.low && rng.high == server.high);
    assert(imp.seed.low == caster.low && imp.seed.high == caster.high);
}

// Captured before FUN_0052d0f0 at (24,80) on seed 3. FUN_0053a8e0 sends
// 493,493,493,442,438,453,453,434,161,482,482. The client handles both
// 0xac and 0x51 before a subsequent projectile or portal can draw.
static void highlands(const fs::path& data_dir, const fs::path& patch, bool extended) {
    auto data = load_game_data(data_dir, patch, 3);
    assert(data);
    auto level = build_level(*data, *data->builder, d2d::rules::level_ids::kFrigidHighlands);
    assert(level);
    auto spawning = start_spawning(*data, 0);
    auto& state = spawning.levels[level.get()];
    for (const int y : { 72, 80, 88 })
        for (const int x : { 24, 32, 40 })
            state.order.push_back(std::size_t(room_of(*level, float(x), float(y))));
    const auto room = std::size_t(room_of(*level, 24, 80));
    relevel(*level, state.order, &*data, &spawning);
    level->room1_seeds.at(room) = 0x7b033002;
    spawning.objects.low = extended ? 0xcf413754 : 0xc43d7d7d;
    spawning.objects.high = extended ? 0x5d67f7a9 : 0x49971230;
    spawning.game.low = extended ? 0x128c412f : 0x0f3ce77c;
    spawning.game.high = extended ? 0x213c5052 : 0x0228a137;
    room_objects(*data, spawning, *level, room);
    std::vector<std::uint32_t> seeds;
    for (const auto& npc : level->npcs)
        if (npc.room == int(room) && npc.root == "objects") seeds.push_back(npc.client_seed.low);
    std::vector<int> monsters;
    for (const auto& spawn : state.spawns) monsters.push_back(spawn.type);
    if (!extended) {
        assert((monsters == std::vector<int>{ 434, 453, 453 }));
        assert((seeds == std::vector<std::uint32_t>{ 0x99ab4d5e, 0xaf068a22, 0xc3bc8421 }));
        assert(client_unit_seed(*level, int(room)).low == 0xa80be091);
        return;
    }
    assert((monsters == std::vector<int>{ 434, 453, 453, 442, 493, 493, 493 }));
    assert((seeds == std::vector<std::uint32_t>{ 0xb5143007, 0x850fbd11, 0x74351fbd, 0xaf068a22 }));
    seed_client_units(*level);   // the fallback pass must leave these alone
    assert(level->client_rooms.at(room).low == 0xb5143007 && level->client_rooms.at(room).high == 0x377fb9b4);
    const auto assigned = level->client_rooms.at(room);
    imp_attack(*data, *level, int(room), false, true);
    for (bool early : { false, true }) {
        level->client_rooms.at(room) = assigned;
        imp_attack(*data, *level, int(room), early);
    }
}

static void reentry(const fs::path& data_dir, const fs::path& patch) {
    auto data = load_game_data(data_dir, patch, 3);
    assert(data);
    auto level = build_level(*data, *data->builder, d2d::rules::level_ids::kFrigidHighlands);
    assert(level);
    auto spawning = start_spawning(*data, 0);
    const auto room = std::size_t(room_of(*level, 24, 80));
    player_moved(*data, spawning, *level, 32, 80, true);
    assert(level->room1_seeds.at(room) == 0x7b033002);
    const auto saved = level->client_rooms.at(room);
    player_moved(*data, spawning, *level, 41, 80, false);
    player_moved(*data, spawning, *level, 32, 80, false);
    const auto& state = spawning.levels.at(level.get());
    assert(state.live.at(room));
    assert(level->client_rooms.at(room).low == saved.low && level->client_rooms.at(room).high == saved.high);

    player_moved(*data, spawning, *level, 26, 26, true);
    const RoomPosition player{ level.get(), 26, 26 };
    for (int frame = 0; frame < 12 * 11; ++frame) {
        sweep_idle_rooms(*data, spawning, { &player, 1 });
        step_client_ring(*data, spawning, { &player, 1 });
    }
    assert(!state.live.at(room));
    player_moved(*data, spawning, *level, 32, 80, true);
    assert(state.live.at(room));
    assert(level->room1_seeds.at(room) == 0x7b033002);
    assert(client_unit_seed(*level, int(room)).low == 0x6a011424);
}

int main() try {
    // By hand: a level of two rooms, their room1 seeds 5 and 9.
    Level level;
    level.rooms.resize(2);
    level.room1_seeds = { 5, 9 };
    d2d::rules::Rng first{ 5 }, second{ 9 };
    assert(client_unit_seed(level, -1).low == 1 && client_unit_seed(level, -1).high == 666);
    assert(client_unit_seed(level, 0).low == first.next());
    assert(client_unit_seed(level, 1).low == second.next());
    assert(client_unit_seed(level, 0).low == first.next());      // the room's stream steps per unit
    assert(client_unit_seed(level, 0).high == 666);
    level.room1_seeds[1] = 13;                                     // relevel laid room 1 anew: its stream starts over
    d2d::rules::Rng fresh{ 13 };
    assert(client_unit_seed(level, 1).low == fresh.next());

    const char* mpq_dir = std::getenv("D2_MPQ_DIR");
    const char* home = std::getenv("HOME");
    const fs::path data_dir = mpq_dir ? fs::path(mpq_dir) : fs::path(home ? home : "") / "Workspace/private/diablo2";
    if (!fs::exists(data_dir / "d2data.mpq")) {                   // the by-hand part ran: only the data part skips
        std::printf("SKIP: the Blood Moor's objects: no d2data.mpq in %s\n", data_dir.string().c_str());
        return 0;
    }
    const char* patch = std::getenv("D2_PATCH_INSTALLER");
    reentry(data_dir, patch ? fs::path(patch) : fs::path{});
    for (bool extended : { false, true }) highlands(data_dir, patch ? fs::path(patch) : fs::path{}, extended);
    auto data = load_game_data(data_dir, patch ? fs::path(patch) : fs::path{}, 0x1234);
    assert(data);
    // Count the room draws independently from the finished population.
    const auto* moor = data->level(d2d::rules::level_ids::kBloodMoor);
    assert(moor && !moor->rooms.empty());
    Spawning spawning;
    populate_level(*data, spawning, *moor);                        // every room up: their objects made
    std::vector<int> counts(moor->rooms.size());
    for (const auto& spawn : spawning.levels.at(moor).spawns) {
        const int room = room_of(*moor, float(spawn.x) / 5, float(spawn.y) / 5);
        if (room >= 0) ++counts.at(std::size_t(room));
    }
    int objects = 0, roomed = 0;
    for (const auto& npc : moor->npcs) {
        if (npc.root != "objects") continue;
        ++objects;
        assert(npc.client_seeded);
        const int room = npc.room >= 0 ? npc.room : room_of(*moor, npc.x, npc.y);
        if (room < 0) { assert(npc.client_seed.low == 1); continue; }
        ++roomed;
        ++counts.at(std::size_t(room));
        assert(npc.client_seed.high == 666);
    }
    for (std::size_t i = 0; i < counts.size(); ++i) {
        d2d::rules::Rng expected{ moor->room1_seeds.at(i) };
        for (int k = 0; k < counts[i]; ++k) expected.next();
        assert(moor->client_rooms.at(i).low == expected.low && moor->client_rooms.at(i).high == expected.high);
    }
    // A camp has no room list: its objects aren't seeded here, so each keeps its spot (object_frame_delta).
    int camp_objects = 0;
    for (const auto& npc : data->town.npcs)
        if (data->town.rooms.empty() && npc.root == "objects") { assert(!npc.client_seeded); ++camp_objects; }
    assert(!data->town.rooms.empty() || camp_objects > 0);
    std::printf("Blood Moor: %d objects, %d in a room\n", objects, roomed);
    std::fflush(stdout);
    assert(roomed > 0);
    std::printf("test_client_seeds: ok\n");
    return 0;
} catch (const std::exception& error) {
    std::printf("test_client_seeds: %s\n", error.what());
    return 1;
}
