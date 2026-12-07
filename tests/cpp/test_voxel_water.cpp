#include "../../src/core/world.h"
#include "src/core/item.cpp"
#include "src/entities/player.cpp"
#include <cassert>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <numeric>
#include <vector>

#define TEST_REQUIRE(cond)                                                          \
    do {                                                                            \
        if (!(cond)) {                                                              \
            std::cerr << "[FAIL] " << #cond << " at line " << __LINE__ << "\n";    \
            std::exit(1);                                                           \
        }                                                                           \
    } while (0)

static int64_t sum_water_vol(const SimWorld& w) {
    int64_t total = 0;
    for (int32_t v : w.get_voxel_water_vol()) {
        total += v;
    }
    return total;
}

int main() {
    std::cout << "Running test_voxel_water..." << std::endl;

    // 1. Setup 16x16 world with a 3x3 basin surrounded by tall walls
    SimWorld world;
    const int32_t W = 16;
    const int32_t H = 16;
    world.set_map_dimensions(W, H, 64 * ONE);

    std::vector<int32_t> elev(W * H, 20 * ONE); // High walls
    for (int32_t y = 5; y <= 7; ++y) {
        for (int32_t x = 5; x <= 7; ++x) {
            elev[y * W + x] = 2 * ONE; // Flat basin floor
        }
    }
    world.set_elevation(elev);
    world.init_voxel_water();
    world.clear_voxel_water_dirty_chunks();

    // 2. Place finite water (4 half-voxels) at center of basin (6, 6)
    for (int k = 0; k < 4; ++k) {
        world.place_voxel_water(6, 6, false);
    }
    const int64_t initial_vol = sum_water_vol(world);
    assert(initial_vol == 4 * ONE);
    assert(!world.get_voxel_water_dirty_chunks().empty());
    assert(world.get_voxel_water_dirty_chunks()[0] == 1);
    world.clear_voxel_water_dirty_chunks();

    // 3. Step simulation and verify volume conservation + basin equalization
    for (int step = 0; step < 60; ++step) {
        world.tick_voxel_water(4096);
    }
    const int64_t after_vol = sum_water_vol(world);
    // Allow at most tiny integer-division remainder loss (or exact conservation)
    assert(after_vol <= initial_vol && (initial_vol - after_vol) < 512);

    // Every cell in the 3x3 basin should have received water and equalized
    int32_t min_v = world.get_voxel_water_vol()[5 * W + 5];
    int32_t max_v = min_v;
    for (int32_t y = 5; y <= 7; ++y) {
        for (int32_t x = 5; x <= 7; ++x) {
            int32_t v = world.get_voxel_water_vol()[y * W + x];
            assert(v > 0);
            if (v < min_v) min_v = v;
            if (v > max_v) max_v = v;
        }
    }
    assert((max_v - min_v) < 1024);

    // 4. Verify throttled SimWorld::tick() update rate (every VOXEL_WATER_TICK_INTERVAL ticks)
    //    and snapshot/restore determinism
    SimWorld w_a;
    w_a.set_map_dimensions(W, H, 64 * ONE);
    w_a.set_elevation(elev);
    w_a.init_voxel_water();
    w_a.place_voxel_water(6, 6, false);
    w_a.place_voxel_water(6, 6, false);

    InputFrame empty_input{};
    empty_input.kind = InputFrame::Kind::PlayerInput;

    // Tick 0 runs voxel water (0 % 4 == 0)
    w_a.tick(empty_input);
    const uint64_t hash_after_t0 = w_a.get_state_hash();

    // Capture snapshot at tick 1 and verify ticks 1, 2, 3 do NOT advance voxel water
    BisectSnapshot snap = w_a.snapshot();
    const auto vol_at_t1 = w_a.get_voxel_water_vol();
    w_a.tick(empty_input); // tick 1
    assert(w_a.get_voxel_water_vol() == vol_at_t1);
    w_a.tick(empty_input); // tick 2
    assert(w_a.get_voxel_water_vol() == vol_at_t1);
    w_a.tick(empty_input); // tick 3
    assert(w_a.get_voxel_water_vol() == vol_at_t1);

    // Tick 4 advances voxel water again
    w_a.tick(empty_input); // tick 4
    assert(w_a.get_voxel_water_vol() != vol_at_t1);
    const uint64_t hash_after_t4 = w_a.get_state_hash();
    assert(hash_after_t4 != hash_after_t0);

    // Restore snapshot and replay ticks 1..4 -> bit-exact hash
    w_a.restore(snap);
    for (int t = 0; t < 4; ++t) {
        w_a.tick(empty_input);
    }
    assert(w_a.get_state_hash() == hash_after_t4);

    // 5. Verify 3D non-surface voxels (subsurface strata, caves/overhangs, digging, player passability)
    const int32_t hg_wall = w_a.get_voxel_ground_y(4, 6);
    assert(w_a.get_voxel(4, 6, hg_wall) == static_cast<uint8_t>(VoxelBlock::ROCK) ||
           w_a.get_voxel(4, 6, hg_wall) == static_cast<uint8_t>(VoxelBlock::GRASS));
    assert(w_a.get_voxel(4, 6, hg_wall - 2) == static_cast<uint8_t>(VoxelBlock::DIRT));
    assert(w_a.get_voxel(4, 6, hg_wall - 8) == static_cast<uint8_t>(VoxelBlock::ROCK));
    assert(w_a.get_voxel(4, 6, SimWorld::VOXEL_MIN_Z) == static_cast<uint8_t>(VoxelBlock::BEDROCK));
    assert(w_a.get_voxel(4, 6, hg_wall + 1) == static_cast<uint8_t>(VoxelBlock::AIR));

    // Dig a 2-half-voxel tunnel through the wall at (4, 6) at basin floor height
    const int32_t hg_basin = w_a.get_voxel_ground_y(5, 6);
    w_a.set_voxel(4, 6, hg_basin + 1, static_cast<uint8_t>(VoxelBlock::AIR));
    w_a.set_voxel(4, 6, hg_basin + 2, static_cast<uint8_t>(VoxelBlock::AIR));
    assert(w_a.get_voxel(4, 6, hg_basin + 1) == static_cast<uint8_t>(VoxelBlock::AIR));
    assert(!w_a.get_voxel_terrain_dirty_chunks().empty());
    assert(w_a.get_voxel_terrain_dirty_chunks()[0] == 1);

    // Player should be able to pass through the dug tunnel at basin elevation
    const int64_t tunnel_x = 4 * (64LL * ONE) + (32LL * ONE);
    const int64_t tunnel_y = 6 * (64LL * ONE) + (32LL * ONE);
    assert(Player::is_passable(tunnel_x, tunnel_y, 2 * ONE, w_a));

    // Block the tunnel with a placed ROCK voxel -> player blocked
    w_a.set_voxel(4, 6, hg_basin + 1, static_cast<uint8_t>(VoxelBlock::ROCK));
    assert(!Player::is_passable(tunnel_x, tunnel_y, 2 * ONE, w_a));

    // 6. Verify generated map rivers stay in carved channels (no continental flooding)
    {
        SimWorld map_w;
        auto& cfg = map_w.get_tectonic_config_mut();
        cfg.seed = 86943806;
        cfg.num_plates = 16;
        cfg.center_bias = (int64_t)(0.4 * 65536.0);
        cfg.warp_scale = 67 * ONE;
        cfg.fold_belt_base_width = 57 * ONE;
        cfg.collision_uplift_scale = 80 * ONE;
        cfg.rift_graben_scale = 33 * ONE;
        cfg.rift_shoulder_scale = 0;
        cfg.continental_base_elevation = 10 * ONE;
        cfg.detail_noise_scale = 3 * ONE;
        cfg.noise_octaves = 1;
        map_w.set_apply_erosion(true);
        map_w.set_apply_coastal_erosion(true);
        map_w.set_coastal_erosion_iterations(12);
        map_w.set_coastal_erosion_strength(1 * ONE);
        map_w.set_apply_droplet_erosion(true);
        map_w.get_droplet_config_mut().droplet_count = 60000;
        map_w.get_droplet_config_mut().erosion_rate = (int64_t)(0.8 * 65536.0);
        map_w.get_droplet_config_mut().deposition_rate = (int64_t)(0.55 * 65536.0);
        map_w.set_river_min_area(75);
        map_w.set_river_width_multiplier(1 * ONE);
        map_w.set_river_carve_depth(7 * ONE);

        map_w.generate_player_map(86943806, 256, 256, 2 * ONE);

        auto count_wet = [&](size_t& out_land, size_t& out_water_land, size_t& out_water_ocean, size_t& out_src_land) {
            out_land = 0;
            out_water_land = 0;
            out_water_ocean = 0;
            out_src_land = 0;
            const auto& el = map_w.get_elevation();
            const auto& lv = map_w.get_voxel_water_level();
            const auto& sr = map_w.get_voxel_water_source();
            for (size_t i = 0; i < el.size(); ++i) {
                const bool is_land = (el[i] > 0);
                if (is_land) out_land++;
                if (lv[i] > 0) {
                    if (is_land) out_water_land++;
                    else out_water_ocean++;
                }
                if (sr[i] > 0 && is_land) out_src_land++;
            }
        };

        size_t land0 = 0, wland0 = 0, wocean0 = 0, src0 = 0;
        count_wet(land0, wland0, wocean0, src0);

        for (int step = 0; step < 300; ++step) {
            if (!map_w.tick_voxel_water(4096)) break;
        }

        size_t land1 = 0, wland1 = 0, wocean1 = 0, src1 = 0;
        count_wet(land1, wland1, wocean1, src1);

        std::cout << "  River containment (256x256): land=" << land0
                  << " src=" << src0
                  << " wet_land init=" << wland0 << " -> after_300=" << wland1
                  << " wet_ocean init=" << wocean0 << " -> after_300=" << wocean1 << std::endl;

        TEST_REQUIRE(src0 > 0);
        TEST_REQUIRE(src0 <= map_w.get_parametric_rivers().reaches.size());
        TEST_REQUIRE(wland1 == wland0);
        TEST_REQUIRE(wocean1 == wocean0);

        // Verify true steady state (no volume drift or visual churn on further ticks)
        const auto vol_steady0 = map_w.get_voxel_water_vol();
        for (int step = 0; step < 100; ++step) {
            TEST_REQUIRE(!map_w.tick_voxel_water(4096));
        }
        TEST_REQUIRE(map_w.get_voxel_water_vol() == vol_steady0);

        // Verify recovery to steady state after removing a river tile adjacent to a spring
        const auto& el = map_w.get_elevation();
        const auto& sr = map_w.get_voxel_water_source();
        const auto& rv = map_w.get_rivers();
        int32_t target_rx = -1, target_ry = -1;
        for (int32_t y = 1; y < 255 && target_rx < 0; ++y) {
            for (int32_t x = 1; x < 255 && target_rx < 0; ++x) {
                size_t si = static_cast<size_t>(y) * 256 + x;
                if (el[si] <= 0 || sr[si] == 0) continue;
                const int32_t dx[4] = {-1, 1, 0, 0};
                const int32_t dy[4] = {0, 0, -1, 1};
                for (int k = 0; k < 4; ++k) {
                    int32_t nx = x + dx[k], ny = y + dy[k];
                    size_t ni = static_cast<size_t>(ny) * 256 + nx;
                    if (el[ni] > 0 && rv[ni] > 0 && sr[ni] == 0) {
                        target_rx = nx;
                        target_ry = ny;
                        break;
                    }
                }
            }
        }
        TEST_REQUIRE(target_rx >= 0);
        const size_t target_idx = static_cast<size_t>(target_ry) * 256 + target_rx;
        map_w.remove_voxel_water(target_rx, target_ry);
        TEST_REQUIRE(map_w.get_voxel_water_level()[target_idx] == 0);
        for (int step = 0; step < 200; ++step) {
            map_w.tick_voxel_water(4096);
        }
        TEST_REQUIRE(map_w.get_voxel_water_vol()[target_idx] == (ONE * 3) / 4);
        const auto vol_after_refill = map_w.get_voxel_water_vol();
        TEST_REQUIRE(!map_w.tick_voxel_water(4096));
        TEST_REQUIRE(map_w.get_voxel_water_vol() == vol_after_refill);

        // Verify excess flood pulse drains downstream and settles back to steady state
        map_w.place_voxel_water(target_rx, target_ry, false);
        for (int step = 0; step < 2000; ++step) {
            map_w.tick_voxel_water(4096);
        }
        const auto vol_after_pulse = map_w.get_voxel_water_vol();
        TEST_REQUIRE(!map_w.tick_voxel_water(4096));
        TEST_REQUIRE(map_w.get_voxel_water_vol() == vol_after_pulse);
    }

    std::cout << "[PASS] test_voxel_water passed!" << std::endl;
    return 0;
}
