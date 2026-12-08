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

        // Verify mid-channel / deep river cells hold real volumetric depth (> 0.75 half-voxel baseline)
        int32_t max_land_vol = 0;
        {
            const auto& el = map_w.get_elevation();
            const auto& vl = map_w.get_voxel_water_vol();
            for (size_t i = 0; i < el.size(); ++i) {
                if (el[i] > 0 && vl[i] > max_land_vol) {
                    max_land_vol = vl[i];
                }
            }
        }
        TEST_REQUIRE(max_land_vol > (ONE * 3) / 4);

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
                    if (el[ni] > 0 && rv[ni] > 0 && sr[ni] == 0 &&
                        map_w.get_voxel_ground_y(nx, ny) <= map_w.get_voxel_ground_y(x, y)) {
                        target_rx = nx;
                        target_ry = ny;
                        break;
                    }
                }
            }
        }
        TEST_REQUIRE(target_rx >= 0);
        const size_t target_idx = static_cast<size_t>(target_ry) * 256 + target_rx;
        const int32_t expected_rest = map_w.get_voxel_water_rest_vol()[target_idx];
        TEST_REQUIRE(expected_rest >= (ONE * 3) / 4);
        map_w.remove_voxel_water(target_rx, target_ry);
        TEST_REQUIRE(map_w.get_voxel_water_level()[target_idx] == 0);
        for (int step = 0; step < 200; ++step) {
            map_w.tick_voxel_water(4096);
        }
        TEST_REQUIRE(map_w.get_voxel_water_vol()[target_idx] == expected_rest);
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

        // Verify rivers reach the ocean (elevation <= 0 & hg < 0 at coastal termini) and check implicit lakes
        int32_t ocean_mouths = 0;
        const int64_t cs_f = 2 * ONE;
        for (const auto& reach : map_w.get_parametric_rivers().reaches) {
            if (reach.downstream_reach_id == 0 && reach.downstream_lake_id == 0 && !reach.waypoints.empty()) {
                int32_t ex = std::clamp(static_cast<int32_t>(reach.waypoints.back().x / cs_f), 0, 255);
                int32_t ey = std::clamp(static_cast<int32_t>(reach.waypoints.back().y / cs_f), 0, 255);
                if (el[static_cast<size_t>(ey) * 256 + ex] <= 0) {
                    ocean_mouths++;
                }
            }
        }
        std::cout << "  Hydro summary (256x256): reaches=" << map_w.get_parametric_rivers().reaches.size()
                  << " ocean_mouths=" << ocean_mouths
                  << " implicit_lakes=" << map_w.get_parametric_rivers().lakes.size() << std::endl;
        TEST_REQUIRE(ocean_mouths > 0);

        // Verify digging a riverbank canal dynamically diverts water into the dug trench
        int32_t canal_x = -1, canal_y = -1, river_x = -1, river_y = -1;
        for (int32_t y = 2; y < 254 && canal_x < 0; ++y) {
            for (int32_t x = 2; x < 254 && canal_x < 0; ++x) {
                size_t ri = static_cast<size_t>(y) * 256 + x;
                if (el[ri] <= 0 || rv[ri] == 0 || map_w.get_voxel_water_vol()[ri] <= 0) continue;
                const int32_t r_hg_cand = map_w.get_voxel_ground_y(x, y);
                const int32_t dx[4] = {-1, 1, 0, 0};
                const int32_t dy[4] = {0, 0, -1, 1};
                for (int k = 0; k < 4; ++k) {
                    int32_t nx = x + dx[k], ny = y + dy[k];
                    size_t ni = static_cast<size_t>(ny) * 256 + nx;
                    if (el[ni] > 0 && rv[ni] == 0 && map_w.get_lakes()[ni] == 0 && map_w.get_voxel_water_vol()[ni] == 0) {
                        bool enclosed_cut = true;
                        for (int m = 0; m < 4; ++m) {
                            int32_t bx = nx + dx[m], by = ny + dy[m];
                            if (bx == x && by == y) continue;
                            if (map_w.get_voxel_ground_y(bx, by) <= r_hg_cand) {
                                enclosed_cut = false;
                                break;
                            }
                        }
                        if (enclosed_cut) {
                            river_x = x; river_y = y;
                            canal_x = nx; canal_y = ny;
                            break;
                        }
                    }
                }
            }
        }
        TEST_REQUIRE(canal_x >= 0);
        const size_t ri_idx = static_cast<size_t>(river_y) * 256 + river_x;
        const size_t ci_idx = static_cast<size_t>(canal_y) * 256 + canal_x;
        const int32_t r_hg = map_w.get_voxel_ground_y(river_x, river_y);
        const int32_t c_hg = map_w.get_voxel_ground_y(canal_x, canal_y);
        for (int32_t z = c_hg; z >= r_hg; --z) {
            map_w.set_voxel(canal_x, canal_y, z, static_cast<uint8_t>(VoxelBlock::AIR));
        }
        for (int step = 0; step < 30; ++step) {
            map_w.tick_voxel_water(4096);
        }
        TEST_REQUIRE(map_w.get_voxel_water_vol()[ci_idx] > 0);
        (void)ri_idx;

        // Verify damming across a river channel dynamically backs up water upstream
        int32_t dam_x = -1, dam_y = -1;
        size_t up_idx = 0;
        const auto& ft_arr = map_w.get_flow_targets();
        for (int32_t y = 2; y < 254 && dam_x < 0; ++y) {
            for (int32_t x = 2; x < 254 && dam_x < 0; ++x) {
                size_t ui = static_cast<size_t>(y) * 256 + x;
                if (el[ui] <= 0 || rv[ui] != 1 || ui == ri_idx) continue;
                int32_t ft = ft_arr[ui];
                if (ft < 0 || static_cast<size_t>(ft) >= el.size()) continue;
                if (el[ft] <= 0 || rv[ft] == 0 || static_cast<size_t>(ft) == ci_idx) continue;
                const int32_t uhg = map_w.get_voxel_ground_y(x, y);
                bool has_lower_or_eq_dry = false;
                const int32_t dx[4] = {-1, 1, 0, 0};
                const int32_t dy[4] = {0, 0, -1, 1};
                for (int k = 0; k < 4; ++k) {
                    int32_t nx = x + dx[k], ny = y + dy[k];
                    size_t ni = static_cast<size_t>(ny) * 256 + nx;
                    if (rv[ni] == 0 && map_w.get_voxel_ground_y(nx, ny) <= uhg) {
                        has_lower_or_eq_dry = true;
                        break;
                    }
                }
                if (!has_lower_or_eq_dry) {
                    dam_x = ft % 256;
                    dam_y = ft / 256;
                    up_idx = ui;
                }
            }
        }
        TEST_REQUIRE(dam_x >= 0);
        const int32_t ux = static_cast<int32_t>(up_idx % 256);
        const int32_t uy = static_cast<int32_t>(up_idx / 256);
        const int32_t uhg = map_w.get_voxel_ground_y(ux, uy);
        const int32_t up_rest_before = map_w.get_voxel_water_rest_vol()[up_idx];
        auto place_dam_col = [&](int32_t bx, int32_t by) {
            const int32_t bhg = map_w.get_voxel_ground_y(bx, by);
            for (int32_t z = bhg + 1; z <= uhg + 4; ++z) {
                map_w.set_voxel(bx, by, z, static_cast<uint8_t>(VoxelBlock::ROCK));
            }
        };
        place_dam_col(dam_x, dam_y);
        // Also seal any lateral wet neighbors <= uhg so water cannot bypass a 1-block dam
        const int32_t dx4[4] = {-1, 1, 0, 0};
        const int32_t dy4[4] = {0, 0, -1, 1};
        for (int k = 0; k < 4; ++k) {
            int32_t nx = ux + dx4[k], ny = uy + dy4[k];
            size_t ni = static_cast<size_t>(ny) * 256 + nx;
            if ((rv[ni] > 0 || map_w.get_lakes()[ni] > 0) && map_w.get_voxel_ground_y(nx, ny) <= uhg) {
                place_dam_col(nx, ny);
            }
        }
        for (int step = 0; step < 20; ++step) {
            map_w.tick_voxel_water(4096);
        }
        TEST_REQUIRE(map_w.get_voxel_water_vol()[up_idx] > up_rest_before);
    }

    std::cout << "[PASS] test_voxel_water passed!" << std::endl;
    return 0;
}
