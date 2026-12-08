#include "world.h"
#include "item.h"
#include "player.h"
#include <cstring>
#include <algorithm>
#include <iostream>

void SimWorld::generate_player_map(uint64_t seed, int64_t width, int64_t height, int64_t cell_size_fixed) {
    set_map_dimensions((int32_t)width, (int32_t)height, cell_size_fixed);

    int32_t w = static_cast<int32_t>(width);
    int32_t h = static_cast<int32_t>(height);
    size_t total_cells = static_cast<size_t>(w) * h;

    std::vector<Tectonics::TectonicSample> tectonic_samples;

    {
        Tectonics::ContinuousTectonicHeightmap::Config cfg = _tectonic_config;
        cfg.seed = seed;
        cfg.world_width = width * cell_size_fixed;
        cfg.world_height = height * cell_size_fixed;
        if (cfg.num_plates <= 0) cfg.num_plates = 14;
        _tectonic_heightmap.init(cfg);
        if (!_orogeny_hook || !_orogeny_hook(_tectonic_heightmap, w, h, cell_size_fixed, _elevation, &tectonic_samples)) {
            _tectonic_heightmap.generate_grid(w, h, cell_size_fixed, _elevation, nullptr, &tectonic_samples);
        }

        if (_apply_erosion) {
            // Run staged 3-regime genuine droplet erosion: Network Search -> Converged Equilibrium -> Pure Deepening
            Erosion::StagedErosionConfig staged_cfg;
            staged_cfg.droplet = _droplet_config;
            staged_cfg.apply_droplets = _apply_droplet_erosion;
            staged_cfg.apply_coastal = _apply_coastal_erosion;
            staged_cfg.coastal_iterations = _coastal_erosion_iterations;
            staged_cfg.coastal_strength = _coastal_erosion_strength;
            staged_cfg.talus_threshold = 55705;
            staged_cfg.talus_iterations = 3;
            staged_cfg.aridity_k = _aridity_k;
            staged_cfg.river_min_area = _river_min_area;
            staged_cfg.apply_stream_power = true;
            staged_cfg.stream_power_epochs = 5;
            staged_cfg.stream_power_K = 2949LL; // ~0.045 * ONE for stronger valley incision without post-carve trenches
            if (_erosion_hook) {
                Erosion::apply_dag_stream_power_erosion(_elevation, w, h, cell_size_fixed, staged_cfg);
                if (!_erosion_hook(_elevation, w, h, cell_size_fixed, staged_cfg, &_water_sediment)) {
                    Erosion::StagedErosionConfig fallback_cfg = staged_cfg;
                    fallback_cfg.apply_stream_power = false;
                    Erosion::apply_staged_geomorphic_erosion(
                        _elevation, w, h, cell_size_fixed, fallback_cfg, &_water_sediment
                    );
                }
            } else {
                Erosion::apply_staged_geomorphic_erosion(
                    _elevation, w, h, cell_size_fixed, staged_cfg, &_water_sediment
                );
            }

            // Final Stage: Death-Informed Aridity Equilibrium & Direct S=4 Vector DAG Extraction
            _parametric_rivers.extract_from_subgrid_droplets(
                _elevation, w, h, cell_size_fixed,
                _river_min_area, _river_width_multiplier, seed, _aridity_k
            );
            _parametric_rivers.burn_lakes_to_grid(_lakes, w, h);
            _parametric_rivers.burn_to_grid(_rivers, _flow_targets, w, h, cell_size_fixed);
            _hydraulic_graph.build_from_parametric_network(_parametric_rivers, w, h, cell_size_fixed);
            _parametric_rivers.populate_water_fields(
                _elevation, w, h, cell_size_fixed,
                _water_depth, _water_flux, _water_flow_x, _water_flow_y,
                4 * ONE, &_water_surface, &_water_sdf
            );

            // Re-sync tectonic samples elevation with carved elevation
            for (size_t i = 0; i < total_cells; ++i) {
                tectonic_samples[i].elevation_final = _elevation[i];
            }
        } else if (_apply_coastal_erosion && _coastal_erosion_iterations > 0) {
            Erosion::apply_wave_cage_coastal_erosion(_elevation, w, h, cell_size_fixed, _coastal_erosion_iterations, _coastal_erosion_strength);
            for (size_t i = 0; i < total_cells; ++i) {
                tectonic_samples[i].elevation_final = _elevation[i];
            }
        }
    }

    int32_t best_spawn_x = w / 2;
    int32_t best_spawn_y = h / 2;
    int64_t min_spawn_dist_to_ideal = 0x7FFFFFFFFFFFFFFF;

    // Gradient sampling offset for orographic moisture (one cell offset)
    const int64_t GRAD_STEP = cell_size_fixed;

    for (int32_t y = 0; y < h; ++y) {
        int64_t py = static_cast<int64_t>(y) * cell_size_fixed;
        for (int32_t x = 0; x < w; ++x) {
            int64_t px = static_cast<int64_t>(x) * cell_size_fixed;
            size_t idx = static_cast<size_t>(y) * w + x;

            // --- Read elevation ---
            int64_t el = _elevation[idx];

            // --- Tectonic metadata from cached sample (no second sample() call) ---
            const Tectonics::TectonicSample& sample = tectonic_samples[idx];

            // --- Climate Noise ---
            // Large continental scale (low frequency: ~2.0 periods across map)
            int64_t moisture_base = SimMath::fbm2d(mul_fixed(px, 160), mul_fixed(py, 160), seed + 555, 3);
            int64_t temp = SimMath::fbm2d(mul_fixed(px, 140), mul_fixed(py, 140), seed + 777, 3);

            // --- Orographic Moisture Effect ---
            // Sample elevation one step in the prevailing wind direction (west→east, i.e. +x)
            // to find local rain-shadow vs. windward slope
            int64_t el_windward = (x > 0) ? _elevation[static_cast<size_t>(y) * w + (x - 1)] : _tectonic_heightmap.sample(px - GRAD_STEP, py).elevation_final;
            int64_t slope_rise = el - el_windward; // positive = ascending slope = windward = more rain
            int64_t orographic_boost = std::clamp(slope_rise * 3, -16000LL, 16000LL);
            int64_t moisture = moisture_base + orographic_boost;

            // --- Simplified Macro Biome Classification ---
            // 0 = OCEAN (H <= 0)
            // 3 = GRASSLAND (Temperate open plains, balanced climate)
            // 4 = FOREST (Humid, woodland & rich loam)
            // Note: Mountains & coastlines are physical geomorphology, not climate biomes!
            uint8_t b = 0;  // OCEAN default
            uint8_t st = static_cast<uint8_t>(Generation::SurfaceType::WATER_DEEP);

            if (el <= 0) {
                b = 0;  // OCEAN
                st = static_cast<uint8_t>(Generation::SurfaceType::WATER_DEEP);
                _water_table[idx] = 100 * ONE;
            } else {
                if (moisture > 6000) {
                    // High moisture / windward slopes
                    b = 4;  // FOREST
                } else {
                    // Moderate balanced climate / open plains (grassland)
                    b = 3;  // GRASSLAND / SAVANNA
                }

                // Land surface & natural water table initialization
                if (!_rivers.empty() && _rivers[idx] >= 2) {
                    st = static_cast<uint8_t>(Generation::SurfaceType::WATER_DEEP);
                    _water_table[idx] = 100 * ONE;
                } else if (!_rivers.empty() && _rivers[idx] == 1) {
                    st = static_cast<uint8_t>(Generation::SurfaceType::WATER_SHALLOW);
                    _water_table[idx] = 95 * ONE;
                } else if (!_water_depth.empty() && _water_depth[idx] > (ONE / 4)) {
                    st = static_cast<uint8_t>(Generation::SurfaceType::WATER_SHALLOW);
                    _water_table[idx] = 90 * ONE;
                } else {
                    st = static_cast<uint8_t>(Generation::SurfaceType::DRY_SOIL);
                    int64_t base_wt = (b == 4) ? (45LL * ONE) : (35LL * ONE);
                    int64_t moist_delta = (moisture * 10) / 100; // subtle variation
                    _water_table[idx] = static_cast<int32_t>(std::clamp(base_wt + moist_delta, 18LL * ONE, 65LL * ONE));
                    if (el <= 25 * ONE) {
                        uint32_t aq_hash = SimMath::hash2d(x, y, seed + 4242);
                        if ((aq_hash & 0x7) == 0) {
                            _aquifers[idx] = 1;
                        }
                    }
                }

                // Spawn scoring: prefer dry grassland/forest at moderate elevation (~8..20m) near center
                if ((b == 3 || b == 4) && st == static_cast<uint8_t>(Generation::SurfaceType::DRY_SOIL)) {
                    int64_t dist_to_center = abs_fixed(x - w / 2) + abs_fixed(y - h / 2);
                    int64_t score = dist_to_center + abs_fixed(el - (12LL * ONE)) / 4;
                    if (score < min_spawn_dist_to_ideal) {
                        min_spawn_dist_to_ideal = score;
                        best_spawn_x = x;
                        best_spawn_y = y;
                    }
                }
            }

            _biome[idx] = b;
            _surface_type[idx] = st;

            // --- Soil Nutrients (biome-differentiated profiles) ---
            if (b != 0 && b != 8) {
                // Base compactness from slope: steeper = more compact, harder to till
                int64_t slope_mag = abs_fixed(slope_rise);
                int64_t compactness_base = 30LL * ONE + std::clamp(slope_mag * 2, 0LL, 30LL * ONE);

                switch (b) {
                    case 1: // TUNDRA — cold, low N, high compactness (permafrost)
                        _soil_nitrogen[idx]     = static_cast<int32_t>(std::clamp(40LL * ONE + moisture_base, 15LL * ONE, 80LL * ONE));
                        _soil_phosphorus[idx]   = static_cast<int32_t>(50LL * ONE);
                        _soil_potassium[idx]    = static_cast<int32_t>(45LL * ONE);
                        _soil_calcium[idx]      = static_cast<int32_t>(55LL * ONE);
                        _soil_magnesium[idx]    = static_cast<int32_t>(30LL * ONE);
                        _soil_sulfur[idx]       = static_cast<int32_t>(20LL * ONE);
                        _soil_compactness[idx]  = static_cast<int32_t>(std::clamp(compactness_base + 20LL * ONE, 40LL * ONE, 90LL * ONE));
                        break;
                    case 2: // DESERT — low everything, high compaction, some potassium from mineral weathering
                        _soil_nitrogen[idx]     = static_cast<int32_t>(20LL * ONE);
                        _soil_phosphorus[idx]   = static_cast<int32_t>(30LL * ONE);
                        _soil_potassium[idx]    = static_cast<int32_t>(std::clamp(70LL * ONE + el / 2, 40LL * ONE, 120LL * ONE));
                        _soil_calcium[idx]      = static_cast<int32_t>(80LL * ONE); // calcareous desert soils
                        _soil_magnesium[idx]    = static_cast<int32_t>(35LL * ONE);
                        _soil_sulfur[idx]       = static_cast<int32_t>(15LL * ONE);
                        _soil_compactness[idx]  = static_cast<int32_t>(std::clamp(compactness_base + 15LL * ONE, 50LL * ONE, 95LL * ONE));
                        break;
                    case 3: // GRASSLAND — good N, moderate P, lower compaction
                        _soil_nitrogen[idx]     = static_cast<int32_t>(std::clamp(110LL * ONE + moisture * 2, 60LL * ONE, 200LL * ONE));
                        _soil_phosphorus[idx]   = static_cast<int32_t>(std::clamp(90LL * ONE + temp, 40LL * ONE, 160LL * ONE));
                        _soil_potassium[idx]    = static_cast<int32_t>(std::clamp(100LL * ONE + el / 3, 50LL * ONE, 180LL * ONE));
                        _soil_calcium[idx]      = static_cast<int32_t>(70LL * ONE);
                        _soil_magnesium[idx]    = static_cast<int32_t>(50LL * ONE);
                        _soil_sulfur[idx]       = static_cast<int32_t>(35LL * ONE);
                        _soil_compactness[idx]  = static_cast<int32_t>(std::clamp(compactness_base, 25LL * ONE, 60LL * ONE));
                        break;
                    case 4: // FOREST — rich N from litter, good P, moderate everything
                        _soil_nitrogen[idx]     = static_cast<int32_t>(std::clamp(140LL * ONE + moisture * 2, 80LL * ONE, 240LL * ONE));
                        _soil_phosphorus[idx]   = static_cast<int32_t>(std::clamp(100LL * ONE + temp, 50LL * ONE, 200LL * ONE));
                        _soil_potassium[idx]    = static_cast<int32_t>(std::clamp(110LL * ONE + el / 2, 60LL * ONE, 200LL * ONE));
                        _soil_calcium[idx]      = static_cast<int32_t>(65LL * ONE);
                        _soil_magnesium[idx]    = static_cast<int32_t>(55LL * ONE);
                        _soil_sulfur[idx]       = static_cast<int32_t>(40LL * ONE);
                        _soil_compactness[idx]  = static_cast<int32_t>(std::clamp(compactness_base, 20LL * ONE, 55LL * ONE));
                        break;
                    case 5: // TROPICAL RAINFOREST — very high N/P but leached, low compaction
                        _soil_nitrogen[idx]     = static_cast<int32_t>(std::clamp(160LL * ONE + moisture, 100LL * ONE, 250LL * ONE));
                        _soil_phosphorus[idx]   = static_cast<int32_t>(std::clamp(60LL * ONE + temp, 30LL * ONE, 130LL * ONE)); // leached
                        _soil_potassium[idx]    = static_cast<int32_t>(70LL * ONE);
                        _soil_calcium[idx]      = static_cast<int32_t>(45LL * ONE);
                        _soil_magnesium[idx]    = static_cast<int32_t>(40LL * ONE);
                        _soil_sulfur[idx]       = static_cast<int32_t>(30LL * ONE);
                        _soil_compactness[idx]  = static_cast<int32_t>(std::clamp(compactness_base - 5LL * ONE, 15LL * ONE, 45LL * ONE));
                        break;
                    case 6: // SWAMP / WETLAND — waterlogged, anaerobic, high N, very low compaction
                        _soil_nitrogen[idx]     = static_cast<int32_t>(std::clamp(130LL * ONE + moisture, 80LL * ONE, 220LL * ONE));
                        _soil_phosphorus[idx]   = static_cast<int32_t>(75LL * ONE);
                        _soil_potassium[idx]    = static_cast<int32_t>(60LL * ONE);
                        _soil_calcium[idx]      = static_cast<int32_t>(50LL * ONE);
                        _soil_magnesium[idx]    = static_cast<int32_t>(45LL * ONE);
                        _soil_sulfur[idx]       = static_cast<int32_t>(50LL * ONE); // anaerobic sulfur
                        _soil_compactness[idx]  = static_cast<int32_t>(std::clamp(compactness_base - 15LL * ONE, 10LL * ONE, 35LL * ONE));
                        break;
                    case 7: // MOUNTAIN — rocky, thin soil, high compaction, low nutrients
                        _soil_nitrogen[idx]     = static_cast<int32_t>(std::clamp(30LL * ONE + moisture_base, 10LL * ONE, 70LL * ONE));
                        _soil_phosphorus[idx]   = static_cast<int32_t>(40LL * ONE);
                        _soil_potassium[idx]    = static_cast<int32_t>(std::clamp(50LL * ONE + el / 4, 25LL * ONE, 100LL * ONE));
                        _soil_calcium[idx]      = static_cast<int32_t>(90LL * ONE); // limestone/carbonate rich
                        _soil_magnesium[idx]    = static_cast<int32_t>(60LL * ONE); // ultramafic uplift
                        _soil_sulfur[idx]       = static_cast<int32_t>(25LL * ONE);
                        _soil_compactness[idx]  = static_cast<int32_t>(std::clamp(compactness_base + 25LL * ONE, 60LL * ONE, 100LL * ONE));
                        break;
                    default:
                        _soil_nitrogen[idx]     = static_cast<int32_t>(60LL * ONE);
                        _soil_phosphorus[idx]   = static_cast<int32_t>(50LL * ONE);
                        _soil_potassium[idx]    = static_cast<int32_t>(55LL * ONE);
                        _soil_calcium[idx]      = static_cast<int32_t>(60LL * ONE);
                        _soil_magnesium[idx]    = static_cast<int32_t>(40LL * ONE);
                        _soil_sulfur[idx]       = static_cast<int32_t>(30LL * ONE);
                        _soil_compactness[idx]  = static_cast<int32_t>(compactness_base);
                        break;
                }
            }

            // --- Mineral Type Generation ---
            // Based on tectonic context: boundary type, plate type, elevation
            // Mineral codes: 0=none, 1=silica/quartz, 2=iron_ore, 3=copper, 4=limestone, 5=coal, 6=sulfur/volcanic, 7=granite/metamorphic
            uint8_t mineral = 0;
            if (b != 0) { // Only assign minerals on land
                Tectonics::BoundaryType btype = sample.boundary_type;
                bool is_continental = (sample.primary_type == Tectonics::PlateType::CONTINENTAL);

                // Use a hash-based noise for sparse placement (not every tile has minerals)
                uint32_t mineral_hash = SimMath::hash2d((int32_t)x, (int32_t)y, seed + 999);
                bool has_mineral = (mineral_hash & 0xF) < 3; // ~18% of land tiles have minerals

                if (has_mineral) {
                    if (b == 7) {
                        // Mountains: metamorphic and igneous rocks dominate
                        uint32_t mtype = mineral_hash & 0xFF;
                        if (mtype < 50)       mineral = 7; // granite/metamorphic
                        else if (mtype < 110) mineral = 2; // iron ore (magmatic)
                        else if (mtype < 160) mineral = 3; // copper (hydrothermal)
                        else                  mineral = 1; // quartz/silica
                    } else if (btype == Tectonics::BoundaryType::CONVERGENT_SUBDUCTION ||
                               btype == Tectonics::BoundaryType::CONVERGENT_ISLAND_ARC) {
                        // Volcanic arcs: sulfur, copper, iron
                        uint32_t mtype = mineral_hash & 0xFF;
                        if (mtype < 80)       mineral = 6; // sulfur/volcanic
                        else if (mtype < 160) mineral = 3; // copper porphyry deposits
                        else                  mineral = 2; // iron
                    } else if (btype == Tectonics::BoundaryType::CONVERGENT_CONTINENTAL_COLLISION) {
                        // Collision zones: metamorphic minerals
                        mineral = ((mineral_hash & 0x3) < 2) ? 7 : 2;
                    } else if (btype == Tectonics::BoundaryType::DIVERGENT_CONTINENTAL_RIFT) {
                        // Rift valleys: evaporites, potassic minerals
                        mineral = 4; // limestone/evaporite
                    } else if (is_continental) {
                        // Stable continental interior: sedimentary minerals
                        uint32_t mtype = mineral_hash & 0xFF;
                        if (moisture > 10000 && el < (20LL * ONE)) {
                            mineral = 5; // coal (swampy carboniferous deposits)
                        } else if (mtype < 80) {
                            mineral = 4; // limestone
                        } else if (mtype < 140) {
                            mineral = 1; // silica/quartz
                        } else {
                            mineral = 2; // iron
                        }
                    }
                }
            }
            _mineral_type[idx] = mineral;
        }
    }

    if (!_parametric_rivers.reaches.empty()) {
        // Boost alluvial floodplain soil nutrients along continuous parametric river channels
        for (const auto& r : _parametric_rivers.reaches) {
            for (const auto& pt : r.waypoints) {
                int32_t gx = static_cast<int32_t>(pt.x / cell_size_fixed);
                int32_t gy = static_cast<int32_t>(pt.y / cell_size_fixed);
                for (int32_t dy = -2; dy <= 2; ++dy) {
                    for (int32_t dx = -2; dx <= 2; ++dx) {
                        int32_t nx = gx + dx;
                        int32_t ny = gy + dy;
                        if (nx >= 0 && nx < w && ny >= 0 && ny < h) {
                            size_t idx = static_cast<size_t>(ny) * w + nx;
                            if (_elevation[idx] > 0 && _elevation[idx] <= 16 * ONE) {
                                _soil_nitrogen[idx] = static_cast<int32_t>(std::clamp(static_cast<int64_t>(_soil_nitrogen[idx]) + 40LL * ONE, 60LL * ONE, 240LL * ONE));
                                _soil_phosphorus[idx] = static_cast<int32_t>(std::clamp(static_cast<int64_t>(_soil_phosphorus[idx]) + 30LL * ONE, 40LL * ONE, 180LL * ONE));
                                _soil_compactness[idx] = static_cast<int32_t>(std::clamp(static_cast<int64_t>(_soil_compactness[idx]) - 15LL * ONE, 15LL * ONE, 45LL * ONE));
                            }
                        }
                    }
                }
            }
        }
    }

    _starter_spawn_x = best_spawn_x;
    _starter_spawn_y = best_spawn_y;

    // Generate chunked procedural vegetation & trees across the world
    generate_vegetation(seed, w, h, cell_size_fixed);

    // Pre-voxelization talus relaxation & gentle terrain smoothing (preserving ocean/rivers/lakes)
    Erosion::apply_talus_relaxation(_elevation, w, h, 49152, 3, cell_size_fixed);
    if (w > 2 && h > 2 && _elevation.size() == static_cast<size_t>(w) * h) {
        std::vector<int32_t> smoothed = _elevation;
        for (int32_t pass = 0; pass < 2; ++pass) {
            smoothed = _elevation;
            for (int32_t y = 1; y < h - 1; ++y) {
                for (int32_t x = 1; x < w - 1; ++x) {
                    const size_t idx = static_cast<size_t>(y) * w + x;
                    if (_elevation[idx] <= 0) continue;
                    if (idx < _rivers.size() && _rivers[idx] > 0) continue;
                    if (idx < _lakes.size() && _lakes[idx] > 0) continue;
                    const int64_t c = _elevation[idx];
                    const int64_t n = _elevation[idx - w];
                    const int64_t s = _elevation[idx + w];
                    const int64_t e = _elevation[idx + 1];
                    const int64_t w_el = _elevation[idx - 1];
                    if (n <= 0 || s <= 0 || e <= 0 || w_el <= 0) continue;
                    smoothed[idx] = static_cast<int32_t>((c * 6 + n + s + e + w_el) / 10);
                }
            }
            _elevation.swap(smoothed);
        }
    }

    // Carve 4-connected river/lake channels below dry banks in quantized half-voxel space,
    // then initialize baseline voxel water from ocean, lakes, and headwater springs
    carve_voxel_hydro_channels();
    init_voxel_water();
}

