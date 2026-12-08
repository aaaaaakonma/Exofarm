#include "world.h"
#include "item.h"
#include "player.h"
#include <cstring>
#include <algorithm>
#include <iostream>

int32_t SimWorld::get_solar_irradiance() const {
    // _time_of_day in [0, ONE): 0.25 = sunrise, 0.50 = noon, 0.75 = sunset
    int64_t angle = mul_fixed(static_cast<int64_t>(_time_of_day) - (ONE / 4), TWO_PI);
    int64_t sun_sin = sin_fixed(angle);
    if (sun_sin <= 0) return 0;

    int64_t weather_mult = ONE;
    switch (_weather_state) {
        case (uint8_t)WeatherState::RAIN:      weather_mult = (40LL * ONE) / 100; break;
        case (uint8_t)WeatherState::ACID_RAIN: weather_mult = (35LL * ONE) / 100; break;
        case (uint8_t)WeatherState::STORM:     weather_mult = (15LL * ONE) / 100; break;
        case (uint8_t)WeatherState::FLOOD:     weather_mult = (30LL * ONE) / 100; break;
        default: break;
    }

    int64_t irr = mul_fixed(sun_sin, weather_mult);
    if (irr < 0) irr = 0;
    if (irr > ONE) irr = ONE;
    return static_cast<int32_t>(irr);
}

void SimWorld::tick_power(bool advance_batteries) {
    if (_map_width <= 0 || _map_height <= 0) return;

    size_t total_cells = static_cast<size_t>(_map_width) * _map_height;
    if (_power_grid_id.size() != total_cells) _power_grid_id.assign(total_cells, -1);
    if (_power_generated.size() != total_cells) _power_generated.assign(total_cells, 0);
    if (_power_consumed.size() != total_cells) _power_consumed.assign(total_cells, 0);
    if (_power_stored.size() != total_cells) _power_stored.assign(total_cells, 0);
    if (_tile_powered.size() != total_cells) _tile_powered.assign(total_cells, 0);

    _total_power_gen = 0;
    _total_power_demand = 0;
    _total_power_stored = 0;
    _total_power_capacity = 0;
    _solar_power_gen = 0;
    _hydro_power_gen = 0;
    _wind_power_gen = 0;

    if (_placed_structures.empty()) return;

    auto is_power_structure = [](uint8_t st) -> bool {
        return st == (uint8_t)StructureType::PUMP ||
               st == (uint8_t)StructureType::SPRINKLER_SMALL ||
               st == (uint8_t)StructureType::SPRINKLER_PIVOT ||
               st == (uint8_t)StructureType::SOLAR_PANEL ||
               st == (uint8_t)StructureType::HYDRO_TURBINE ||
               st == (uint8_t)StructureType::WIND_TURBINE ||
               st == (uint8_t)StructureType::BATTERY ||
               st == (uint8_t)StructureType::POWER_POLE;
    };

    int32_t solar_irr = get_solar_irradiance();

    // 1. Evaluate per-structure generation/demand and collect power-capable nodes
    std::vector<int32_t> nodes;
    nodes.reserve(_placed_structures.size());

    for (int32_t idx : _placed_structures) {
        if (idx < 0 || idx >= static_cast<int32_t>(total_cells)) continue;
        uint8_t st = _structure_type[idx];
        _power_grid_id[idx] = -1;
        _power_generated[idx] = 0;
        _power_consumed[idx] = 0;
        _tile_powered[idx] = 0;
        if (st != (uint8_t)StructureType::BATTERY) {
            _power_stored[idx] = 0;
        }

        if (!is_power_structure(st)) continue;
        nodes.push_back(idx);

        int32_t x = idx % _map_width;
        int32_t y = idx / _map_width;

        if (st == (uint8_t)StructureType::SOLAR_PANEL) {
            // Peak 40W at full midday clear sun
            int32_t gen = static_cast<int32_t>(mul_fixed(40LL * ONE, solar_irr));
            _power_generated[idx] = gen;
            _solar_power_gen += gen;
            _total_power_gen += gen;
        } else if (st == (uint8_t)StructureType::HYDRO_TURBINE) {
            // Integrate discharge Q (flow_rate) from HydraulicGraph river belts,
            // falling back to grid _rivers/_water_flux if no HydraulicGraph belt exists.
            uint8_t best_tier = 0;
            int64_t best_flux = 0;
            bool has_flow_depth = false;
            const Hydrology::RiverBelt* best_belt = nullptr;

            for (int32_t dy = -1; dy <= 1; ++dy) {
                for (int32_t dx = -1; dx <= 1; ++dx) {
                    int32_t nx = x + dx;
                    int32_t ny = y + dy;
                    if (nx < 0 || nx >= _map_width || ny < 0 || ny >= _map_height) continue;
                    int32_t n_idx = ny * _map_width + nx;
                    uint8_t r_tier = (!_rivers.empty()) ? _rivers[n_idx] : 0;
                    int64_t flux = (!_water_flux.empty()) ? _water_flux[n_idx] : 0;
                    bool wdepth = (!_water_depth.empty() && _water_depth[n_idx] > 0);
                    if (r_tier > best_tier || (r_tier == best_tier && flux > best_flux) || (best_tier == 0 && wdepth)) {
                        best_tier = std::max<uint8_t>(best_tier, r_tier);
                        best_flux = std::max(best_flux, flux);
                        if (wdepth) has_flow_depth = true;
                    }

                    int32_t belt_id = _hydraulic_graph.get_river_belt_id_for_tile(n_idx);
                    if (belt_id > 0) {
                        const auto* b = _hydraulic_graph.get_river_belt(static_cast<uint32_t>(belt_id));
                        if (b && (!best_belt || b->flow_rate > best_belt->flow_rate)) {
                            best_belt = b;
                        }
                    }
                }
            }

            // On wide channels, centerline waypoints in _hydraulic_graph may be 2 tiles from the bank
            if (!best_belt && (best_tier > 0 || has_flow_depth) && !_hydraulic_graph.get_river_belts().empty()) {
                for (int32_t dy = -2; dy <= 2; ++dy) {
                    for (int32_t dx = -2; dx <= 2; ++dx) {
                        int32_t nx = x + dx;
                        int32_t ny = y + dy;
                        if (nx < 0 || nx >= _map_width || ny < 0 || ny >= _map_height) continue;
                        int32_t belt_id = _hydraulic_graph.get_river_belt_id_for_tile(ny * _map_width + nx);
                        if (belt_id > 0) {
                            const auto* b = _hydraulic_graph.get_river_belt(static_cast<uint32_t>(belt_id));
                            if (b && (!best_belt || b->flow_rate > best_belt->flow_rate)) {
                                best_belt = b;
                            }
                        }
                    }
                }
            }

            int32_t gen = 0;
            if (best_belt) {
                if (!best_belt->is_dry && best_belt->flow_rate > 0) {
                    // Direct 1:1 coupling to HydraulicGraph effective discharge Q (flow_rate), clamped to [0, 120W]
                    gen = static_cast<int32_t>(std::clamp(best_belt->flow_rate, 0LL, 120LL * ONE));
                }
            } else if (best_tier > 0 || has_flow_depth) {
                int64_t base_w = 35LL * ONE;
                if (best_tier == 2) base_w = 55LL * ONE;
                else if (best_tier >= 3) base_w = 80LL * ONE;
                int64_t flux_bonus = std::min(15LL * ONE, best_flux / 8);
                gen = static_cast<int32_t>(base_w + flux_bonus);
            }
            _power_generated[idx] = gen;
            _hydro_power_gen += gen;
            _total_power_gen += gen;
        } else if (st == (uint8_t)StructureType::WIND_TURBINE) {
            int64_t base_w = 25LL * ONE;
            int64_t elev_bonus = 0;
            if (static_cast<size_t>(idx) < _elevation.size() && _elevation[idx] > 10 * ONE) {
                elev_bonus = std::min(25LL * ONE, (_elevation[idx] - 10LL * ONE));
            }
            int64_t weather_bonus = 0;
            if (_weather_state == static_cast<uint8_t>(WeatherState::STORM)) {
                weather_bonus = 25LL * ONE;
            } else if (_weather_state == static_cast<uint8_t>(WeatherState::RAIN) ||
                       _weather_state == static_cast<uint8_t>(WeatherState::ACID_RAIN)) {
                weather_bonus = 12LL * ONE;
            }
            int32_t gen = static_cast<int32_t>(std::min(75LL * ONE, base_w + elev_bonus + weather_bonus));
            _power_generated[idx] = gen;
            _wind_power_gen += gen;
            _total_power_gen += gen;
        } else if (st == (uint8_t)StructureType::PUMP) {
            _power_consumed[idx] = 12 * ONE;
            _total_power_demand += _power_consumed[idx];
        } else if (st == (uint8_t)StructureType::SPRINKLER_SMALL) {
            _power_consumed[idx] = 6 * ONE;
            _total_power_demand += _power_consumed[idx];
        } else if (st == (uint8_t)StructureType::SPRINKLER_PIVOT) {
            _power_consumed[idx] = 18 * ONE;
            _total_power_demand += _power_consumed[idx];
        } else if (st == (uint8_t)StructureType::BATTERY) {
            _total_power_capacity += BATTERY_CAPACITY;
            _total_power_stored += _power_stored[idx];
        }
    }

    if (nodes.empty()) return;

    // 2. Partition into deterministic connected grids
    size_t n_nodes = nodes.size();
    std::vector<bool> visited(n_nodes, false);
    int32_t next_grid_id = 0;
    std::vector<size_t> queue;
    std::vector<int32_t> comp_indices;

    for (size_t start = 0; start < n_nodes; ++start) {
        if (visited[start]) continue;
        visited[start] = true;
        queue.clear();
        comp_indices.clear();
        queue.push_back(start);

        size_t q_head = 0;
        while (q_head < queue.size()) {
            size_t u = queue[q_head++];
            int32_t u_idx = nodes[u];
            comp_indices.push_back(u_idx);
            int32_t ux = u_idx % _map_width;
            int32_t uy = u_idx / _map_width;
            uint8_t u_type = _structure_type[u_idx];

            for (size_t v = 0; v < n_nodes; ++v) {
                if (visited[v]) continue;
                int32_t v_idx = nodes[v];
                int32_t vx = v_idx % _map_width;
                int32_t vy = v_idx / _map_width;
                uint8_t v_type = _structure_type[v_idx];

                int32_t range = (u_type == (uint8_t)StructureType::POWER_POLE || v_type == (uint8_t)StructureType::POWER_POLE) ? 14 : 10;
                int32_t dx = ux - vx;
                int32_t dy = uy - vy;
                if (dx * dx + dy * dy <= range * range) {
                    visited[v] = true;
                    queue.push_back(v);
                }
            }
        }

        int32_t gid = next_grid_id++;
        int64_t g_gen = 0;
        int64_t g_demand = 0;
        int64_t g_stored = 0;
        std::vector<int32_t> batteries;

        for (int32_t c_idx : comp_indices) {
            _power_grid_id[c_idx] = gid;
            g_gen += _power_generated[c_idx];
            g_demand += _power_consumed[c_idx];
            if (_structure_type[c_idx] == (uint8_t)StructureType::BATTERY) {
                batteries.push_back(c_idx);
                g_stored += _power_stored[c_idx];
            }
        }

        int32_t satisfaction_pct = 0;
        if (g_gen >= g_demand) {
            satisfaction_pct = 100;
            if (advance_batteries && !batteries.empty()) {
                int64_t surplus = g_gen - g_demand;
                // Charge batteries deterministically in sorted order
                for (int32_t b_idx : batteries) {
                    if (surplus <= 0) break;
                    int64_t room = static_cast<int64_t>(BATTERY_CAPACITY) - _power_stored[b_idx];
                    if (room > 0) {
                        int64_t add = std::min(surplus, room);
                        _power_stored[b_idx] += static_cast<int32_t>(add);
                        _total_power_stored += add;
                        surplus -= add;
                    }
                }
            }
        } else if (g_demand > 0) {
            int64_t deficit = g_demand - g_gen;
            int64_t drawn = 0;
            if (advance_batteries) {
                for (int32_t b_idx : batteries) {
                    if (deficit <= 0) break;
                    int64_t avail = _power_stored[b_idx];
                    if (avail > 0) {
                        int64_t take = std::min(deficit, avail);
                        _power_stored[b_idx] -= static_cast<int32_t>(take);
                        _total_power_stored -= take;
                        drawn += take;
                        deficit -= take;
                    }
                }
            } else {
                drawn = std::min(deficit, g_stored);
            }
            int64_t total_avail = g_gen + drawn;
            satisfaction_pct = static_cast<int32_t>(std::clamp((total_avail * 100) / g_demand, 0LL, 100LL));
        }

        for (int32_t c_idx : comp_indices) {
            _tile_powered[c_idx] = static_cast<uint8_t>(satisfaction_pct);
        }
    }
}

void SimWorld::advance_to_dawn() {
    constexpr int32_t DAWN_TOD = ONE / 4; // 06:00 AM
    int32_t delta_tod = (DAWN_TOD - _time_of_day + ONE) % ONE;
    if (delta_tod == 0) {
        delta_tod = ONE;
    }
    const int32_t ticks_elapsed = std::max<int32_t>(1, (delta_tod * DAY_LENGTH_TICKS) / ONE);
    const int32_t crop_steps = std::min<int32_t>(ticks_elapsed, 1200);
    for (int32_t s = 0; s < crop_steps; ++s) {
        _tick++;
        tick_crops();
    }
    if (ticks_elapsed > crop_steps) {
        _tick += static_cast<uint32_t>(ticks_elapsed - crop_steps);
    }
    _time_of_day = DAWN_TOD;
    tick_power(false);
}

void SimWorld::tick_environment() {
    if (_map_width <= 0 || _map_height <= 0 || _cell_size_fixed <= 0) {
        return;
    }

    // Advance deterministic day-night solar cycle (8192 ticks = 65536 / 8)
    _time_of_day = (_time_of_day + (ONE / DAY_LENGTH_TICKS)) % ONE;

    // Solve electrical power generation, batteries, and distribution
    tick_power(true);

    // A. Update atmospheric CO2 Cycle
    _co2_level += 2; // base global background increase
    
    // Pump and bot emissions
    for (int32_t i : _placed_structures) {
        if (i >= 0 && i < _map_width * _map_height) {
            if (_structure_type[i] == (uint8_t)StructureType::PUMP && _water_pressure[i] > 0) {
                _co2_level += 15;
            }
        }
    }
    for (const auto& b : _bot_states) {
        if (b.bot_type != (uint8_t)BotType::IOT_NODE) {
            _co2_level += 10;
        }
    }
    // Crop absorption
    for (int32_t c_idx : _planted_tile_indices) {
        if (_crop_type[c_idx] != 0) {
            int64_t absorption = 8;
            if (_crop_implicit[c_idx] == (uint8_t)CropImplicit::WILD) {
                absorption = 16;
            }
            _co2_level -= absorption;
        }
    }
    // Clamp CO2 (100 to 1500 ppm)
    if (_co2_level < 100 * ONE) _co2_level = 100 * ONE;
    if (_co2_level > 1500 * ONE) _co2_level = 1500 * ONE;

    // B. Weather Timer and state transitions
    _weather_timer--;
    if (_weather_timer <= 0) {
        SplitMix64 wrng(_shotgun_seed + _tick);
        int32_t roll = wrng.next_range(0, 99);
        int32_t ppm = _co2_level / ONE;
        
        if (ppm < 400) { // low co2: sunny/clear with gentle rain
            if (roll < 80) _weather_state = (uint8_t)WeatherState::CLEAR;
            else _weather_state = (uint8_t)WeatherState::RAIN;
        } else if (ppm < 800) { // medium co2: clear, rain, storms, early acid rain
            if (roll < 40) _weather_state = (uint8_t)WeatherState::CLEAR;
            else if (roll < 75) _weather_state = (uint8_t)WeatherState::RAIN;
            else if (roll < 90) _weather_state = (uint8_t)WeatherState::STORM;
            else if (roll < 98) _weather_state = (uint8_t)WeatherState::ACID_RAIN;
            else _weather_state = (uint8_t)WeatherState::FLOOD;
        } else { // high co2: extreme storms, floods, and acid rain dominate!
            if (roll < 10) _weather_state = (uint8_t)WeatherState::CLEAR;
            else if (roll < 30) _weather_state = (uint8_t)WeatherState::RAIN;
            else if (roll < 60) _weather_state = (uint8_t)WeatherState::STORM;
            else if (roll < 90) _weather_state = (uint8_t)WeatherState::ACID_RAIN;
            else _weather_state = (uint8_t)WeatherState::FLOOD;
        }
        _weather_timer = wrng.next_range(300, 800);
    }

    // C. STORM Lightning Strike check (0.5% chance)
    if (_weather_state == (uint8_t)WeatherState::STORM) {
        SplitMix64 lrng(_shotgun_seed + _tick + 77);
        if (lrng.next_range(0, 999) < 5) {
            int32_t rx = lrng.next_range(0, _map_width - 1);
            int32_t ry = lrng.next_range(0, _map_height - 1);
            int32_t r_idx = ry * _map_width + rx;
            if (_crop_type[r_idx] != 0) {
                damage_crop(r_idx, 9999 * ONE);
            }
            if (_structure_type[r_idx] != 0) {
                _do_remove_structure(rx, ry);
            }
        }
    }

    // 1. Calculate water pressure across structures
    if (_water_stored.size() != static_cast<size_t>(_map_width) * _map_height) {
        _water_stored.assign(static_cast<size_t>(_map_width) * _map_height, 0);
    }

    auto has_adjacent_water_source = [&](int32_t x, int32_t y) -> bool {
        for (int dy = -1; dy <= 1; ++dy) {
            for (int dx = -1; dx <= 1; ++dx) {
                int32_t nx = x + dx;
                int32_t ny = y + dy;
                if (nx >= 0 && nx < _map_width && ny >= 0 && ny < _map_height) {
                    int32_t n_idx = ny * _map_width + nx;
                    if ((!_rivers.empty() && _rivers[n_idx] != 0) ||
                        (!_lakes.empty() && _lakes[n_idx] != 0) ||
                        (!_water_depth.empty() && _water_depth[n_idx] > 0) ||
                        (!_voxel_water_level.empty() && _voxel_water_level[n_idx] > 0) ||
                        (!_elevation.empty() && _elevation[n_idx] <= 0)) {
                        return true;
                    }
                }
            }
        }
        return false;
    };

    // Initialize/reset non-source pressures
    for (int32_t i = 0; i < _map_width * _map_height; ++i) {
        uint8_t type = _structure_type[i];
        if (type == (uint8_t)StructureType::NONE) {
            _water_pressure[i] = 0;
        } else if (_actuator_activated[i]) {
            _water_pressure[i] = static_cast<int32_t>(100 * ONE);
        } else if (type == (uint8_t)StructureType::WELL) {
            if (_aquifers[i]) {
                _water_pressure[i] = static_cast<int32_t>(100 * ONE);
            } else if (!_elevation.empty() && _elevation[i] > 0 && (_rivers.empty() || _rivers[i] == 0)) {
                _water_pressure[i] = static_cast<int32_t>(65 * ONE);
            } else {
                _water_pressure[i] = 0;
            }
        } else if (type == (uint8_t)StructureType::PUMP) {
            int32_t x = i % _map_width;
            int32_t y = i / _map_width;
            bool adjacent_water = has_adjacent_water_source(x, y);
            bool powered = (!_tile_powered.empty() && _tile_powered[i] >= 50);
            _water_pressure[i] = (adjacent_water && powered) ? static_cast<int32_t>(100 * ONE) : 0;
        } else if (type == (uint8_t)StructureType::WATER_CISTERN) {
            _water_pressure[i] = (_water_stored[i] > 0) ? static_cast<int32_t>(75 * ONE) : 0;
        } else if (type == (uint8_t)StructureType::CHANNEL) {
            int32_t x = i % _map_width;
            int32_t y = i / _map_width;
            bool adj_canal = false;
            int dxs[] = {1, -1, 0, 0};
            int dys[] = {0, 0, 1, -1};
            for (int n = 0; n < 4; ++n) {
                int32_t nx = x + dxs[n];
                int32_t ny = y + dys[n];
                if (nx >= 0 && nx < _map_width && ny >= 0 && ny < _map_height) {
                    int32_t n_idx = ny * _map_width + nx;
                    if (!_voxel_water_level.empty() && _voxel_water_level[n_idx] > 0) {
                        adj_canal = true;
                        break;
                    }
                }
            }
            _water_pressure[i] = adj_canal ? static_cast<int32_t>(55 * ONE) : 0;
        } else {
            _water_pressure[i] = 0;
        }
    }

    // Propagate pressure (12 iterations)
    std::vector<int32_t> next_pressures = _water_pressure;
    for (int iter = 0; iter < 12; ++iter) {
        bool changed = false;
        for (int32_t y = 0; y < _map_height; ++y) {
            for (int32_t x = 0; x < _map_width; ++x) {
                int32_t idx = y * _map_width + x;
                uint8_t type = _structure_type[idx];
                if (type == (uint8_t)StructureType::NONE ||
                    type == (uint8_t)StructureType::WELL ||
                    type == (uint8_t)StructureType::PUMP ||
                    type == (uint8_t)StructureType::WATER_CISTERN ||
                    type == (uint8_t)StructureType::FARMHOUSE ||
                    type == (uint8_t)StructureType::FENCE ||
                    type == (uint8_t)StructureType::CHEST) {
                    continue;
                }

                int32_t max_p = _water_pressure[idx];
                int dxs[] = {1, -1, 0, 0};
                int dys[] = {0, 0, 1, -1};
                for (int n = 0; n < 4; ++n) {
                    int32_t nx = x + dxs[n];
                    int32_t ny = y + dys[n];
                    if (nx >= 0 && nx < _map_width && ny >= 0 && ny < _map_height) {
                        int32_t n_idx = ny * _map_width + nx;
                        if (_water_pressure[n_idx] > max_p) {
                            max_p = _water_pressure[n_idx];
                        }
                    }
                }

                int32_t loss = static_cast<int32_t>(5 * ONE);
                if (type == (uint8_t)StructureType::CHANNEL) {
                    loss = static_cast<int32_t>(12 * ONE);
                }

                int32_t next_p = std::max(_water_pressure[idx], max_p - loss);
                if (next_p < 0) next_p = 0;

                if (next_pressures[idx] != next_p) {
                    next_pressures[idx] = next_p;
                    changed = true;
                }
            }
        }
        _water_pressure = next_pressures;
        if (!changed) break;
    }

    // Update Water Cistern storage buffers (charge from surplus sources/rain, discharge when sustaining dry network)
    for (int32_t idx : _placed_structures) {
        if (idx < 0 || idx >= _map_width * _map_height) continue;
        if (_structure_type[idx] != (uint8_t)StructureType::WATER_CISTERN) continue;
        int32_t x = idx % _map_width;
        int32_t y = idx / _map_width;
        bool has_inflow = false;
        bool has_consumer = false;
        int dxs[] = {1, -1, 0, 0};
        int dys[] = {0, 0, 1, -1};
        for (int n = 0; n < 4; ++n) {
            int32_t nx = x + dxs[n];
            int32_t ny = y + dys[n];
            if (nx >= 0 && nx < _map_width && ny >= 0 && ny < _map_height) {
                int32_t n_idx = ny * _map_width + nx;
                uint8_t n_st = _structure_type[n_idx];
                if ((n_st == (uint8_t)StructureType::PUMP || n_st == (uint8_t)StructureType::WELL || n_st == (uint8_t)StructureType::CHANNEL) &&
                    _water_pressure[n_idx] >= 60 * ONE) {
                    has_inflow = true;
                }
                if (n_st == (uint8_t)StructureType::CHANNEL || n_st == (uint8_t)StructureType::SPRINKLER_SMALL || n_st == (uint8_t)StructureType::SPRINKLER_PIVOT) {
                    has_consumer = true;
                }
            }
        }
        if (has_inflow) {
            _water_stored[idx] = static_cast<int32_t>(std::min<int64_t>(CISTERN_CAPACITY, static_cast<int64_t>(_water_stored[idx]) + 4LL * ONE));
        } else if (_weather_state == static_cast<uint8_t>(WeatherState::RAIN) ||
                   _weather_state == static_cast<uint8_t>(WeatherState::STORM)) {
            _water_stored[idx] = static_cast<int32_t>(std::min<int64_t>(CISTERN_CAPACITY, static_cast<int64_t>(_water_stored[idx]) + 2LL * ONE));
        } else if (_water_stored[idx] > 0 && has_consumer) {
            _water_stored[idx] = static_cast<int32_t>(std::max<int64_t>(0LL, static_cast<int64_t>(_water_stored[idx]) - ONE));
        }
    }

    int32_t chunk_w = (_map_width + CHUNK_SIZE - 1) / CHUNK_SIZE;
    int32_t chunk_h = (_map_height + CHUNK_SIZE - 1) / CHUNK_SIZE;
    if (chunk_w <= 0 || chunk_h <= 0 || _chunk_tiers.size() < (size_t)chunk_w * chunk_h) return;

    std::vector<int32_t> next_wt = _water_table;
    bool any_updated = false;

    for (int32_t y = 0; y < _map_height; ++y) {
        for (int32_t x = 0; x < _map_width; ++x) {
            int32_t cx = x / CHUNK_SIZE;
            int32_t cy = y / CHUNK_SIZE;
            
            if (cx < 0 || cx >= chunk_w || cy < 0 || cy >= chunk_h) continue;

            uint8_t tier = _chunk_tiers[cy * chunk_w + cx];
            if (tier == TIER_FROZEN) continue;

            int32_t dt = 0;
            if (tier == TIER_ACTIVE) {
                dt = 1;
            } else if (tier == TIER_SLOW) {
                if (_tick % 30 == 0) {
                    dt = 30;
                }
            }

            if (dt > 0) {
                any_updated = true;
                int64_t idx = (int64_t)y * _map_width + x;
                int64_t diff_sum = 0;
                int dxs[] = {1, -1, 0, 0};
                int dys[] = {0, 0, 1, -1};
                for (int n = 0; n < 4; ++n) {
                    int32_t nx = x + dxs[n];
                    int32_t ny = y + dys[n];
                    if (nx >= 0 && nx < _map_width && ny >= 0 && ny < _map_height) {
                        diff_sum += _water_table[(int64_t)ny * _map_width + nx] - _water_table[idx];
                    }
                }

                int64_t diffusion = (327LL * dt * diff_sum) / 65536;
                int64_t next_val = _water_table[idx];

                if (_aquifers[idx]) {
                    int64_t replenish = ((70LL * ONE - next_val) * dt) / 120;
                    next_val += replenish;
                }

                if (_rivers[idx] == 0 && _lakes[idx] == 0) {
                    int64_t evap = 327LL * dt;
                    if (_weather_state == (uint8_t)WeatherState::RAIN || _weather_state == (uint8_t)WeatherState::ACID_RAIN || _weather_state == (uint8_t)WeatherState::STORM) {
                        evap = 0; // No evaporation during rain
                    } else if (_weather_state == (uint8_t)WeatherState::CLEAR) {
                        evap = 450LL * dt; // Clear sun evaporates more
                    }
                    next_val -= evap;
                } else if (_rivers[idx] != 0) {
                    if (next_val < 85 * ONE) {
                        next_val = 85 * ONE;
                    }
                } else if (_lakes[idx] != 0) {
                    if (next_val < 95 * ONE) {
                        next_val = 95 * ONE;
                    }
                }

                // Check if this tile is within the river/lake floodplain (distance <= 3)
                bool near_floodplain = false;
                for (int32_t dy = -3; dy <= 3; ++dy) {
                    for (int32_t dx = -3; dx <= 3; ++dx) {
                        int32_t nx = x + dx;
                        int32_t ny = y + dy;
                        if (nx >= 0 && nx < _map_width && ny >= 0 && ny < _map_height) {
                            int32_t n_idx = ny * _map_width + nx;
                            if (_rivers[n_idx] != 0 || _lakes[n_idx] != 0) {
                                near_floodplain = true;
                                break;
                            }
                        }
                    }
                    if (near_floodplain) break;
                }

                // Apply Weather precipitation directly to water table
                if (_weather_state == (uint8_t)WeatherState::RAIN || _weather_state == (uint8_t)WeatherState::ACID_RAIN) {
                    next_val += 150LL * dt;
                } else if (_weather_state == (uint8_t)WeatherState::STORM) {
                    next_val += 400LL * dt;
                } else if (_weather_state == (uint8_t)WeatherState::FLOOD) {
                    if (near_floodplain) {
                        next_val = 92LL * ONE; // flood submerges floodplain ground
                    } else {
                        next_val += 150LL * dt; // gentle rain elsewhere
                    }
                }

                // Apply Acid Rain / Flood crop damage and soil changes
                if (dt > 0) {
                    if (_weather_state == (uint8_t)WeatherState::ACID_RAIN) {
                        int64_t new_comp = _soil_compactness[idx] + 20LL * dt;
                        if (new_comp > 100 * ONE) new_comp = 100 * ONE;
                        _soil_compactness[idx] = static_cast<int32_t>(new_comp);

                        if (_crop_type[idx] != 0) {
                            bool resilient = (_crop_implicit[idx] == (uint8_t)CropImplicit::ORGANIC) || (_crop_suffix[idx] == (uint8_t)CropSuffix::TUBEROUS_ROOT);
                            if (!resilient) {
                                damage_crop(static_cast<int32_t>(idx), static_cast<int32_t>(300LL * dt));
                            }
                        }
                    } else if (_weather_state == (uint8_t)WeatherState::FLOOD) {
                        if (near_floodplain) {
                            // Drown non-adventitious crops
                            if (_crop_type[idx] != 0) {
                                bool resilient = (_crop_suffix[idx] == (uint8_t)CropSuffix::ADVENTITIOUS_ROOT);
                                if (!resilient) {
                                    damage_crop(static_cast<int32_t>(idx), static_cast<int32_t>(1000LL * dt));
                                }
                            }
                            // Flood silting/depositing minerals and nitrogen (fertility increase)
                            auto add_clamp = [](int32_t& current, int64_t amount) {
                                int64_t val = (int64_t)current + amount;
                                if (val > 100 * ONE) val = 100 * ONE;
                                current = static_cast<int32_t>(val);
                            };
                            add_clamp(_soil_nitrogen[idx], 120LL * dt);
                            add_clamp(_soil_phosphorus[idx], 80LL * dt);
                            add_clamp(_soil_potassium[idx], 80LL * dt);
                        }
                    }
                }

                // Add structure irrigation
                int32_t channel_effect = 0;
                if (_structure_type[idx] == (uint8_t)StructureType::CHANNEL && _water_pressure[idx] > 0) {
                    channel_effect = _water_pressure[idx];
                } else {
                    for (int n = 0; n < 4; ++n) {
                        int32_t nx = x + dxs[n];
                        int32_t ny = y + dys[n];
                        if (nx >= 0 && nx < _map_width && ny >= 0 && ny < _map_height) {
                            int32_t n_idx = ny * _map_width + nx;
                            if (_structure_type[n_idx] == (uint8_t)StructureType::CHANNEL && _water_pressure[n_idx] > channel_effect) {
                                channel_effect = _water_pressure[n_idx];
                            }
                        }
                    }
                }
                if (channel_effect > 0) {
                    int64_t seep = (channel_effect * dt) / 300;
                    if (next_val < 80 * ONE) {
                        next_val += seep;
                        if (next_val > 80 * ONE) next_val = 80 * ONE;
                    }
                }

                int32_t sprinkler_effect = 0;
                int32_t pivot_effect = 0;

                for (int dy = -1; dy <= 1; ++dy) {
                    for (int dx = -1; dx <= 1; ++dx) {
                        int32_t nx = x + dx;
                        int32_t ny = y + dy;
                        if (nx >= 0 && nx < _map_width && ny >= 0 && ny < _map_height) {
                            int32_t n_idx = ny * _map_width + nx;
                            if (_structure_type[n_idx] == (uint8_t)StructureType::SPRINKLER_SMALL &&
                                _water_pressure[n_idx] > 0 &&
                                (_tile_powered.empty() || _tile_powered[n_idx] >= 50)) {
                                sprinkler_effect = std::max(sprinkler_effect, _water_pressure[n_idx]);
                            }
                        }
                    }
                }

                for (int dy = -3; dy <= 3; ++dy) {
                    for (int dx = -3; dx <= 3; ++dx) {
                        if (dx * dx + dy * dy > 9) continue;
                        int32_t nx = x + dx;
                        int32_t ny = y + dy;
                        if (nx >= 0 && nx < _map_width && ny >= 0 && ny < _map_height) {
                            int32_t n_idx = ny * _map_width + nx;
                            if (_structure_type[n_idx] == (uint8_t)StructureType::SPRINKLER_PIVOT &&
                                _water_pressure[n_idx] >= 50 * ONE &&
                                (_tile_powered.empty() || _tile_powered[n_idx] >= 50)) {
                                pivot_effect = std::max(pivot_effect, _water_pressure[n_idx]);
                            }
                        }
                    }
                }

                if (sprinkler_effect > 0) {
                    int64_t spray = (15LL * dt * ONE) / 1000;
                    if (next_val < 85 * ONE) {
                        next_val += spray;
                        if (next_val > 85 * ONE) next_val = 85 * ONE;
                    }
                }

                if (pivot_effect > 0) {
                    int64_t spray = (30LL * dt * ONE) / 1000;
                    if (next_val < 90 * ONE) {
                        next_val += spray;
                        if (next_val > 90 * ONE) next_val = 90 * ONE;
                    }
                }

                next_val += diffusion;

                if (next_val < 0) next_val = 0;
                if (next_val > 100 * ONE) next_val = 100 * ONE;

                next_wt[idx] = static_cast<int32_t>(next_val);
            }
        }
    }

    if (any_updated) {
        _water_table = std::move(next_wt);
    }

    // D. Tick Hydraulic Graph (Belt & Reservoir Simulation)
    int64_t rain_rate = 0;
    if (_weather_state == (uint8_t)WeatherState::RAIN || _weather_state == (uint8_t)WeatherState::ACID_RAIN) {
        rain_rate = 10LL * ONE;
    } else if (_weather_state == (uint8_t)WeatherState::STORM || _weather_state == (uint8_t)WeatherState::FLOOD) {
        rain_rate = 30LL * ONE;
    }
    _hydraulic_graph.tick_hydrology(1, _weather_state, rain_rate);

    if (!_hydraulic_graph.get_reservoirs().empty()) {
        _starter_pond_volume = _hydraulic_graph.get_reservoirs()[0].current_volume;
    }

    // Sync dry state to surface types
    for (const auto& r : _hydraulic_graph.get_reservoirs()) {
        if (r.is_infinite) continue;
        if (r.is_dry) {
            for (int32_t idx : r.tile_indices) {
                if (idx >= 0 && idx < (int32_t)_surface_type.size()) {
                    if (_surface_type[idx] == (uint8_t)Generation::MicroSurfaceType::WATER_DEEP) {
                        _surface_type[idx] = (uint8_t)Generation::MicroSurfaceType::MUD_BANK;
                    }
                    _water_pressure[idx] = 0;
                }
            }
        } else {
            for (int32_t idx : r.tile_indices) {
                if (idx >= 0 && idx < (int32_t)_surface_type.size()) {
                    if (_surface_type[idx] == (uint8_t)Generation::MicroSurfaceType::MUD_BANK) {
                        _surface_type[idx] = (uint8_t)Generation::MicroSurfaceType::WATER_DEEP;
                    }
                }
            }
        }
    }

    for (const auto& b : _hydraulic_graph.get_river_belts()) {
        if (b.is_dry) {
            for (int32_t idx : b.tile_indices) {
                if (idx >= 0 && idx < (int32_t)_surface_type.size()) {
                    if (_surface_type[idx] == (uint8_t)Generation::MicroSurfaceType::WATER_DEEP ||
                        _surface_type[idx] == (uint8_t)Generation::MicroSurfaceType::WATER_SHALLOW) {
                        _surface_type[idx] = (uint8_t)Generation::MicroSurfaceType::MUD_BANK;
                    }
                    _water_pressure[idx] = 0;
                }
            }
        } else {
            for (int32_t idx : b.tile_indices) {
                if (idx >= 0 && idx < (int32_t)_surface_type.size()) {
                    if (_surface_type[idx] == (uint8_t)Generation::MicroSurfaceType::MUD_BANK) {
                        if (_rivers[idx] == 2) {
                            _surface_type[idx] = (uint8_t)Generation::MicroSurfaceType::WATER_DEEP;
                        } else {
                            _surface_type[idx] = (uint8_t)Generation::MicroSurfaceType::WATER_SHALLOW;
                        }
                    }
                }
            }
        }
    }

    if ((_tick % VOXEL_WATER_TICK_INTERVAL) == 0) {
        tick_voxel_water(4096);
    }
}

namespace {
inline int32_t quantize_half_voxel(int32_t el_fixed, int64_t elev_scale_fixed, int64_t half_vh_fixed) {
    if (half_vh_fixed <= 0) return 0;
    const int64_t scaled = (static_cast<int64_t>(el_fixed) * elev_scale_fixed) >> 16;
    if (scaled >= 0) {
        return static_cast<int32_t>((scaled + (half_vh_fixed >> 1)) / half_vh_fixed);
    }
    return static_cast<int32_t>((scaled - (half_vh_fixed >> 1)) / half_vh_fixed);
}

inline int32_t dequantize_half_voxel(int32_t hg, int64_t elev_scale_fixed, int64_t half_vh_fixed) {
    if (elev_scale_fixed <= 0 || half_vh_fixed <= 0) return 0;
    const int64_t target_scaled = static_cast<int64_t>(hg) * half_vh_fixed;
    return static_cast<int32_t>((target_scaled << 16) / elev_scale_fixed);
}

inline int32_t min_dry_neighbor_hg(
    int32_t gx, int32_t gy, int32_t w, int32_t h,
    const std::vector<int32_t>& elevation,
    const std::vector<int32_t>& hg_grid,
    const std::vector<uint8_t>& is_wet,
    bool& out_has_dry) {
    int32_t min_dry = 0;
    out_has_dry = false;
    auto chk = [&](int32_t nx, int32_t ny) {
        if (nx < 0 || nx >= w || ny < 0 || ny >= h) return;
        const size_t ni = static_cast<size_t>(ny) * w + nx;
        if (elevation[ni] > 0 && !is_wet[ni]) {
            if (!out_has_dry || hg_grid[ni] < min_dry) {
                min_dry = hg_grid[ni];
                out_has_dry = true;
            }
        }
    };
    chk(gx - 1, gy);
    chk(gx + 1, gy);
    chk(gx, gy - 1);
    chk(gx, gy + 1);
    return min_dry;
}

inline void mark_water_chunk_dirty(
    std::vector<uint8_t>& dirty, int32_t gx, int32_t gy, int32_t w, int32_t h, int32_t csize) {
    if (dirty.empty() || csize <= 0) return;
    const int32_t cw = (w + csize - 1) / csize;
    const int32_t ch = (h + csize - 1) / csize;
    auto mark = [&](int32_t cx, int32_t cy) {
        if (cx >= 0 && cx < cw && cy >= 0 && cy < ch) {
            dirty[static_cast<size_t>(cy) * cw + cx] = 1;
        }
    };
    const int32_t cx = gx / csize;
    const int32_t cy = gy / csize;
    mark(cx, cy);
    // Seam neighbors may update side-face culling when a boundary cell changes
    const int32_t lx = gx % csize;
    const int32_t ly = gy % csize;
    if (lx == 0) mark(cx - 1, cy);
    if (lx == csize - 1) mark(cx + 1, cy);
    if (ly == 0) mark(cx, cy - 1);
    if (ly == csize - 1) mark(cx, cy + 1);
}

inline bool sync_voxel_water_visual(
    size_t idx, int32_t hg, int32_t vol,
    std::vector<int32_t>& water_y, std::vector<uint8_t>& water_lvl,
    std::vector<uint8_t>& dirty, int32_t w, int32_t h, int32_t csize) {
    int32_t new_y = 0;
    uint8_t new_lvl = 0;
    if (vol > 0) {
        const int64_t top_fixed = (static_cast<int64_t>(hg) << 16) + vol;
        new_y = static_cast<int32_t>((top_fixed + (ONE >> 1)) >> 16);
        if (new_y <= hg) new_y = hg + 1;
        int32_t lvl = static_cast<int32_t>((static_cast<int64_t>(vol) * 8 + (ONE >> 1)) / ONE);
        if (lvl < 1) lvl = 1;
        if (lvl > 8) lvl = 8;
        new_lvl = static_cast<uint8_t>(lvl);
    }
    if (water_y[idx] == new_y && water_lvl[idx] == new_lvl) {
        return false;
    }
    water_y[idx] = new_y;
    water_lvl[idx] = new_lvl;
    mark_water_chunk_dirty(dirty, static_cast<int32_t>(idx % w), static_cast<int32_t>(idx / w), w, h, csize);
    return true;
}
inline bool is_solid_voxel_override_at(
    const std::map<uint64_t, uint8_t>& overrides, int32_t gx, int32_t gy, int32_t gz) {
    if (overrides.empty()) return false;
    auto it = overrides.find(pack_voxel_key(gx, gy, gz));
    return (it != overrides.end() && it->second != static_cast<uint8_t>(VoxelBlock::AIR));
}
} // namespace

void SimWorld::carve_voxel_hydro_channels(int64_t elevation_scale_fixed, int64_t voxel_height_fixed) {
    const int64_t es_fixed = (elevation_scale_fixed > 0) ? elevation_scale_fixed : 26214;
    const int64_t vh_fixed = (voxel_height_fixed > 0) ? voxel_height_fixed : 65536;
    const int64_t half_vh_fixed = std::max<int64_t>(1, vh_fixed >> 1);

    const int32_t w = _map_width;
    const int32_t h = _map_height;
    const size_t total = static_cast<size_t>(w) * static_cast<size_t>(h);
    if (w <= 1 || h <= 1 || _elevation.size() != total) return;

    const bool has_wd = (_water_depth.size() == total);
    const bool has_rivers = (_rivers.size() == total);
    const bool has_lakes = (_lakes.size() == total);
    const bool has_flow = (_flow_targets.size() == total);
    const bool has_flux = (_water_flux.size() == total);

    bool any_river_or_lake = false;
    if (has_rivers) {
        for (uint8_t r : _rivers) {
            if (r > 0) { any_river_or_lake = true; break; }
        }
    }
    if (!any_river_or_lake && has_lakes) {
        for (uint8_t l : _lakes) {
            if (l > 0) { any_river_or_lake = true; break; }
        }
    }

    std::vector<uint8_t> is_hydro(total, 0);
    bool any_hydro = false;
    for (size_t i = 0; i < total; ++i) {
        const bool is_river = (has_rivers && _rivers[i] > 0);
        if (_elevation[i] <= 0) {
            if (is_river) {
                const int32_t hg0 = quantize_half_voxel(_elevation[i], es_fixed, half_vh_fixed);
                if (hg0 >= 0) {
                    is_hydro[i] = 1;
                    any_hydro = true;
                }
            }
            continue;
        }
        const bool wet = any_river_or_lake
            ? (is_river || (has_lakes && _lakes[i] > 0))
            : (has_wd && _water_depth[i] > (ONE / 8));
        if (wet) {
            is_hydro[i] = 1;
            any_hydro = true;
        }
    }
    if (!any_hydro) return;

    // Ensure 4-connected channels across diagonal river steps so water never hits a 4-neighbor wall
    auto bridge_diag = [&](size_t a_idx, size_t b_idx, size_t c1_idx, size_t c2_idx) {
        if (!is_hydro[a_idx] || !is_hydro[b_idx] || is_hydro[c1_idx] || is_hydro[c2_idx]) return;
        size_t pick = (_elevation[c1_idx] <= _elevation[c2_idx]) ? c1_idx : c2_idx;
        if (_elevation[pick] <= 0) {
            size_t alt = (pick == c1_idx) ? c2_idx : c1_idx;
            if (_elevation[alt] <= 0) return;
            pick = alt;
        }
        is_hydro[pick] = 1;
        if (has_rivers) {
            _rivers[pick] = std::max<uint8_t>(_rivers[pick], 1);
        }
        if (has_flux && _water_flux[pick] == 0) {
            _water_flux[pick] = std::min(_water_flux[a_idx], _water_flux[b_idx]);
        }
        if (has_flow && _flow_targets[pick] < 0) {
            _flow_targets[pick] = static_cast<int32_t>((_elevation[b_idx] <= _elevation[a_idx]) ? b_idx : a_idx);
        }
    };
    for (int32_t y = 0; y + 1 < h; ++y) {
        for (int32_t x = 0; x + 1 < w; ++x) {
            const size_t i00 = static_cast<size_t>(y) * w + x;
            const size_t i10 = i00 + 1;
            const size_t i01 = i00 + w;
            const size_t i11 = i01 + 1;
            bridge_diag(i00, i11, i10, i01);
            bridge_diag(i10, i01, i00, i11);
        }
    }

    std::vector<int32_t> orig_hg(total, 0);
    for (size_t i = 0; i < total; ++i) {
        orig_hg[i] = quantize_half_voxel(_elevation[i], es_fixed, half_vh_fixed);
    }

    const int32_t eff_min = std::max(4, _river_min_area);
    const int32_t domain_min = std::min(w, h);
    const int32_t gated_min = (domain_min >= 256)
        ? std::max(eff_min, (eff_min * domain_min) / 256)
        : eff_min;
    const int64_t q_thresh = std::max<int64_t>(4 * ONE, (static_cast<int64_t>(gated_min) * ONE * 3) / 4);

    // Channelize rivers scaled by discharge Q (preserving shallow brooks and implicit eroder lakes)
    std::vector<int32_t> target_hg = orig_hg;
    for (int32_t y = 0; y < h; ++y) {
        for (int32_t x = 0; x < w; ++x) {
            const size_t i = static_cast<size_t>(y) * w + x;
            if (!is_hydro[i]) continue;

            // Connect coastal river mouths across quantized hg == 0 beach flats into hg < 0 ocean
            if (_elevation[i] <= 0 && orig_hg[i] >= 0) {
                target_hg[i] = -1;
                continue;
            }

            bool has_dry = false;
            const int32_t min_dry = min_dry_neighbor_hg(x, y, w, h, _elevation, orig_hg, is_hydro, has_dry);

            if (has_lakes && _lakes[i] > 0) {
                // Keep implicit eroder lake bathymetry intact; only tuck bank ties
                if (has_dry && orig_hg[i] >= min_dry) {
                    target_hg[i] = std::max<int32_t>(0, min_dry - 1);
                }
                continue;
            }

            int32_t carve_hv = 1;
            if (has_flux && _water_flux[i] > 0) {
                const int64_t q = _water_flux[i];
                if (q >= q_thresh * 16)      carve_hv = 4;
                else if (q >= q_thresh * 6)  carve_hv = 3;
                else if (q >= q_thresh * 2)  carve_hv = 2;
                else                         carve_hv = 1;
            } else if (has_rivers) {
                carve_hv = std::clamp<int32_t>(_rivers[i], 1, 3);
            }

            int32_t th = orig_hg[i];
            if (carve_hv == 1) {
                // Brooks: preserve natural elevation, only resolve quantized bank ties
                if (has_dry && orig_hg[i] >= min_dry) {
                    th = std::max<int32_t>(0, min_dry - 1);
                }
            } else {
                const int32_t extra = carve_hv - 1;
                th = std::max<int32_t>(0, orig_hg[i] - extra);
                if (has_dry) {
                    const int32_t bank_cap = std::max<int32_t>(0, min_dry - carve_hv);
                    th = std::min(th, bank_cap);
                }
            }
            target_hg[i] = std::min(orig_hg[i], th);
        }
    }

    // Propagate Q-channelized floor downhill along _flow_targets so high-Q cuts remain monotonic to the sea
    if (has_flow) {
        std::deque<size_t> q;
        std::vector<uint8_t> in_q(total, 0);
        for (size_t i = 0; i < total; ++i) {
            if (is_hydro[i] && target_hg[i] < orig_hg[i]) {
                in_q[i] = 1;
                q.push_back(i);
            }
        }
        while (!q.empty()) {
            const size_t cur = q.front();
            q.pop_front();
            in_q[cur] = 0;
            const int32_t ft = _flow_targets[cur];
            if (ft < 0 || static_cast<size_t>(ft) >= total) continue;
            const size_t nidx = static_cast<size_t>(ft);
            if (!is_hydro[nidx] || (has_lakes && _lakes[nidx] > 0)) continue;
            if (target_hg[cur] < 0 && _elevation[nidx] > 0) continue;
            if (orig_hg[nidx] <= orig_hg[cur] && target_hg[nidx] > target_hg[cur]) {
                target_hg[nidx] = target_hg[cur];
                if (!in_q[nidx]) {
                    in_q[nidx] = 1;
                    q.push_back(nidx);
                }
            }
        }
    }

    for (size_t i = 0; i < total; ++i) {
        if (!is_hydro[i] || target_hg[i] >= orig_hg[i]) continue;
        if (target_hg[i] >= 1) {
            _elevation[i] = std::min(_elevation[i], dequantize_half_voxel(target_hg[i], es_fixed, half_vh_fixed));
        } else if (target_hg[i] == 0) {
            _elevation[i] = std::min<int32_t>(_elevation[i], ONE / 8);
        } else {
            _elevation[i] = std::min(_elevation[i], dequantize_half_voxel(target_hg[i], es_fixed, half_vh_fixed));
        }
    }
}

void SimWorld::init_voxel_water(int64_t elevation_scale_fixed, int64_t voxel_height_fixed) {
    _voxel_elev_scale_fixed = (elevation_scale_fixed > 0) ? elevation_scale_fixed : 26214;
    _voxel_height_fixed = (voxel_height_fixed > 0) ? voxel_height_fixed : 65536;

    const int32_t w = _map_width;
    const int32_t h = _map_height;
    const size_t total = static_cast<size_t>(w) * static_cast<size_t>(h);
    _voxel_water_level.assign(total, 0);
    _voxel_water_y.assign(total, 0);
    _voxel_water_source.assign(total, 0);
    _voxel_water_vol.assign(total, 0);
    _voxel_water_rest_vol.assign(total, 0);
    _voxel_water_ground_y.assign(total, 0);
    _voxel_water_queued.assign(total, 0);
    _voxel_water_active.clear();
    const int32_t w_chunks = (w + VOXEL_WATER_CHUNK_SIZE - 1) / VOXEL_WATER_CHUNK_SIZE;
    const int32_t h_chunks = (h + VOXEL_WATER_CHUNK_SIZE - 1) / VOXEL_WATER_CHUNK_SIZE;
    _voxel_water_dirty_chunks.assign((w_chunks > 0 && h_chunks > 0) ? static_cast<size_t>(w_chunks) * h_chunks : 0, 1);

    if (w <= 1 || h <= 1 || _elevation.size() != total) return;

    const int64_t half_vh_fixed = std::max<int64_t>(1, _voxel_height_fixed >> 1);
    const bool has_wd = (_water_depth.size() == total);
    const bool has_rivers = (_rivers.size() == total);
    const bool has_lakes = (_lakes.size() == total);

    bool any_river_or_lake = false;
    if (has_rivers) {
        for (uint8_t r : _rivers) {
            if (r > 0) { any_river_or_lake = true; break; }
        }
    }
    if (!any_river_or_lake && has_lakes) {
        for (uint8_t l : _lakes) {
            if (l > 0) { any_river_or_lake = true; break; }
        }
    }

    std::vector<uint8_t> is_inland_wet(total, 0);

    for (size_t i = 0; i < total; ++i) {
        const int32_t hg = quantize_half_voxel(_elevation[i], _voxel_elev_scale_fixed, half_vh_fixed);
        _voxel_water_ground_y[i] = hg;

        if (_elevation[i] <= 0 && hg < 0) {
            _voxel_water_source[i] = static_cast<uint8_t>(std::min<int32_t>(255, -hg));
            _voxel_water_vol[i] = (-hg) * ONE;
            _voxel_water_rest_vol[i] = (-hg) * ONE;
            _voxel_water_level[i] = 8;
            _voxel_water_y[i] = 0;
        } else if (_elevation[i] > 0) {
            const bool is_river = (has_rivers && _rivers[i] > 0);
            const bool is_lake = (has_lakes && _lakes[i] > 0);
            const bool wet = any_river_or_lake
                ? (is_river || is_lake)
                : (has_wd && _water_depth[i] > (ONE / 8));
            if (wet) {
                is_inland_wet[i] = 1;
            }
        }
    }

    static constexpr int32_t BASELINE_CHANNEL_VOL = (ONE * 3) / 4;
    static constexpr int32_t MAX_CHANNEL_VOL = 8 * ONE;
    const bool has_ws = (_water_surface.size() == total);

    std::vector<int64_t> target_head(total, 0);
    std::vector<int64_t> bank_cap_head(total, INT64_MAX);
    std::vector<uint8_t> has_bank_cap(total, 0);

    for (int32_t y = 0; y < h; ++y) {
        for (int32_t x = 0; x < w; ++x) {
            const size_t i = static_cast<size_t>(y) * w + x;
            if (!is_inland_wet[i]) continue;

            const int32_t hg = _voxel_water_ground_y[i];
            const int64_t bed_fixed = static_cast<int64_t>(hg) << 16;
            const int64_t min_h = bed_fixed + BASELINE_CHANNEL_VOL;
            const int64_t max_h = bed_fixed + MAX_CHANNEL_VOL;
            int64_t h_des = min_h;

            if (has_ws && _water_surface[i] > _elevation[i]) {
                const int64_t ws_hv = (static_cast<int64_t>(_water_surface[i]) * _voxel_elev_scale_fixed) / half_vh_fixed;
                h_des = std::max(h_des, ws_hv);
            }
            if (has_wd && _water_depth[i] > 0) {
                const int64_t wd_hv = (static_cast<int64_t>(_water_depth[i]) * _voxel_elev_scale_fixed) / half_vh_fixed;
                h_des = std::max(h_des, bed_fixed + wd_hv);
            }

            bool has_dry = false;
            const int32_t min_dry = min_dry_neighbor_hg(x, y, w, h, _elevation, _voxel_water_ground_y, is_inland_wet, has_dry);
            if (has_dry) {
                const int64_t bcap = (static_cast<int64_t>(min_dry) << 16) - (ONE / 4);
                has_bank_cap[i] = 1;
                bank_cap_head[i] = bcap;
                h_des = std::min(h_des, bcap);
            }

            target_head[i] = std::clamp(h_des, min_h, max_h);
        }
    }

    // Pass A: Prevent deeper mid-channel tiles from mounding above adjacent shallower channel/bank sills,
    // and level connected lakes to a flat surface below their bank sill.
    std::deque<size_t> relax_q;
    std::vector<uint8_t> in_relax(total, 0);
    for (size_t i = 0; i < total; ++i) {
        if (is_inland_wet[i]) {
            in_relax[i] = 1;
            relax_q.push_back(i);
        }
    }
    while (!relax_q.empty()) {
        const size_t cur = relax_q.front();
        relax_q.pop_front();
        in_relax[cur] = 0;

        const int32_t gx = static_cast<int32_t>(cur % w);
        const int32_t gy = static_cast<int32_t>(cur / w);
        const int32_t cur_hg = _voxel_water_ground_y[cur];
        const int64_t cur_head = target_head[cur];
        const bool cur_lake = (has_lakes && _lakes[cur] > 0);

        auto relax_mid = [&](size_t ni) {
            if (!is_inland_wet[ni]) return;
            const int32_t nhg = _voxel_water_ground_y[ni];
            const bool both_lake = cur_lake && (has_lakes && _lakes[ni] > 0);
            if (nhg < cur_hg || both_lake) {
                const int64_t min_h = (static_cast<int64_t>(nhg) << 16) + BASELINE_CHANNEL_VOL;
                const int64_t clamped = std::max(min_h, cur_head);
                if (clamped < target_head[ni]) {
                    target_head[ni] = clamped;
                    if (!in_relax[ni]) {
                        in_relax[ni] = 1;
                        relax_q.push_back(ni);
                    }
                }
            }
        };
        if (gx > 0) relax_mid(cur - 1);
        if (gx + 1 < w) relax_mid(cur + 1);
        if (gy > 0) relax_mid(cur - w);
        if (gy + 1 < h) relax_mid(cur + w);
    }

    // Pass B: Fill local riverbed pits/depressions up to the lowest wet/ocean outlet sill (capped by banks)
    for (size_t i = 0; i < total; ++i) {
        if (is_inland_wet[i]) {
            in_relax[i] = 1;
            relax_q.push_back(i);
        }
    }
    while (!relax_q.empty()) {
        const size_t cur = relax_q.front();
        relax_q.pop_front();
        in_relax[cur] = 0;

        const int32_t gx = static_cast<int32_t>(cur % w);
        const int32_t gy = static_cast<int32_t>(cur / w);
        bool has_wet_nbr = false;
        int64_t min_nbr_head = INT64_MAX;
        auto check_wet_nbr = [&](size_t ni) {
            if (_elevation[ni] <= 0) {
                has_wet_nbr = true;
                min_nbr_head = std::min<int64_t>(min_nbr_head, 0);
            } else if (is_inland_wet[ni]) {
                has_wet_nbr = true;
                min_nbr_head = std::min(min_nbr_head, target_head[ni]);
            }
        };
        if (gx > 0) check_wet_nbr(cur - 1);
        if (gx + 1 < w) check_wet_nbr(cur + 1);
        if (gy > 0) check_wet_nbr(cur - w);
        if (gy + 1 < h) check_wet_nbr(cur + w);

        if (!has_wet_nbr || min_nbr_head <= target_head[cur]) continue;

        const int32_t hg = _voxel_water_ground_y[cur];
        const int64_t max_h = (static_cast<int64_t>(hg) << 16) + MAX_CHANNEL_VOL;
        int64_t filled = std::min(min_nbr_head, max_h);
        if (has_bank_cap[cur]) {
            filled = std::min(filled, bank_cap_head[cur]);
        }
        if (filled > target_head[cur]) {
            target_head[cur] = filled;
            auto wake_r = [&](size_t ni) {
                if (is_inland_wet[ni] && !in_relax[ni]) {
                    in_relax[ni] = 1;
                    relax_q.push_back(ni);
                }
            };
            if (gx > 0) wake_r(cur - 1);
            if (gx + 1 < w) wake_r(cur + 1);
            if (gy > 0) wake_r(cur - w);
            if (gy + 1 < h) wake_r(cur + w);
        }
    }

    for (size_t i = 0; i < total; ++i) {
        if (!is_inland_wet[i]) continue;
        const int32_t hg = _voxel_water_ground_y[i];
        const int64_t raw_vol = target_head[i] - (static_cast<int64_t>(hg) << 16);
        const int32_t vol = static_cast<int32_t>(std::clamp<int64_t>(raw_vol, BASELINE_CHANNEL_VOL, MAX_CHANNEL_VOL));

        _voxel_water_rest_vol[i] = vol;
        _voxel_water_vol[i] = vol;
        // Bypass dirty-chunk marking during init (all chunks already initialized dirty above)
        const int64_t top_fixed = (static_cast<int64_t>(hg) << 16) + vol;
        int32_t wy = static_cast<int32_t>((top_fixed + (ONE >> 1)) >> 16);
        if (wy <= hg) wy = hg + 1;
        int32_t lvl = static_cast<int32_t>((static_cast<int64_t>(vol) * 8 + (ONE >> 1)) / ONE);
        _voxel_water_y[i] = wy;
        _voxel_water_level[i] = static_cast<uint8_t>(std::clamp(lvl, 1, 8));
    }

    // Mark ONLY true headwater springs as active river sources (not every tile of every river)
    const int64_t cs_fixed = (_cell_size_fixed > 0) ? _cell_size_fixed : (2 * ONE);
    auto wake_cell = [&](size_t idx) {
        if (!_voxel_water_queued[idx]) {
            _voxel_water_queued[idx] = 1;
            _voxel_water_active.push_back(idx);
        }
    };

    for (const auto& r : _parametric_rivers.reaches) {
        if (r.is_dry || !r.upstream_reach_ids.empty() || r.waypoints.empty()) continue;
        const int32_t sx = std::clamp(static_cast<int32_t>(r.waypoints[0].x / cs_fixed), 0, w - 1);
        const int32_t sy = std::clamp(static_cast<int32_t>(r.waypoints[0].y / cs_fixed), 0, h - 1);

        size_t spring_idx = static_cast<size_t>(sy) * w + sx;
        if (!is_inland_wet[spring_idx]) {
            bool found = false;
            for (int32_t dy = -1; dy <= 1 && !found; ++dy) {
                for (int32_t dx = -1; dx <= 1 && !found; ++dx) {
                    const int32_t nx = sx + dx;
                    const int32_t ny = sy + dy;
                    if (nx >= 0 && nx < w && ny >= 0 && ny < h) {
                        const size_t ni = static_cast<size_t>(ny) * w + nx;
                        if (is_inland_wet[ni]) {
                            spring_idx = ni;
                            found = true;
                        }
                    }
                }
            }
            if (!found) continue;
        }

        _voxel_water_source[spring_idx] = 1;
        wake_cell(spring_idx);
        const int32_t sgx = static_cast<int32_t>(spring_idx % w);
        const int32_t sgy = static_cast<int32_t>(spring_idx / w);
        if (sgx > 0) wake_cell(spring_idx - 1);
        if (sgx + 1 < w) wake_cell(spring_idx + 1);
        if (sgy > 0) wake_cell(spring_idx - w);
        if (sgy + 1 < h) wake_cell(spring_idx + w);
    }
}

void SimWorld::place_voxel_water(int32_t gx, int32_t gy, bool is_source) {
    if (gx < 0 || gx >= _map_width || gy < 0 || gy >= _map_height) return;
    const size_t total = static_cast<size_t>(_map_width) * static_cast<size_t>(_map_height);
    if (_voxel_water_vol.size() != total || _elevation.size() != total) return;

    const size_t i = static_cast<size_t>(gy) * _map_width + gx;
    const int64_t half_vh_fixed = std::max<int64_t>(1, _voxel_height_fixed >> 1);
    const int32_t hg = quantize_half_voxel(_elevation[i], _voxel_elev_scale_fixed, half_vh_fixed);
    _voxel_water_ground_y[i] = hg;

    if (is_source) {
        _voxel_water_source[i] = 1;
        if (_voxel_water_vol[i] < ONE) _voxel_water_vol[i] = ONE;
    } else {
        _voxel_water_vol[i] += ONE;
    }
    sync_voxel_water_visual(
        i, hg, _voxel_water_vol[i],
        _voxel_water_y, _voxel_water_level,
        _voxel_water_dirty_chunks, _map_width, _map_height, VOXEL_WATER_CHUNK_SIZE);

    auto wake = [&](size_t idx) {
        if (!_voxel_water_queued[idx]) {
            _voxel_water_queued[idx] = 1;
            _voxel_water_active.push_back(idx);
        }
    };
    wake(i);
    if (gx > 0) wake(i - 1);
    if (gx + 1 < _map_width) wake(i + 1);
    if (gy > 0) wake(i - _map_width);
    if (gy + 1 < _map_height) wake(i + _map_width);
}

void SimWorld::remove_voxel_water(int32_t gx, int32_t gy) {
    if (gx < 0 || gx >= _map_width || gy < 0 || gy >= _map_height) return;
    const size_t total = static_cast<size_t>(_map_width) * static_cast<size_t>(_map_height);
    if (_voxel_water_vol.size() != total) return;

    const size_t i = static_cast<size_t>(gy) * _map_width + gx;
    _voxel_water_source[i] = 0;
    _voxel_water_vol[i] = 0;
    _voxel_water_level[i] = 0;
    _voxel_water_y[i] = 0;
    mark_water_chunk_dirty(_voxel_water_dirty_chunks, gx, gy, _map_width, _map_height, VOXEL_WATER_CHUNK_SIZE);

    auto wake = [&](size_t idx) {
        if (!_voxel_water_queued[idx]) {
            _voxel_water_queued[idx] = 1;
            _voxel_water_active.push_back(idx);
        }
    };
    wake(i);
    if (gx > 0) wake(i - 1);
    if (gx + 1 < _map_width) wake(i + 1);
    if (gy > 0) wake(i - _map_width);
    if (gy + 1 < _map_height) wake(i + _map_width);
}

bool SimWorld::tick_voxel_water(int32_t max_updates) {
    if (_voxel_water_active.empty() || _map_width <= 1 || _map_height <= 1) return false;
    const int32_t w = _map_width;
    const int32_t h = _map_height;
    const size_t total = static_cast<size_t>(w) * static_cast<size_t>(h);
    if (_voxel_water_vol.size() != total || _voxel_water_ground_y.size() != total || _elevation.size() != total) {
        return false;
    }

    static constexpr int64_t MIN_HEAD_DIFF = 256; // ~1/256 half-voxel equilibrium threshold
    static constexpr int32_t BASELINE_CHANNEL_VOL = (ONE * 3) / 4;
    const size_t count = std::min(_voxel_water_active.size(), static_cast<size_t>(std::max<int32_t>(1, max_updates)));
    std::vector<size_t> wave;
    wave.reserve(count);
    for (size_t k = 0; k < count; ++k) {
        const size_t idx = _voxel_water_active.front();
        _voxel_water_active.pop_front();
        _voxel_water_queued[idx] = 0;
        wave.push_back(idx);
    }

    auto wake = [&](size_t idx) {
        if (!_voxel_water_queued[idx]) {
            _voxel_water_queued[idx] = 1;
            _voxel_water_active.push_back(idx);
        }
    };
    auto wake_nbrs = [&](size_t idx) {
        const int32_t gx = static_cast<int32_t>(idx % w);
        const int32_t gy = static_cast<int32_t>(idx / w);
        if (gx > 0) wake(idx - 1);
        if (gx + 1 < w) wake(idx + 1);
        if (gy > 0) wake(idx - w);
        if (gy + 1 < h) wake(idx + w);
    };

    const bool has_rivers = (_rivers.size() == total);
    const bool has_lakes = (_lakes.size() == total);
    const bool has_flow = (_flow_targets.size() == total);
    const int64_t half_vh_fixed = std::max<int64_t>(1, _voxel_height_fixed >> 1);
    static constexpr int32_t MAX_CHANNEL_VOL = 8 * ONE;
    static constexpr int32_t Q_DAM_INFLOW = ONE / 8;

    bool any_changed = false;
    for (size_t i : wave) {
        const int32_t hg = _voxel_water_ground_y[i];
        const bool is_ocean = (_elevation[i] <= 0);
        const bool is_river = (!is_ocean && has_rivers && _rivers[i] > 0);
        const bool is_lake = (!is_ocean && has_lakes && _lakes[i] > 0);
        const bool is_channel = (is_river || is_lake);
        const uint8_t src_hv = _voxel_water_source[i];
        const bool is_natural_spring = (is_river && src_hv == 1);
        const int32_t rest_i = (i < _voxel_water_rest_vol.size() && _voxel_water_rest_vol[i] > 0)
            ? _voxel_water_rest_vol[i]
            : BASELINE_CHANNEL_VOL;

        if (is_ocean) {
            _voxel_water_vol[i] = (hg < 0) ? (-hg) * ONE : 0;
        } else if (src_hv > 0) {
            const int32_t min_src_vol = is_natural_spring ? rest_i : (static_cast<int32_t>(src_hv) * ONE);
            if (_voxel_water_vol[i] < min_src_vol) {
                _voxel_water_vol[i] = min_src_vol;
                if (sync_voxel_water_visual(
                        i, hg, _voxel_water_vol[i],
                        _voxel_water_y, _voxel_water_level,
                        _voxel_water_dirty_chunks, w, h, VOXEL_WATER_CHUNK_SIZE)) {
                    any_changed = true;
                }
            }
        }

        const int32_t vol_i = _voxel_water_vol[i];
        if (vol_i <= 0) continue;

        const int64_t head_i = (static_cast<int64_t>(hg) << 16) + vol_i;
        const int32_t gx = static_cast<int32_t>(i % w);
        const int32_t gy = static_cast<int32_t>(i / w);
        const int64_t excess = is_channel ? std::max<int64_t>(0, static_cast<int64_t>(vol_i) - rest_i) : 0;

        size_t nbrs[4];
        int32_t nbr_hg[4];
        int64_t diffs[4];
        int64_t caps[4];
        int32_t lower_count = 0;
        int64_t max_diff = 0;
        int64_t sum_diff = 0;
        bool has_breach = false;
        bool has_depleted = false;

        auto check_nbr = [&](size_t ni) {
            int32_t nhg = _voxel_water_ground_y[ni];
            const bool n_ocean = (_elevation[ni] <= 0);
            if (is_ocean && n_ocean) return;
            if (!_voxel_overrides.empty()) {
                const int32_t nx = static_cast<int32_t>(ni % w);
                const int32_t ny = static_cast<int32_t>(ni / w);
                const int32_t z_entry = hg + 1;
                if (nhg > hg && get_voxel(nx, ny, z_entry) == static_cast<uint8_t>(VoxelBlock::AIR)) {
                    // Open tunnel/cave dug through a higher ridge at incoming water level
                    int32_t floor_z = z_entry;
                    while (floor_z > VOXEL_MIN_Z && get_voxel(nx, ny, floor_z) == static_cast<uint8_t>(VoxelBlock::AIR)) {
                        floor_z--;
                    }
                    nhg = floor_z;
                } else if (is_solid_voxel_override_at(_voxel_overrides, nx, ny, std::max(hg, nhg) + 1)) {
                    return;
                }
            }
            const int64_t head_n = (static_cast<int64_t>(nhg) << 16) + _voxel_water_vol[ni];
            const int64_t diff = head_i - head_n;
            const bool n_channel = is_channel && !n_ocean && ((has_rivers && _rivers[ni] > 0) || (has_lakes && _lakes[ni] > 0));
            const int32_t rest_n = (ni < _voxel_water_rest_vol.size() && _voxel_water_rest_vol[ni] > 0)
                ? _voxel_water_rest_vol[ni]
                : BASELINE_CHANNEL_VOL;
            const bool n_depleted_channel = (n_channel && _voxel_water_vol[ni] < rest_n);
            if (diff < (n_depleted_channel ? 1 : MIN_HEAD_DIFF)) return;

            int64_t cap = INT64_MAX;
            if (is_channel) {
                if (!n_ocean && !n_channel) {
                    has_breach = true;
                } else if (n_depleted_channel) {
                    has_depleted = true;
                    cap = excess + static_cast<int64_t>(rest_n - _voxel_water_vol[ni]);
                } else {
                    if (excess <= 0) return;
                    cap = excess;
                }
            }

            nbrs[lower_count] = ni;
            nbr_hg[lower_count] = nhg;
            diffs[lower_count] = diff;
            caps[lower_count] = cap;
            lower_count++;
            if (diff > max_diff) max_diff = diff;
            sum_diff += diff;
        };

        if (gx > 0) check_nbr(i - 1);
        if (gx + 1 < w) check_nbr(i + 1);
        if (gy > 0) check_nbr(i - w);
        if (gy + 1 < h) check_nbr(i + w);

        // If a player built a dam downstream of this river cell, back up water dynamically until it spills
        if (lower_count == 0 && is_river && !_voxel_overrides.empty() && has_flow && _flow_targets[i] >= 0) {
            const size_t ft = static_cast<size_t>(_flow_targets[i]);
            if (ft < total) {
                const int32_t base_hg_ft = quantize_half_voxel(_elevation[ft], _voxel_elev_scale_fixed, half_vh_fixed);
                const int32_t rest_ft = (ft < _voxel_water_rest_vol.size() && _voxel_water_rest_vol[ft] > 0)
                    ? _voxel_water_rest_vol[ft]
                    : BASELINE_CHANNEL_VOL;
                const bool ft_blocked =
                    (_voxel_water_ground_y[ft] > base_hg_ft && (static_cast<int64_t>(_voxel_water_ground_y[ft]) << 16) >= head_i) ||
                    is_solid_voxel_override_at(_voxel_overrides, static_cast<int32_t>(ft % w), static_cast<int32_t>(ft / w), hg + 1);
                const bool ft_pooled = (_voxel_water_vol[ft] > rest_ft + (ONE / 8));
                const int32_t pool_cap = std::min<int32_t>(MAX_CHANNEL_VOL, rest_i + 4 * ONE);
                if ((ft_blocked || ft_pooled) && vol_i < pool_cap) {
                    _voxel_water_vol[i] = std::min<int32_t>(pool_cap, vol_i + Q_DAM_INFLOW);
                    if (sync_voxel_water_visual(
                            i, hg, _voxel_water_vol[i],
                            _voxel_water_y, _voxel_water_level,
                            _voxel_water_dirty_chunks, w, h, VOXEL_WATER_CHUNK_SIZE)) {
                        any_changed = true;
                    }
                    wake(i);
                    wake_nbrs(i);
                }
            }
            continue;
        }

        if (lower_count == 0 || sum_diff <= 0) continue;

        // Transfer at most half the max head difference to guarantee stable pooling without oscillation.
        // Intact channels retain BASELINE_CHANNEL_VOL while draining breaches, refilling depleted channel
        // cells without overshoot, and routing any excess above baseline cleanly downstream.
        int64_t avail_out = vol_i;
        if (is_channel && !has_breach) {
            if (has_depleted) {
                avail_out = is_natural_spring ? static_cast<int64_t>(vol_i) : std::max<int64_t>(excess, vol_i / 2);
            } else {
                avail_out = excess;
            }
        }
        const int64_t step_limit = (has_depleted && !has_breach && max_diff <= MIN_HEAD_DIFF) ? max_diff : (max_diff >> 1);
        const int64_t max_out = std::min<int64_t>(avail_out, step_limit);
        if (max_out <= 0) continue;

        int32_t total_out = 0;
        for (int32_t k = 0; k < lower_count; ++k) {
            const size_t ni = nbrs[k];
            const int64_t raw_flow = (max_out * diffs[k]) / sum_diff;
            const int32_t flow = static_cast<int32_t>(std::min<int64_t>(caps[k], raw_flow));
            if (flow <= 0) continue;

            total_out += flow;
            const int32_t nhg = nbr_hg[k];
            if (nhg < _voxel_water_ground_y[ni]) {
                _voxel_water_ground_y[ni] = nhg;
            }
            const bool n_ocean = (_elevation[ni] <= 0);
            if (!n_ocean) {
                _voxel_water_vol[ni] += flow;
                if (sync_voxel_water_visual(
                        ni, nhg, _voxel_water_vol[ni],
                        _voxel_water_y, _voxel_water_level,
                        _voxel_water_dirty_chunks, w, h, VOXEL_WATER_CHUNK_SIZE)) {
                    any_changed = true;
                }
                wake(ni);
                wake_nbrs(ni);
            }
        }

        if (total_out > 0) {
            if (!is_ocean) {
                int32_t rem = std::max<int32_t>(0, vol_i - total_out);
                if (src_hv > 0) {
                    const int32_t min_src_vol = is_natural_spring ? rest_i : (static_cast<int32_t>(src_hv) * ONE);
                    if (rem < min_src_vol) rem = min_src_vol;
                }
                _voxel_water_vol[i] = rem;
                if (sync_voxel_water_visual(
                        i, hg, _voxel_water_vol[i],
                        _voxel_water_y, _voxel_water_level,
                        _voxel_water_dirty_chunks, w, h, VOXEL_WATER_CHUNK_SIZE)) {
                    any_changed = true;
                }
            }
            wake(i);
            wake_nbrs(i);
        }
    }

    return any_changed;
}

