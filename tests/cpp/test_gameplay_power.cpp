#include <iostream>
#include <cassert>
#include <vector>

#include "src/core/world.h"
#include "src/core/input.h"

#include "src/core/item.cpp"
#include "src/entities/player.cpp"

static InputFrame make_idle_frame(uint32_t tick) {
    InputFrame f;
    f.kind = InputFrame::Kind::PlayerInput;
    f.tick = tick;
    return f;
}

void test_farming_pipeline() {
    std::cout << "[Test 1] Farming pipeline (till, plant, water, grow, harvest)..." << std::endl;
    SimWorld world;
    world.set_seed(42);
    int64_t cell_size = 2 * ONE;
    world.generate_player_map(42, 64, 64, cell_size);

    int32_t sx = world.get_starter_spawn_x();
    int32_t sy = world.get_starter_spawn_y();
    world.spawn_entity(EntityType::PLAYER, sx * cell_size + cell_size / 2, sy * cell_size + cell_size / 2, ONE / 2, 100);

    int32_t tx = sx + 1;
    int32_t ty = sy;
    size_t idx = (size_t)ty * 64 + tx;

    // Land starts dry/untilled; planting before tilling must fail
    assert(world.get_surface_type()[idx] == (uint8_t)Generation::SurfaceType::DRY_SOIL);
    assert(!world.plant_crop(tx, ty, 1));

    // Till then plant & water
    assert(world.till_soil(tx, ty));
    assert(world.get_surface_type()[idx] == (uint8_t)Generation::SurfaceType::TILLED_SOIL);
    assert(world.plant_crop(tx, ty, 1));
    assert(world.water_soil(tx, ty, 40 * ONE));
    assert(world.get_soil_moisture(tx, ty) >= 40 * ONE);

    // Advance until mature
    for (int i = 0; i < 3600; ++i) {
        world.tick(make_idle_frame(world.current_tick()));
        if (world.is_crop_mature(tx, ty)) break;
    }
    assert(world.is_crop_mature(tx, ty));
    assert(world.harvest_crop(tx, ty));
    assert(world.get_crop_type()[idx] == 0);
    std::cout << "  [PASS] Till -> Plant -> Water -> Grow -> Harvest verified." << std::endl;
}

void test_solar_hydro_and_sprinklers() {
    std::cout << "[Test 2] Solar/Hydro electricity generation, batteries & sprinklers..." << std::endl;
    SimWorld world;
    world.set_seed(77);
    int64_t cell_size = 2 * ONE;
    world.set_map_dimensions(32, 32, cell_size);

    std::vector<int32_t> elev(32 * 32, 12 * ONE);
    std::vector<uint8_t> surf(32 * 32, (uint8_t)Generation::SurfaceType::DRY_SOIL);
    std::vector<uint8_t> rivers(32 * 32, 0);
    // Create a flowing river strip along x = 10
    for (int y = 0; y < 32; ++y) {
        rivers[y * 32 + 10] = 2; // Tier 2 river
        surf[y * 32 + 10] = (uint8_t)Generation::SurfaceType::WATER_DEEP;
    }
    world.set_elevation(elev);
    world.set_surface_type(surf);
    world.set_rivers(rivers);
    world.set_weather_state((uint8_t)WeatherState::CLEAR);
    world.set_weather_timer(5000);

    // Spawn player at (14, 14) so chunks are active
    world.spawn_entity(EntityType::PLAYER, 14 * cell_size, 14 * cell_size, ONE / 2, 100);

    // Test Solar Panel at noon vs night
    world.set_time_of_day(ONE / 2); // Noon (0.50)
    assert(world.get_solar_irradiance() > (90 * ONE) / 100);
    assert(world.try_place_structure(14, 14, (uint8_t)StructureType::SOLAR_PANEL));
    world.tick(make_idle_frame(world.current_tick()));
    assert(world.get_solar_power_gen() >= 35 * ONE);

    // Place Battery & Sprinkler + Well nearby
    assert(world.try_place_structure(15, 14, (uint8_t)StructureType::BATTERY));
    assert(world.try_place_structure(14, 15, (uint8_t)StructureType::WELL));
    assert(world.try_place_structure(15, 15, (uint8_t)StructureType::SPRINKLER_SMALL));

    // Charge battery during day
    for (int i = 0; i < 60; ++i) {
        world.tick(make_idle_frame(world.current_tick()));
    }
    assert(world.get_total_power_stored() > 0);
    assert(world.get_tile_powered()[15 * 32 + 15] >= 50);
    assert(world.get_soil_moisture(16, 15) > 0); // Sprinkler sprayed adjacent tile!

    // Nighttime: Solar drops to 0, Battery keeps sprinkler powered
    world.set_time_of_day(0); // Midnight
    assert(world.get_solar_irradiance() == 0);
    world.tick(make_idle_frame(world.current_tick()));
    assert(world.get_solar_power_gen() == 0);
    assert(world.get_tile_powered()[15 * 32 + 15] >= 50);

    // Hydro Turbine: cannot place far from river, CAN place adjacent to river
    assert(!world.can_place_structure(20, 20, (uint8_t)StructureType::HYDRO_TURBINE));
    assert(world.try_place_structure(11, 14, (uint8_t)StructureType::HYDRO_TURBINE));
    world.tick(make_idle_frame(world.current_tick()));
    assert(world.get_hydro_power_gen() >= 50 * ONE);

    // Snapshot / Restore determinism check with power grid active
    BisectSnapshot snap = world.snapshot();
    uint64_t hash_before = world.get_state_hash();
    std::vector<uint8_t> bytes = SimWorld::serialize_snapshot(snap);
    BisectSnapshot restored;
    assert(SimWorld::deserialize_snapshot(restored, bytes.data(), bytes.size()) != nullptr);

    SimWorld w2;
    w2.restore(restored);
    assert(w2.get_state_hash() == hash_before);
    for (int i = 0; i < 120; ++i) {
        world.tick(make_idle_frame(world.current_tick()));
        w2.tick(make_idle_frame(w2.current_tick()));
    }
    assert(world.get_state_hash() == w2.get_state_hash());

    std::cout << "  [PASS] Solar, Hydro, Battery, Sprinkler & Snapshot Determinism verified." << std::endl;
}

void test_hydro_turbine_hydraulic_q_coupling() {
    std::cout << "[Test 3] Hydro Turbine coupled to HydraulicGraph Q (flow_rate)..." << std::endl;
    SimWorld world;
    world.set_seed(99);
    int64_t cell_size = 2 * ONE;
    world.set_map_dimensions(16, 16, cell_size);

    std::vector<int32_t> elev(16 * 16, 10 * ONE);
    std::vector<uint8_t> surf(16 * 16, (uint8_t)Generation::SurfaceType::DRY_SOIL);
    std::vector<uint8_t> rivers(16 * 16, 0);
    std::vector<int32_t> belt_tiles;
    for (int y = 0; y < 16; ++y) {
        int32_t idx = y * 16 + 8;
        rivers[idx] = 2;
        surf[idx] = (uint8_t)Generation::SurfaceType::WATER_SHALLOW;
        belt_tiles.push_back(idx);
    }
    world.set_elevation(elev);
    world.set_surface_type(surf);
    world.set_rivers(rivers);
    world.spawn_entity(EntityType::PLAYER, 8 * cell_size, 8 * cell_size, ONE / 2, 100);

    Hydrology::HydraulicGraph hg;
    hg.set_dimensions(16, 16);
    hg.add_river_belt(0, 0, 80LL * ONE, belt_tiles, 0, 0, 2);
    world.set_hydraulic_graph(hg);

    // Place Hydro Turbine on riverbank at (9, 8)
    assert(world.try_place_structure(9, 8, (uint8_t)StructureType::HYDRO_TURBINE));
    world.tick(make_idle_frame(world.current_tick()));
    assert(world.get_hydro_power_gen() == 80LL * ONE);

    // Add a pump upstream drawing 30 units -> Q drops to 50 -> power drops to 50W
    world.get_hydraulic_graph_mut().add_pump(3 * 16 + 8, 30LL * ONE);
    world.tick(make_idle_frame(world.current_tick()));
    assert(world.get_hydro_power_gen() == 50LL * ONE);

    // Over-pump dry (draw 90 >= 80) -> Q = 0, is_dry = true -> power drops to 0W
    world.get_hydraulic_graph_mut().add_pump(4 * 16 + 8, 60LL * ONE);
    world.tick(make_idle_frame(world.current_tick()));
    assert(world.get_hydro_power_gen() == 0);

    std::cout << "  [PASS] Hydro Turbine scales directly with HydraulicGraph Q (80W -> 50W -> 0W)." << std::endl;
}

void test_new_crops_and_homestead_structures() {
    std::cout << "[Test 4] Carrot/Potato crops & Farmhouse/Fence/Chest structures..." << std::endl;
    SimWorld world;
    world.set_seed(101);
    int64_t cell_size = 2 * ONE;
    world.set_map_dimensions(16, 16, cell_size);

    std::vector<int32_t> elev(16 * 16, 10 * ONE);
    std::vector<uint8_t> surf(16 * 16, (uint8_t)Generation::SurfaceType::DRY_SOIL);
    std::vector<int32_t> npk(16 * 16, 50 * ONE);
    world.set_elevation(elev);
    world.set_surface_type(surf);
    world.set_soil_nitrogen(npk);
    world.set_soil_phosphorus(npk);
    world.set_soil_potassium(npk);
    world.set_soil_calcium(npk);
    world.set_soil_magnesium(npk);
    world.set_soil_sulfur(npk);
    world.spawn_entity(EntityType::PLAYER, 8 * cell_size, 8 * cell_size, ONE / 2, 100);

    // Plant Carrot (4) and Potato (5)
    assert(world.till_soil(6, 6));
    assert(world.till_soil(7, 6));
    assert(world.plant_crop(6, 6, 4));
    assert(world.plant_crop(7, 6, 5));
    assert(world.water_soil(6, 6, 40 * ONE));
    assert(world.water_soil(7, 6, 40 * ONE));
    for (int i = 0; i < 3600; ++i) {
        world.tick(make_idle_frame(world.current_tick()));
        if (world.is_crop_mature(6, 6) && world.is_crop_mature(7, 6)) break;
    }
    assert(world.is_crop_mature(6, 6) && world.harvest_crop(6, 6));
    assert(world.is_crop_mature(7, 6) && world.harvest_crop(7, 6));

    // Place Farmhouse (11), Fence (12), Chest (13) on dry soil
    assert(world.try_place_structure(9, 8, (uint8_t)StructureType::FARMHOUSE));
    assert(world.try_place_structure(10, 8, (uint8_t)StructureType::FENCE));
    assert(world.try_place_structure(11, 8, (uint8_t)StructureType::CHEST));
    assert(!world.can_place_structure(9, 8, (uint8_t)StructureType::CHEST));
    // Verify none conduct water pressure
    assert(world.try_place_structure(10, 9, (uint8_t)StructureType::WELL));
    world.tick(make_idle_frame(world.current_tick()));
    assert(world.get_water_pressure()[8 * 16 + 10] == 0);

    std::cout << "  [PASS] Carrot, Potato, Farmhouse, Fence & Chest verified." << std::endl;
}

void test_wind_cistern_and_canal_coupling() {
    std::cout << "[Test 5] Wind Turbine, Water Cistern buffer & voxel canal coupling..." << std::endl;
    SimWorld world;
    world.set_seed(77);
    world.set_map_dimensions(16, 16, 2 * ONE);
    std::vector<int32_t> elev(256, 25 * ONE);
    std::vector<uint8_t> surf(256, (uint8_t)Generation::SurfaceType::DRY_SOIL);
    world.set_elevation(elev);
    world.set_surface_type(surf);
    world.set_time_of_day(0); // Midnight (Solar = 0W)

    // Wind Turbine works at midnight and boosts with elevation (>10m -> +15W)
    assert(world.try_place_structure(4, 4, (uint8_t)StructureType::WIND_TURBINE));
    world.tick(make_idle_frame(world.current_tick()));
    assert(world.get_wind_power_gen() >= 25 * ONE);
    assert(world.get_tile_powered()[4 * 16 + 4] == 100);

    // Water Cistern charges from Well, then sustains Channel after Well is removed
    assert(world.try_place_structure(8, 8, (uint8_t)StructureType::WELL));
    assert(world.try_place_structure(9, 8, (uint8_t)StructureType::WATER_CISTERN));
    assert(world.try_place_structure(10, 8, (uint8_t)StructureType::CHANNEL));
    for (int i = 0; i < 10; ++i) {
        world.tick(make_idle_frame(world.current_tick()));
    }
    assert(world.get_water_stored()[8 * 16 + 9] > 0);
    world.remove_structure(8, 8);
    world.tick(make_idle_frame(world.current_tick()));
    assert(world.get_water_pressure()[8 * 16 + 9] > 0);
    assert(world.get_water_pressure()[8 * 16 + 10] > 0);

    // Voxel canal water feeds adjacent Channel passively
    world.place_voxel_water(2, 12, true);
    assert(world.try_place_structure(3, 12, (uint8_t)StructureType::CHANNEL));
    world.tick(make_idle_frame(world.current_tick()));
    assert(world.get_water_pressure()[12 * 16 + 3] > 0);

    std::cout << "  [PASS] Wind Turbine, Water Cistern & voxel canal coupling verified." << std::endl;
}

int main() {
    test_farming_pipeline();
    test_solar_hydro_and_sprinklers();
    test_hydro_turbine_hydraulic_q_coupling();
    test_new_crops_and_homestead_structures();
    test_wind_cistern_and_canal_coupling();
    std::cout << "\n[SUCCESS] All Gameplay & Power Tests Passed!" << std::endl;
    return 0;
}
