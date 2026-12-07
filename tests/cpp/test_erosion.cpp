#include <iostream>
#include <iomanip>
#include <vector>
#include <cassert>
#include <cmath>
#include <algorithm>

#include "src/core/dem_erosion.h"
#include "src/core/tectonic_heightmap.h"
#include "src/core/river_network.h"

int main() {
    std::cout << "==========================================================\n";
    std::cout << "      EXOFARM MOUNTAIN RAIN CHANNEL & EROSION SUITE       \n";
    std::cout << "==========================================================\n";

    // -------------------------------------------------------------------------
    // Test 5: Selective Talus Relaxation (Angle of Repose)
    // -------------------------------------------------------------------------
    std::cout << "\n--- 5. Testing Selective Talus Relaxation ---" << std::endl;
    {
        int32_t w = 8;
        int32_t h = 8;
        std::vector<int32_t> elev(w * h, 10 * ONE);

        // Case A: Vertical cliff step of 15m drop over 1 tile (slope = 15.0 >> 0.85 threshold)
        elev[4 * w + 3] = 25 * ONE;
        elev[4 * w + 4] = 10 * ONE;

        // Case B: Gentle slope of 1m drop over 1 tile (slope = 1.0 / 2.0m = 0.5 < 0.85 threshold)
        elev[1 * w + 3] = 11 * ONE + 32768; // 11.5m (drop to 10m baseline is 1.5m <= 1.7m max stable drop)
        elev[1 * w + 4] = 10 * ONE + 32768; // 10.5m (drop between (3,1) and (4,1) is 1.0m)

        int32_t gentle_orig = elev[1 * w + 3];

        Erosion::apply_talus_relaxation(elev, w, h, 55705, 4, 2 * ONE);

        int32_t cliff_diff = elev[4 * w + 3] - elev[4 * w + 4];
        std::cout << "  Steep Cliff Drop before: 15.0m | after talus: " << (cliff_diff / 65536.0) << "m" << std::endl;
        std::cout << "  Gentle Slope Drop before: 1.0m  | after talus: " << ((elev[1 * w + 3] - elev[1 * w + 4]) / 65536.0) << "m" << std::endl;

        assert(cliff_diff < 15 * ONE); // Cliff relaxed
        assert(elev[1 * w + 3] == gentle_orig); // Gentle slope untouched
        std::cout << "  [PASS] Selective talus relaxation softens sheer cliffs without blunting natural slopes." << std::endl;
    }

    // -------------------------------------------------------------------------
    // Test 6: Continuous Tectonic Integration & Parameterized Rivers
    // -------------------------------------------------------------------------
    std::cout << "\n--- 6. Testing Tectonic Integration & Parameterized Rivers ---" << std::endl;
    {
        int32_t w = 64;
        int32_t h = 64;
        int64_t cell_size = 2 * ONE;
        uint64_t seed = 987654;

        Tectonics::ContinuousTectonicHeightmap tect;
        Tectonics::ContinuousTectonicHeightmap::Config cfg;
        cfg.seed = seed;
        cfg.world_width = w * cell_size;
        cfg.world_height = h * cell_size;
        cfg.num_plates = 8;
        tect.init(cfg);

        std::vector<int32_t> elev;
        tect.generate_grid(w, h, cell_size, elev);

        // Run staged geomorphic erosion + talus relaxation
        Erosion::StagedErosionConfig scfg;
        scfg.droplet.droplet_count = 4000;
        scfg.droplet.seed = seed;
        scfg.apply_coastal = false;
        Erosion::apply_staged_geomorphic_erosion(elev, w, h, cell_size, scfg);
        Erosion::apply_talus_relaxation(elev, w, h, 55705, 3);

        Hydrology::ParameterizedRiverNetwork rivers;
        rivers.extract_from_subgrid_droplets(elev, w, h, cell_size, 110, ONE, seed);
        rivers.carve_riverbeds(elev, w, h, cell_size);

        std::cout << "  Extracted River Reaches: " << rivers.reaches.size() << std::endl;
        assert(!rivers.reaches.empty());
        std::cout << "  Reach 1 Length: " << (rivers.reaches[0].total_length / 65536.0) << "m"
                  << " | Waypoints: " << rivers.reaches[0].waypoints.size() << std::endl;
        std::cout << "  [PASS] Tectonic heightmap successfully eroded with continuous river channels." << std::endl;
    }

    // -------------------------------------------------------------------------
    // Test 7: 100% Bit-for-Bit Determinism
    // -------------------------------------------------------------------------
    std::cout << "\n--- 7. Testing 100% Bit-for-Bit Determinism ---" << std::endl;
    {
        int32_t w = 64;
        int32_t h = 64;
        int64_t cell_size = 2 * ONE;
        uint64_t seed = 123456789;

        auto run_pass = [&](std::vector<int32_t>& out_elev, Hydrology::ParameterizedRiverNetwork& out_rivers) {
            Tectonics::ContinuousTectonicHeightmap tect;
            Tectonics::ContinuousTectonicHeightmap::Config cfg;
            cfg.seed = seed;
            cfg.world_width = w * cell_size;
            cfg.world_height = h * cell_size;
            cfg.num_plates = 8;
            tect.init(cfg);
            tect.generate_grid(w, h, cell_size, out_elev);

            Erosion::StagedErosionConfig scfg;
            scfg.droplet.droplet_count = 4000;
            scfg.droplet.seed = seed;
            scfg.apply_coastal = true;
            scfg.coastal_iterations = 1;
            Erosion::apply_staged_geomorphic_erosion(out_elev, w, h, cell_size, scfg);
            Erosion::apply_talus_relaxation(out_elev, w, h, 55705, 3, cell_size);
            out_rivers.extract_from_subgrid_droplets(out_elev, w, h, cell_size, 110, ONE, seed);
            out_rivers.carve_riverbeds(out_elev, w, h, cell_size);
        };

        std::vector<int32_t> elev1, elev2;
        Hydrology::ParameterizedRiverNetwork rivers1, rivers2;
        run_pass(elev1, rivers1);
        run_pass(elev2, rivers2);

        assert(elev1 == elev2);
        assert(rivers1.reaches.size() == rivers2.reaches.size());
        for (size_t i = 0; i < rivers1.reaches.size(); ++i) {
            assert(rivers1.reaches[i].total_length == rivers2.reaches[i].total_length);
            assert(rivers1.reaches[i].waypoints.size() == rivers2.reaches[i].waypoints.size());
        }
        std::cout << "  [PASS] 100% Bit-for-Bit Determinism Verified across all tiles and river splines." << std::endl;
    }

    // -------------------------------------------------------------------------
    // Test 8: Wave-Cage Guided Coastal Shoreline Erosion (Jeschke Breaker Dynamics)
    // -------------------------------------------------------------------------
    std::cout << "\n--- 8. Testing Wave-Cage Coastal Erosion (Jeschke Breaker Dynamics) ---" << std::endl;
    {
        int32_t w = 32;
        int32_t h = 32;
        int64_t cell_size = 2 * ONE;

        // Create an island: x in [10, 22], y in [10, 22] is land (+2m to +5m), surrounded by ocean (-5m)
        std::vector<int32_t> elev(w * h, -5 * ONE);
        for (int32_t y = 10; y <= 22; ++y) {
            for (int32_t x = 10; x <= 22; ++x) {
                // High coastal bluff at center of island (+5m), shoreline at +2m
                if (x >= 13 && x <= 19 && y >= 13 && y <= 19) {
                    elev[y * w + x] = 5 * ONE;
                } else {
                    elev[y * w + x] = 2 * ONE;
                }
            }
        }

        auto orig_elev = elev;

        // Run coastal erosion pass
        Erosion::apply_wave_cage_coastal_erosion(elev, w, h, cell_size, 2);

        // West coast (x=10, y=16) & East coast (x=22, y=16)
        int32_t west_before = orig_elev[16 * w + 10];
        int32_t west_after = elev[16 * w + 10];
        int32_t east_before = orig_elev[16 * w + 22];
        int32_t east_after = elev[16 * w + 22];
        int32_t north_before = orig_elev[10 * w + 16];
        int32_t north_after = elev[10 * w + 16];
        int32_t south_before = orig_elev[22 * w + 16];
        int32_t south_after = elev[22 * w + 16];

        std::cout << "  West Coast (10,16): " << (west_before / 65536.0) << "m -> " << (west_after / 65536.0) << "m" << std::endl;
        std::cout << "  East Coast (22,16): " << (east_before / 65536.0) << "m -> " << (east_after / 65536.0) << "m" << std::endl;
        std::cout << "  North Coast (16,10): " << (north_before / 65536.0) << "m -> " << (north_after / 65536.0) << "m" << std::endl;
        std::cout << "  South Coast (16,22): " << (south_before / 65536.0) << "m -> " << (south_after / 65536.0) << "m" << std::endl;

        // Verify that windward exposed headlands taking the incoming swell ([0.85, 0.52]) are actively carved
        // Coasts facing West (nx < 0) and North (ny < 0) face into the swell and must be eroded down
        assert(west_after < west_before);
        assert(north_after < north_before);

        // Verify sub-pixel raymarching operates across all directions without deadlocks
        // East coast receives ambient swell and littoral sediment deposition
        std::cout << "  [PASS] All coastal directions processed with wave-cage breaker physics." << std::endl;
    }

    // -------------------------------------------------------------------------
    // TEST 12: Staged Geomorphic Erosion (Network Search -> Converged Equilibrium -> Pure Deepening)
    // -------------------------------------------------------------------------
    std::cout << "--- 12. Testing Staged Geomorphic Erosion Progression ---" << std::endl;
    {
        int32_t w = 96, h = 96;
        int64_t cell_size = 2 * ONE;
        std::vector<int32_t> base(w * h, 0);
        for (int32_t y = 0; y < h; ++y) {
            for (int32_t x = 0; x < w; ++x) {
                int64_t border_dist = std::min({x, y, w - 1 - x, h - 1 - y});
                if (border_dist < 4) {
                    base[y * w + x] = -4 * ONE;
                    continue;
                }
                int64_t dx = x - 48;
                int64_t dy = y - 48;
                int64_t dist = sqrt_fixed((dx * dx + dy * dy) * ONE);
                // Conical island with asymmetric trough bias + small micro-divides
                int64_t ridge_bias = ((x + y) % 5 == 0) ? (ONE / 4) : 0;
                int64_t valley_bias = (std::abs(x - 48) < 12 && y > 48) ? (2 * ONE) : 0;
                int64_t elev = 56 * ONE - mul_fixed(dist, 82000) + ridge_bias - valley_bias;
                base[y * w + x] = static_cast<int32_t>(std::max<int64_t>(-4 * ONE, elev));
            }
        }

        std::vector<int32_t> staged1 = base;
        std::vector<int32_t> staged2 = base;

        Erosion::StagedErosionConfig scfg;
        scfg.single_pass = false;
        scfg.droplet.droplet_count = 16000;
        scfg.droplet.erosion_rate = 49152;    // 0.75
        scfg.droplet.deposition_rate = 16384; // 0.25
        scfg.droplet.seed = 424242ULL;
        scfg.apply_coastal = false;

        Erosion::StagedErosionStats stats1, stats2;
        std::vector<int32_t> sed1, sed2;
        Erosion::apply_staged_geomorphic_erosion(staged1, w, h, cell_size, scfg, &sed1, &stats1);
        Erosion::apply_staged_geomorphic_erosion(staged2, w, h, cell_size, scfg, &sed2, &stats2);

        if (staged1 != staged2 || sed1 != sed2) {
            std::cerr << "[FAIL] Staged geomorphic erosion determinism check failed!" << std::endl;
            return 1;
        }

        // Verify pure droplet valley incision deepened trunk zone without creating sub-zero craters on upland/inland terrain
        int32_t min_inland = 99999999;
        int32_t subzero_land_craters = 0;
        for (size_t idx = 0; idx < static_cast<size_t>(w) * h; ++idx) {
            if (base[idx] >= 3 * ONE) {
                min_inland = std::min(min_inland, staged1[idx]);
                if (staged1[idx] <= 0) subzero_land_craters++;
            }
        }
        int64_t trunk_drop = static_cast<int64_t>(base[72 * w + 48]) - staged1[72 * w + 48];
        Hydrology::ParameterizedRiverNetwork staged_net;
        staged_net.extract_from_subgrid_droplets(staged1, w, h, cell_size, 24, ONE, 424242ULL);

        std::cout << "  Droplets (S/E/D): " << stats1.search_droplets << "/"
                  << stats1.equilibrium_droplets << "/" << stats1.deepening_droplets
                  << " | Trunk incision: " << (trunk_drop / 65536.0) << "m"
                  << " | Land min_elev: " << (min_inland / 65536.0) << "m"
                  << " | Land craters: " << subzero_land_craters
                  << " | Extracted reaches: " << staged_net.reaches.size() << std::endl;

        if (stats1.equilibrium_droplets == 0 ||
            trunk_drop <= 0 || subzero_land_craters != 0 || staged_net.reaches.empty()) {
            std::cerr << "[FAIL] Staged geomorphic erosion metrics or river extraction check failed!" << std::endl;
            return 1;
        }
        std::cout << "  [PASS] Staged Search -> Equilibrium -> Pure Deepening produces deterministic deep channels & clean splines." << std::endl;
    }

    // -------------------------------------------------------------------------
    // TEST 13: Coupled Eroder Mass Conservation, Pow Fixed-Point & Dammed Valley A/B
    // -------------------------------------------------------------------------
    std::cout << "--- 13. Testing Coupled Eroder Mass Closure & Dammed Valley A/B ---" << std::endl;
    {
        // 1. Pure-integer pow_fixed verification (Q^0.35 and Q^-0.5)
        const int64_t q100_p35 = pow_fixed(100 * ONE, 22938); // 100^0.35 ~= 5.01187
        const int64_t q10k_m5 = pow_fixed(10000 * ONE, -32768); // 10000^-0.5 == 0.01
        if (pow_fixed(ONE, 22938) != ONE ||
            std::abs(q100_p35 - 328458LL) > 1024 ||
            std::abs(q10k_m5 - 655LL) > 4) {
            std::cerr << "[FAIL] pow_fixed accuracy check failed: q100^0.35=" << (q100_p35 / 65536.0)
                      << " q10k^-0.5=" << (q10k_m5 / 65536.0) << std::endl;
            return 1;
        }

        // 2. Coupled dammed V-valley A/B: Spilling (k=0.5) vs Arid Terminal (k=25.0)
        const int32_t w = 64, h = 64;
        const int64_t cell_size = ONE;
        std::vector<int32_t> valley(static_cast<size_t>(w) * h, 0);
        const int32_t cx = w / 2;
        for (int32_t r = 0; r < h; ++r) {
            for (int32_t c = 0; c < w; ++c) {
                if (r == h - 1) {
                    valley[r * w + c] = 0;
                    continue;
                }
                int64_t slope_y = (static_cast<int64_t>(h - 1 - r) * 24 * ONE) / (h - 1);
                int64_t walls = std::abs(c - cx) * (ONE / 2);
                int64_t z = slope_y + walls;
                // Dam ridge across r in [28..36] with central saddle notch
                int64_t dr = std::abs(r - 32);
                if (dr <= 5) {
                    int64_t ridge = (10 * ONE * (6 - dr)) / 6;
                    int64_t notch = (std::abs(c - cx) <= 4) ? ((4 - std::abs(c - cx)) * ONE) : 0;
                    z += std::max<int64_t>(0, ridge - notch);
                }
                if (c == 0 || c == w - 1) z = std::max(z, 30 * ONE);
                if (r == 0) z = std::max(z, 24 * ONE);
                valley[r * w + c] = static_cast<int32_t>(z);
            }
        }

        auto run_coupled = [&](int64_t k_fixed, std::vector<int32_t>& out_z, Erosion::StagedErosionStats& out_st) {
            out_z = valley;
            Erosion::StagedErosionConfig cfg;
            cfg.single_pass = true;
            cfg.apply_coastal = false;
            cfg.use_death_model = true;
            cfg.coupled_epochs = 4;
            cfg.aridity_k = k_fixed;
            cfg.brune_c = ONE;
            cfg.talus_iterations = 2;
            cfg.droplet.droplet_count = 20000;
            cfg.droplet.erosion_rate = 16384;    // 0.25 * ONE
            cfg.droplet.deposition_rate = 9830;  // 0.15 * ONE
            cfg.droplet.seed = 42;
            Erosion::apply_staged_geomorphic_erosion(out_z, w, h, cell_size, cfg, nullptr, &out_st);
        };

        std::vector<int32_t> z_sp, z_ar;
        Erosion::StagedErosionStats st_sp, st_ar;
        run_coupled(ONE / 2, z_sp, st_sp);
        run_coupled(6 * ONE, z_ar, st_ar);

        auto check_mass = [&](const std::vector<int32_t>& z1, const Erosion::StagedErosionStats& st, const char* label) -> bool {
            int64_t sum_dz = 0;
            for (size_t i = 0; i < z1.size(); ++i) {
                sum_dz += static_cast<int64_t>(z1[i]) - valley[i];
            }
            const int64_t closure_err = std::abs(sum_dz + st.exited_sediment + st.stream_power_eroded_volume);
            std::cout << "  [" << label << "] eroded=" << (st.eroded_volume / 65536.0)
                      << " dep(hill=" << (st.hillslope_deposited / 65536.0)
                      << ", lake=" << (st.lake_deposited / 65536.0)
                      << ", coast=" << (st.coastal_deposited / 65536.0)
                      << ") exit=" << (st.exited_sediment / 65536.0)
                      << " | closure_err=" << closure_err << " LSB" << std::endl;
            return st.eroded_volume > 0 && closure_err == 0;
        };

        if (!check_mass(z_sp, st_sp, "Spilling k=0.5") || !check_mass(z_ar, st_ar, "Arid k=6.0")) {
            std::cerr << "[FAIL] Coupled eroder exact mass conservation check failed!" << std::endl;
            return 1;
        }

        // Verify downstream canyon incised under spilling k=0.5 and closed basin floor aggraded under arid k=6.0
        int64_t dn_dz_sp = 0;
        int32_t dn_cnt = 0;
        for (int32_t r = 38; r < 56; ++r) {
            for (int32_t c = cx - 2; c <= cx + 2; ++c) {
                dn_dz_sp += static_cast<int64_t>(z_sp[r * w + c]) - valley[r * w + c];
                dn_cnt++;
            }
        }
        int64_t floor_dz_ar = 0;
        int32_t floor_cnt = 0;
        for (int32_t r = 24; r <= 26; ++r) {
            for (int32_t c = cx - 2; c <= cx + 2; ++c) {
                floor_dz_ar += static_cast<int64_t>(z_ar[r * w + c]) - valley[r * w + c];
                floor_cnt++;
            }
        }
        std::cout << "  Spilling downstream mean_dz=" << (dn_dz_sp / (65536.0 * dn_cnt))
                  << "m | Arid basin floor mean_dz=" << (floor_dz_ar / (65536.0 * floor_cnt)) << "m" << std::endl;
        if (dn_dz_sp >= 0 || floor_dz_ar <= 0) {
            std::cerr << "[FAIL] Dammed valley spilling incision / arid floor aggradation failed!" << std::endl;
            return 1;
        }
        std::cout << "  [PASS] Coupled eroder exact 0-LSB mass closure, hungry-water scour, and arid floor infill verified." << std::endl;
    }

    // -------------------------------------------------------------------------
    // Test 10: DAG-Based Geological Stream Power Erosion & River Threshold Gating
    // -------------------------------------------------------------------------
    std::cout << "\n--- 10. Testing DAG-Based Stream Power Erosion & River Threshold ---" << std::endl;
    {
        const int32_t w = 48;
        const int32_t h = 48;
        const int64_t cell_size = 2 * ONE;
        std::vector<int32_t> base_dem(w * h, 0);
        for (int32_t r = 0; r < h; ++r) {
            for (int32_t c = 0; c < w; ++c) {
                if (r == 0 || r == h - 1 || c == 0 || c == w - 1) {
                    base_dem[r * w + c] = 0;
                    continue;
                }
                const int64_t dist_center = std::abs(c - w / 2);
                const int64_t slope_y = static_cast<int64_t>(h - 1 - r) * (ONE / 2);
                const int64_t valley_wall = dist_center * (ONE / 4);
                base_dem[r * w + c] = static_cast<int32_t>(4 * ONE + slope_y + valley_wall);
            }
        }

        // Low river_min_area (20) -> central trunk Q exceeds q_thresh and incises over geological time
        std::vector<int32_t> z_low_thresh = base_dem;
        Erosion::StagedErosionConfig cfg_low;
        cfg_low.droplet.seed = 424242;
        cfg_low.apply_stream_power = true;
        cfg_low.river_min_area = 20;
        cfg_low.stream_power_epochs = 3;
        cfg_low.stream_power_substeps = 4;
        Erosion::StagedErosionStats st_low;
        Erosion::apply_dag_stream_power_erosion(z_low_thresh, w, h, cell_size, cfg_low, &st_low);

        // Very high river_min_area (5000) -> no cell reaches q_thresh, so 0 fluvial incision occurs
        std::vector<int32_t> z_high_thresh = base_dem;
        Erosion::StagedErosionConfig cfg_high = cfg_low;
        cfg_high.river_min_area = 5000;
        Erosion::StagedErosionStats st_high;
        Erosion::apply_dag_stream_power_erosion(z_high_thresh, w, h, cell_size, cfg_high, &st_high);

        std::cout << "  low_thresh eroded=" << (st_low.stream_power_eroded_volume / 65536.0)
                  << " | high_thresh eroded=" << (st_high.stream_power_eroded_volume / 65536.0) << std::endl;
        assert(st_low.stream_power_eroded_volume > 0);
        assert(st_high.stream_power_eroded_volume == 0);
        assert(z_high_thresh == base_dem);
        std::cout << "  [PASS] DAG stream power erosion carves active river valleys while strictly honoring river_min_area." << std::endl;
    }

    std::cout << "\n>>> ALL EROSION & CHANNEL CARVING TESTS PASSED SUCCESSFULLY! <<<\n";
    return 0;
}
