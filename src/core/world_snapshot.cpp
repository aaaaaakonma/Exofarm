#include "world.h"
#include "item.h"
#include "player.h"
#include <cstring>
#include <algorithm>
#include <iostream>

/**
 * Captures a complete, bit-perfect copy of the current simulation state.
 * Used for rollbacks, state synchronization, and long-term replay storage.
 */
BisectSnapshot SimWorld::snapshot() const {
    BisectSnapshot snap;
    snap.tick = _tick;
    snap.next_id = _next_id;
    snap.shotgun_seed = _shotgun_seed;
    snap.tornado_seed = _tornado_seed;
    snap.crit_seed = _crit_seed;
    
    // Capture ChaosState
    snap.chaos = _entities.get_chaos();

    // Bulk-sync bounds into snapshot (derived from position and radius)
    for (size_t i = 0; i < snap.chaos.size(); ++i) {
        int64_t x = snap.chaos.positions_x[i];
        int64_t y = snap.chaos.positions_y[i];
        int64_t r = snap.chaos.radii[i];
        snap.chaos.tree_min_x[i] = x - r;
        snap.chaos.tree_min_y[i] = y - r;
        snap.chaos.tree_max_x[i] = x + r;
        snap.chaos.tree_max_y[i] = y + r;
        snap.chaos.node_ids[i] = -1;
    }

    snap.heavy_stats = _entities.get_heavy_stats();
    snap.heavy_equip = _entities.get_heavy_equip();
    snap.entity_recycle_bin = _entity_recycle_bin;

    // Map properties for farming game
    snap.map_width = _map_width;
    snap.map_height = _map_height;
    snap.cell_size_fixed = _cell_size_fixed;
    snap.water_table = _water_table;
    snap.aquifers = _aquifers;
    snap.rivers = _rivers;
    snap.voxel_water_level = _voxel_water_level;
    snap.voxel_water_y = _voxel_water_y;
    snap.voxel_water_source = _voxel_water_source;
    snap.voxel_water_vol = _voxel_water_vol;
    snap.voxel_water_rest_vol = _voxel_water_rest_vol;
    snap.voxel_water_ground_y = _voxel_water_ground_y;
    snap.voxel_water_queued = _voxel_water_queued;
    snap.voxel_water_active.assign(_voxel_water_active.begin(), _voxel_water_active.end());
    snap.voxel_water_dirty_chunks = _voxel_water_dirty_chunks;
    snap.voxel_overrides = _voxel_overrides;
    snap.voxel_chunk_has_overrides = _voxel_chunk_has_overrides;
    snap.voxel_terrain_dirty_chunks = _voxel_terrain_dirty_chunks;
    snap.player_inventory = _player_inventory;
    snap.voxel_elev_scale_fixed = _voxel_elev_scale_fixed;
    snap.voxel_height_fixed = _voxel_height_fixed;
    snap.flow_targets = _flow_targets;  // Snapshot fix: was missing
    snap.lakes = _lakes;
    snap.structure_type = _structure_type;
    snap.water_pressure = _water_pressure;
    snap.actuator_activated = _actuator_activated;
    snap.bot_states = _bot_states;
    snap.chunk_tiers = _chunk_tiers;
    snap.weather_state = _weather_state;
    snap.weather_timer = _weather_timer;
    snap.co2_level = _co2_level;
    snap.elevation = _elevation;
    snap.biome = _biome;
    snap.soil_nitrogen = _soil_nitrogen;
    snap.soil_phosphorus = _soil_phosphorus;
    snap.soil_potassium = _soil_potassium;
    snap.soil_calcium = _soil_calcium;
    snap.soil_magnesium = _soil_magnesium;
    snap.soil_sulfur = _soil_sulfur;
    snap.soil_compactness = _soil_compactness;
    snap.crop_type = _crop_type;
    snap.crop_growth = _crop_growth;
    snap.crop_health = _crop_health;
    snap.crop_prefix = _crop_prefix;
    snap.crop_suffix = _crop_suffix;
    snap.crop_implicit = _crop_implicit;
    snap.planted_tile_indices = _planted_tile_indices;
    snap.surface_type = _surface_type;
    snap.mineral_type = _mineral_type;
    snap.starter_spawn_x = _starter_spawn_x;
    snap.starter_spawn_y = _starter_spawn_y;
    snap.starter_pond_volume = _starter_pond_volume;
    snap.starter_pond_max = _starter_pond_max;
    snap.hydraulic_reservoirs = _hydraulic_graph.get_reservoirs();
    snap.hydraulic_river_belts = _hydraulic_graph.get_river_belts();
    snap.pump_extractions.clear();
    for (const auto& kv : _hydraulic_graph.get_pump_extractions()) {
        snap.pump_extractions.push_back(kv);
    }
    std::sort(snap.pump_extractions.begin(), snap.pump_extractions.end(),
              [](const auto& a, const auto& b) { return a.first < b.first; });
    snap.terrain_trees = _terrain_trees;
    snap.terrain_props = _terrain_props;
    snap.time_of_day = _time_of_day;
    snap.power_grid_id = _power_grid_id;
    snap.power_generated = _power_generated;
    snap.power_consumed = _power_consumed;
    snap.power_stored = _power_stored;
    snap.tile_powered = _tile_powered;
    snap.placed_structures = _placed_structures;
    snap.total_power_gen = _total_power_gen;
    snap.total_power_demand = _total_power_demand;
    snap.total_power_stored = _total_power_stored;
    snap.total_power_capacity = _total_power_capacity;
    snap.solar_power_gen = _solar_power_gen;
    snap.hydro_power_gen = _hydro_power_gen;
    snap.wind_power_gen = _wind_power_gen;
    snap.water_stored = _water_stored;

    return snap;
}

/**
 * Restores the simulation to a previously captured snapshot.
 * Rebuilds spatial indices (Tree, WallGrid) to ensure consistency.
 */
void SimWorld::restore(const BisectSnapshot &snap) {
    _tick = snap.tick;
    _next_id = snap.next_id;
    _shotgun_seed = snap.shotgun_seed;
    _tornado_seed = snap.tornado_seed;
    _crit_seed = snap.crit_seed;
    
    _entities.get_heavy_stats() = snap.heavy_stats;
    _entities.get_heavy_equip() = snap.heavy_equip;
    _entities.get_chaos() = snap.chaos;
    _entities.rebuild_id_map();

    _entity_recycle_bin = snap.entity_recycle_bin;

    // Map properties for farming game
    _map_width = snap.map_width;
    _map_height = snap.map_height;
    _cell_size_fixed = snap.cell_size_fixed;
    _water_table = snap.water_table;
    _aquifers = snap.aquifers;
    _rivers = snap.rivers;
    _voxel_water_level = snap.voxel_water_level;
    _voxel_water_y = snap.voxel_water_y;
    _voxel_water_source = snap.voxel_water_source;
    _voxel_water_vol = snap.voxel_water_vol;
    _voxel_water_rest_vol = snap.voxel_water_rest_vol;
    _voxel_water_ground_y = snap.voxel_water_ground_y;
    _voxel_water_queued = snap.voxel_water_queued;
    _voxel_water_active.assign(snap.voxel_water_active.begin(), snap.voxel_water_active.end());
    _voxel_water_dirty_chunks = snap.voxel_water_dirty_chunks;
    _voxel_overrides = snap.voxel_overrides;
    _voxel_chunk_has_overrides = snap.voxel_chunk_has_overrides;
    _voxel_terrain_dirty_chunks = snap.voxel_terrain_dirty_chunks;
    _player_inventory = snap.player_inventory;
    _voxel_elev_scale_fixed = snap.voxel_elev_scale_fixed;
    _voxel_height_fixed = snap.voxel_height_fixed;
    _flow_targets = snap.flow_targets;  // Snapshot fix: was missing
    _lakes = snap.lakes;
    _structure_type = snap.structure_type;
    _water_pressure = snap.water_pressure;
    _actuator_activated = snap.actuator_activated;
    _bot_states = snap.bot_states;
    _chunk_tiers = snap.chunk_tiers;
    _weather_state = snap.weather_state;
    _weather_timer = snap.weather_timer;
    _co2_level = snap.co2_level;
    _elevation = snap.elevation;
    _biome = snap.biome;
    _soil_nitrogen = snap.soil_nitrogen;
    _soil_phosphorus = snap.soil_phosphorus;
    _soil_potassium = snap.soil_potassium;
    _soil_calcium = snap.soil_calcium;
    _soil_magnesium = snap.soil_magnesium;
    _soil_sulfur = snap.soil_sulfur;
    _soil_compactness = snap.soil_compactness;
    _crop_type = snap.crop_type;
    _crop_growth = snap.crop_growth;
    _crop_health = snap.crop_health;
    _crop_prefix = snap.crop_prefix;
    _crop_suffix = snap.crop_suffix;
    _crop_implicit = snap.crop_implicit;
    _planted_tile_indices = snap.planted_tile_indices;
    _surface_type = snap.surface_type;
    _mineral_type = snap.mineral_type;
    _starter_spawn_x = snap.starter_spawn_x;
    _starter_spawn_y = snap.starter_spawn_y;
    _starter_pond_volume = snap.starter_pond_volume;
    _starter_pond_max = snap.starter_pond_max;
    _hydraulic_graph.set_reservoirs(snap.hydraulic_reservoirs);
    _hydraulic_graph.set_river_belts(snap.hydraulic_river_belts);
    if (!snap.pump_extractions.empty()) {
        std::unordered_map<int32_t, int64_t> pe_map;
        for (const auto& kv : snap.pump_extractions) {
            pe_map[kv.first] = kv.second;
        }
        _hydraulic_graph.set_pump_extractions(pe_map);
    } else {
        std::unordered_map<int32_t, int64_t> pe_map;
        for (size_t i = 0; i < _structure_type.size(); ++i) {
            if (_structure_type[i] == (uint8_t)StructureType::PUMP) {
                pe_map[static_cast<int32_t>(i)] = 15LL * ONE / 10;
            }
        }
        _hydraulic_graph.set_pump_extractions(pe_map);
    }

    _terrain_trees = snap.terrain_trees;
    _terrain_props = snap.terrain_props;
    _time_of_day = snap.time_of_day;
    _power_grid_id = snap.power_grid_id;
    _power_generated = snap.power_generated;
    _power_consumed = snap.power_consumed;
    _power_stored = snap.power_stored;
    _tile_powered = snap.tile_powered;
    _placed_structures = snap.placed_structures;
    _total_power_gen = snap.total_power_gen;
    _total_power_demand = snap.total_power_demand;
    _total_power_stored = snap.total_power_stored;
    _total_power_capacity = snap.total_power_capacity;
    _solar_power_gen = snap.solar_power_gen;
    _hydro_power_gen = snap.hydro_power_gen;
    _wind_power_gen = snap.wind_power_gen;
    _water_stored = snap.water_stored;
    int32_t chunk_w = (_map_width + CHUNK_SIZE - 1) / CHUNK_SIZE;
    int32_t chunk_h = (_map_height + CHUNK_SIZE - 1) / CHUNK_SIZE;
    _chunk_trees.assign((size_t)chunk_w * chunk_h, {});
    for (size_t i = 0; i < _terrain_trees.size(); ++i) {
        const auto& t = _terrain_trees[i];
        if (t.is_alive()) {
            if (t.chunk_x >= 0 && t.chunk_x < chunk_w && t.chunk_y >= 0 && t.chunk_y < chunk_h) {
                _chunk_trees[t.chunk_y * chunk_w + t.chunk_x].push_back(static_cast<uint32_t>(i));
            }
        }
    }
    _chunk_props.assign((size_t)chunk_w * chunk_h, {});
    for (size_t i = 0; i < _terrain_props.size(); ++i) {
        const auto& p = _terrain_props[i];
        if (p.is_alive()) {
            if (p.chunk_x >= 0 && p.chunk_x < chunk_w && p.chunk_y >= 0 && p.chunk_y < chunk_h) {
                _chunk_props[p.chunk_y * chunk_w + p.chunk_x].push_back(static_cast<uint32_t>(i));
            }
        }
    }
    
    // Geometry Rebuild
    
    // Rebuild Entity Grid using entity positions
    auto& chaos = _entities.get_chaos();
    for (size_t i = 0; i < chaos.size(); ++i) {
        if (!(chaos.flags[i] & (uint8_t)EntityFlags::DEAD)) {
        }
        chaos.node_ids[i] = -1;
    }
}

/**
 * Generates a 64-bit FNV-1a hash of the entire simulation state.
 * This "fingerprint" is used by the server to verify that the client's 
 * simulation results match the server's authoritative replay.
 */
uint64_t SimWorld::get_state_hash() const {
    uint64_t hash = 14695981039346656037ULL; // FNV offset basis
    auto hash_combine = [&hash](const void* data, size_t len) {
        const uint8_t* ptr = static_cast<const uint8_t*>(data);
        for (size_t i = 0; i < len; ++i) {
            hash ^= ptr[i];
            hash *= 1099511628211ULL; // FNV prime
        }
    };
    
    // Hash core counters
    hash_combine(&_tick, sizeof(_tick));
    hash_combine(&_next_id, sizeof(_next_id));
    hash_combine(&_shotgun_seed, sizeof(_shotgun_seed));
    hash_combine(&_tornado_seed, sizeof(_tornado_seed));
    hash_combine(&_crit_seed, sizeof(_crit_seed));

    // Helper to hash vectors of POD data
    auto hash_vec = [&hash_combine](const auto& vec) {
        if (!vec.empty()) {
            hash_combine(vec.data(), vec.size() * sizeof(vec[0]));
        }
    };

    // Hash the entire SoA ChaosState
    const ChaosState& chaos = _entities.get_chaos();
    hash_vec(chaos.dense_ids);
    // node_ids is excluded (internal handles that vary after restore rebuild)
    hash_vec(chaos.positions_x);
    hash_vec(chaos.positions_y);
    hash_vec(chaos.velocities_x);
    hash_vec(chaos.velocities_y);
    hash_vec(chaos.radii);
    hash_vec(chaos.frictions);
    hash_vec(chaos.healths);
    hash_vec(chaos.pierces);
    hash_vec(chaos.types);
    hash_vec(chaos.tags);
    hash_vec(chaos.flags);
    
    // Hash new Tree Preservation fields
    hash_vec(chaos.tree_min_x);
    hash_vec(chaos.tree_min_y);
    hash_vec(chaos.tree_max_x);
    hash_vec(chaos.tree_max_y);
    
    // Hash heavy data and geometry
    hash_vec(_entities.get_heavy_stats());
    hash_vec(_entities.get_heavy_equip());
    hash_vec(_entity_recycle_bin);

    // Hash map properties for farming game
    hash_combine(&_map_width, sizeof(_map_width));
    hash_combine(&_map_height, sizeof(_map_height));
    hash_combine(&_cell_size_fixed, sizeof(_cell_size_fixed));
    hash_vec(_water_table);
    hash_vec(_aquifers);
    hash_vec(_rivers);
    hash_vec(_voxel_water_level);
    hash_vec(_voxel_water_y);
    hash_vec(_voxel_water_source);
    hash_vec(_voxel_water_vol);
    hash_vec(_voxel_water_rest_vol);
    hash_vec(_voxel_water_ground_y);
    hash_vec(_voxel_water_queued);
    for (size_t idx : _voxel_water_active) {
        hash_combine(&idx, sizeof(idx));
    }
    hash_vec(_voxel_water_dirty_chunks);
    for (const auto& kv : _voxel_overrides) {
        hash_combine(&kv.first, sizeof(kv.first));
        hash_combine(&kv.second, sizeof(kv.second));
    }
    hash_vec(_voxel_chunk_has_overrides);
    hash_vec(_voxel_terrain_dirty_chunks);
    hash_combine(&_player_inventory, sizeof(_player_inventory));
    hash_combine(&_voxel_elev_scale_fixed, sizeof(_voxel_elev_scale_fixed));
    hash_combine(&_voxel_height_fixed, sizeof(_voxel_height_fixed));
    hash_vec(_flow_targets);  // Snapshot fix: include in determinism hash
    hash_vec(_lakes);
    hash_vec(_structure_type);
    hash_vec(_water_pressure);
    hash_vec(_actuator_activated);
    hash_combine(&_time_of_day, sizeof(_time_of_day));
    hash_vec(_power_grid_id);
    hash_vec(_power_generated);
    hash_vec(_power_consumed);
    hash_vec(_power_stored);
    hash_vec(_tile_powered);
    hash_vec(_placed_structures);
    hash_combine(&_total_power_gen, sizeof(_total_power_gen));
    hash_combine(&_total_power_demand, sizeof(_total_power_demand));
    hash_combine(&_total_power_stored, sizeof(_total_power_stored));
    hash_combine(&_total_power_capacity, sizeof(_total_power_capacity));
    hash_combine(&_solar_power_gen, sizeof(_solar_power_gen));
    hash_combine(&_hydro_power_gen, sizeof(_hydro_power_gen));
    for (const auto& b : _bot_states) {
        hash_combine(&b.entity_id, sizeof(b.entity_id));
        hash_combine(&b.bot_type, sizeof(b.bot_type));
        hash_combine(&b.current_job, sizeof(b.current_job));
        hash_combine(&b.target_x, sizeof(b.target_x));
        hash_combine(&b.target_y, sizeof(b.target_y));
        hash_combine(&b.seed_type, sizeof(b.seed_type));
        hash_combine(b.registers, sizeof(b.registers));
        hash_combine(b.program, sizeof(b.program));
        hash_combine(&b.program_size, sizeof(b.program_size));
        hash_combine(&b.pc, sizeof(b.pc));
        hash_combine(&b.cmp_result, sizeof(b.cmp_result));
        hash_combine(&b.sensor_x, sizeof(b.sensor_x));
        hash_combine(&b.sensor_y, sizeof(b.sensor_y));
        hash_combine(&b.actuator_x, sizeof(b.actuator_x));
        hash_combine(&b.actuator_y, sizeof(b.actuator_y));
    }
    hash_vec(_chunk_tiers);
    hash_combine(&_weather_state, sizeof(_weather_state));
    hash_combine(&_weather_timer, sizeof(_weather_timer));
    hash_combine(&_co2_level, sizeof(_co2_level));
    hash_vec(_elevation);
    hash_vec(_biome);
    hash_vec(_soil_nitrogen);
    hash_vec(_soil_phosphorus);
    hash_vec(_soil_potassium);
    hash_vec(_soil_calcium);
    hash_vec(_soil_magnesium);
    hash_vec(_soil_sulfur);
    hash_vec(_soil_compactness);
    hash_vec(_crop_type);
    hash_vec(_crop_growth);
    hash_vec(_crop_health);
    hash_vec(_crop_prefix);
    hash_vec(_crop_suffix);
    hash_vec(_crop_implicit);
    hash_vec(_planted_tile_indices);
    hash_vec(_surface_type);
    hash_vec(_mineral_type);
    hash_combine(&_starter_spawn_x, sizeof(_starter_spawn_x));
    hash_combine(&_starter_spawn_y, sizeof(_starter_spawn_y));
    hash_combine(&_starter_pond_volume, sizeof(_starter_pond_volume));
    hash_combine(&_starter_pond_max, sizeof(_starter_pond_max));
    for (const auto& r : _hydraulic_graph.get_reservoirs()) {
        hash_combine(&r.id, sizeof(r.id));
        hash_combine(&r.current_volume, sizeof(r.current_volume));
        hash_combine(&r.max_capacity, sizeof(r.max_capacity));
        hash_combine(&r.water_level, sizeof(r.water_level));
        hash_combine(&r.tile_count, sizeof(r.tile_count));
        hash_combine(&r.inflow_rate, sizeof(r.inflow_rate));
        hash_combine(&r.outflow_rate, sizeof(r.outflow_rate));
        hash_combine(&r.extraction_rate, sizeof(r.extraction_rate));
        hash_combine(&r.seepage_rate, sizeof(r.seepage_rate));
        hash_combine(&r.is_infinite, sizeof(r.is_infinite));
        hash_combine(&r.is_dry, sizeof(r.is_dry));
        hash_vec(r.tile_indices);
    }
    for (const auto& b : _hydraulic_graph.get_river_belts()) {
        hash_combine(&b.id, sizeof(b.id));
        hash_combine(&b.from_node, sizeof(b.from_node));
        hash_combine(&b.to_node, sizeof(b.to_node));
        hash_combine(&b.upstream_belt_id, sizeof(b.upstream_belt_id));
        hash_combine(&b.downstream_belt_id, sizeof(b.downstream_belt_id));
        hash_combine(&b.tile_count, sizeof(b.tile_count));
        hash_combine(&b.max_rate, sizeof(b.max_rate));
        hash_combine(&b.pump_rate, sizeof(b.pump_rate));
        hash_combine(&b.flow_rate, sizeof(b.flow_rate));
        hash_combine(&b.water_level, sizeof(b.water_level));
        hash_combine(&b.is_dry, sizeof(b.is_dry));
        hash_vec(b.tile_indices);
    }
    
    for (const auto& t : _terrain_trees) {
        hash_combine(&t.id, sizeof(t.id));
        hash_combine(&t.flags, sizeof(t.flags));
        hash_combine(&t.health, sizeof(t.health));
    }
    for (const auto& p : _terrain_props) {
        hash_combine(&p.id, sizeof(p.id));
        hash_combine(&p.flags, sizeof(p.flags));
        hash_combine(&p.health, sizeof(p.health));
    }

    const auto& p_map = _hydraulic_graph.get_pump_extractions();
    if (!p_map.empty()) {
        std::vector<std::pair<int32_t, int64_t>> sorted_pumps(p_map.begin(), p_map.end());
        std::sort(sorted_pumps.begin(), sorted_pumps.end());
        for (const auto& p : sorted_pumps) {
            hash_combine(&p.first, sizeof(p.first));
            hash_combine(&p.second, sizeof(p.second));
        }
    }
    
    return hash;
}

std::vector<uint8_t> SimWorld::serialize_snapshot(const BisectSnapshot &snap) {
    std::vector<uint8_t> buffer;
    auto write_vec = [&](const auto& vec) {
        uint32_t size = (uint32_t)vec.size();
        buffer.insert(buffer.end(), reinterpret_cast<const uint8_t*>(&size), reinterpret_cast<const uint8_t*>(&size) + sizeof(uint32_t));
        if (size > 0) {
            buffer.insert(buffer.end(), reinterpret_cast<const uint8_t*>(vec.data()), reinterpret_cast<const uint8_t*>(vec.data()) + size * sizeof(vec[0]));
        }
    };

    // Serialize Header
    buffer.insert(buffer.end(), reinterpret_cast<const uint8_t*>(&snap.tick), reinterpret_cast<const uint8_t*>(&snap.tick) + sizeof(uint32_t));
    buffer.insert(buffer.end(), reinterpret_cast<const uint8_t*>(&snap.next_id), reinterpret_cast<const uint8_t*>(&snap.next_id) + sizeof(EntityID));
    buffer.insert(buffer.end(), reinterpret_cast<const uint8_t*>(&snap.shotgun_seed), reinterpret_cast<const uint8_t*>(&snap.shotgun_seed) + sizeof(uint64_t));
    buffer.insert(buffer.end(), reinterpret_cast<const uint8_t*>(&snap.tornado_seed), reinterpret_cast<const uint8_t*>(&snap.tornado_seed) + sizeof(uint64_t));
    buffer.insert(buffer.end(), reinterpret_cast<const uint8_t*>(&snap.crit_seed), reinterpret_cast<const uint8_t*>(&snap.crit_seed) + sizeof(uint64_t));

    // Serialize Vectors
    write_vec(snap.chaos.dense_ids);
    write_vec(snap.chaos.node_ids);
    write_vec(snap.chaos.tree_min_x);
    write_vec(snap.chaos.tree_min_y);
    write_vec(snap.chaos.tree_max_x);
    write_vec(snap.chaos.tree_max_y);
    write_vec(snap.chaos.positions_x);
    write_vec(snap.chaos.positions_y);
    write_vec(snap.chaos.velocities_x);
    write_vec(snap.chaos.velocities_y);
    write_vec(snap.chaos.radii);
    write_vec(snap.chaos.frictions);
    write_vec(snap.chaos.healths);
    write_vec(snap.chaos.pierces);
    write_vec(snap.chaos.types);
    write_vec(snap.chaos.tags);
    write_vec(snap.chaos.flags);
    write_vec(snap.heavy_stats);
    write_vec(snap.heavy_equip);
    write_vec(snap.entity_recycle_bin);

    // Map properties for farming game
    buffer.insert(buffer.end(), reinterpret_cast<const uint8_t*>(&snap.map_width), reinterpret_cast<const uint8_t*>(&snap.map_width) + sizeof(int32_t));
    buffer.insert(buffer.end(), reinterpret_cast<const uint8_t*>(&snap.map_height), reinterpret_cast<const uint8_t*>(&snap.map_height) + sizeof(int32_t));
    buffer.insert(buffer.end(), reinterpret_cast<const uint8_t*>(&snap.cell_size_fixed), reinterpret_cast<const uint8_t*>(&snap.cell_size_fixed) + sizeof(int64_t));
    write_vec(snap.water_table);
    write_vec(snap.aquifers);
    write_vec(snap.rivers);
    write_vec(snap.flow_targets);  // Snapshot fix: was missing
    write_vec(snap.lakes);
    write_vec(snap.structure_type);
    write_vec(snap.water_pressure);
    write_vec(snap.actuator_activated);
    write_vec(snap.bot_states);
    write_vec(snap.chunk_tiers);
    write_vec(snap.soil_nitrogen);
    write_vec(snap.soil_phosphorus);
    write_vec(snap.soil_potassium);
    write_vec(snap.soil_calcium);
    write_vec(snap.soil_magnesium);
    write_vec(snap.soil_sulfur);
    write_vec(snap.soil_compactness);
    write_vec(snap.crop_type);
    write_vec(snap.crop_growth);
    write_vec(snap.crop_health);
    write_vec(snap.crop_prefix);
    write_vec(snap.crop_suffix);
    write_vec(snap.crop_implicit);
    write_vec(snap.planted_tile_indices);
    
    buffer.insert(buffer.end(), reinterpret_cast<const uint8_t*>(&snap.weather_state), reinterpret_cast<const uint8_t*>(&snap.weather_state) + sizeof(uint8_t));
    buffer.insert(buffer.end(), reinterpret_cast<const uint8_t*>(&snap.weather_timer), reinterpret_cast<const uint8_t*>(&snap.weather_timer) + sizeof(int32_t));
    buffer.insert(buffer.end(), reinterpret_cast<const uint8_t*>(&snap.co2_level), reinterpret_cast<const uint8_t*>(&snap.co2_level) + sizeof(int32_t));
    write_vec(snap.elevation);
    write_vec(snap.biome);
    write_vec(snap.surface_type);
    write_vec(snap.mineral_type);
    buffer.insert(buffer.end(), reinterpret_cast<const uint8_t*>(&snap.starter_spawn_x), reinterpret_cast<const uint8_t*>(&snap.starter_spawn_x) + sizeof(int32_t));
    buffer.insert(buffer.end(), reinterpret_cast<const uint8_t*>(&snap.starter_spawn_y), reinterpret_cast<const uint8_t*>(&snap.starter_spawn_y) + sizeof(int32_t));
    buffer.insert(buffer.end(), reinterpret_cast<const uint8_t*>(&snap.starter_pond_volume), reinterpret_cast<const uint8_t*>(&snap.starter_pond_volume) + sizeof(int64_t));
    buffer.insert(buffer.end(), reinterpret_cast<const uint8_t*>(&snap.starter_pond_max), reinterpret_cast<const uint8_t*>(&snap.starter_pond_max) + sizeof(int64_t));
    
    // Hydraulic Reservoirs
    uint32_t num_res = (uint32_t)snap.hydraulic_reservoirs.size();
    buffer.insert(buffer.end(), reinterpret_cast<const uint8_t*>(&num_res), reinterpret_cast<const uint8_t*>(&num_res) + sizeof(uint32_t));
    for (const auto& r : snap.hydraulic_reservoirs) {
        buffer.insert(buffer.end(), reinterpret_cast<const uint8_t*>(&r.id), reinterpret_cast<const uint8_t*>(&r.id) + sizeof(uint32_t));
        buffer.insert(buffer.end(), reinterpret_cast<const uint8_t*>(&r.current_volume), reinterpret_cast<const uint8_t*>(&r.current_volume) + sizeof(int64_t));
        buffer.insert(buffer.end(), reinterpret_cast<const uint8_t*>(&r.max_capacity), reinterpret_cast<const uint8_t*>(&r.max_capacity) + sizeof(int64_t));
        buffer.insert(buffer.end(), reinterpret_cast<const uint8_t*>(&r.water_level), reinterpret_cast<const uint8_t*>(&r.water_level) + sizeof(int64_t));
        buffer.insert(buffer.end(), reinterpret_cast<const uint8_t*>(&r.tile_count), reinterpret_cast<const uint8_t*>(&r.tile_count) + sizeof(int32_t));
        buffer.insert(buffer.end(), reinterpret_cast<const uint8_t*>(&r.inflow_rate), reinterpret_cast<const uint8_t*>(&r.inflow_rate) + sizeof(int64_t));
        buffer.insert(buffer.end(), reinterpret_cast<const uint8_t*>(&r.outflow_rate), reinterpret_cast<const uint8_t*>(&r.outflow_rate) + sizeof(int64_t));
        buffer.insert(buffer.end(), reinterpret_cast<const uint8_t*>(&r.extraction_rate), reinterpret_cast<const uint8_t*>(&r.extraction_rate) + sizeof(int64_t));
        buffer.insert(buffer.end(), reinterpret_cast<const uint8_t*>(&r.seepage_rate), reinterpret_cast<const uint8_t*>(&r.seepage_rate) + sizeof(int64_t));
        buffer.insert(buffer.end(), reinterpret_cast<const uint8_t*>(&r.is_infinite), reinterpret_cast<const uint8_t*>(&r.is_infinite) + sizeof(bool));
        buffer.insert(buffer.end(), reinterpret_cast<const uint8_t*>(&r.is_dry), reinterpret_cast<const uint8_t*>(&r.is_dry) + sizeof(bool));
        write_vec(r.tile_indices);
    }
    
    // Hydraulic River Belts
    uint32_t num_belts = (uint32_t)snap.hydraulic_river_belts.size();
    buffer.insert(buffer.end(), reinterpret_cast<const uint8_t*>(&num_belts), reinterpret_cast<const uint8_t*>(&num_belts) + sizeof(uint32_t));
    for (const auto& b : snap.hydraulic_river_belts) {
        buffer.insert(buffer.end(), reinterpret_cast<const uint8_t*>(&b.id), reinterpret_cast<const uint8_t*>(&b.id) + sizeof(uint32_t));
        buffer.insert(buffer.end(), reinterpret_cast<const uint8_t*>(&b.from_node), reinterpret_cast<const uint8_t*>(&b.from_node) + sizeof(uint32_t));
        buffer.insert(buffer.end(), reinterpret_cast<const uint8_t*>(&b.to_node), reinterpret_cast<const uint8_t*>(&b.to_node) + sizeof(uint32_t));
        buffer.insert(buffer.end(), reinterpret_cast<const uint8_t*>(&b.upstream_belt_id), reinterpret_cast<const uint8_t*>(&b.upstream_belt_id) + sizeof(uint32_t));
        buffer.insert(buffer.end(), reinterpret_cast<const uint8_t*>(&b.downstream_belt_id), reinterpret_cast<const uint8_t*>(&b.downstream_belt_id) + sizeof(uint32_t));
        buffer.insert(buffer.end(), reinterpret_cast<const uint8_t*>(&b.tile_count), reinterpret_cast<const uint8_t*>(&b.tile_count) + sizeof(int32_t));
        buffer.insert(buffer.end(), reinterpret_cast<const uint8_t*>(&b.max_rate), reinterpret_cast<const uint8_t*>(&b.max_rate) + sizeof(int64_t));
        buffer.insert(buffer.end(), reinterpret_cast<const uint8_t*>(&b.pump_rate), reinterpret_cast<const uint8_t*>(&b.pump_rate) + sizeof(int64_t));
        buffer.insert(buffer.end(), reinterpret_cast<const uint8_t*>(&b.flow_rate), reinterpret_cast<const uint8_t*>(&b.flow_rate) + sizeof(int64_t));
        buffer.insert(buffer.end(), reinterpret_cast<const uint8_t*>(&b.water_level), reinterpret_cast<const uint8_t*>(&b.water_level) + sizeof(int64_t));
        buffer.insert(buffer.end(), reinterpret_cast<const uint8_t*>(&b.is_dry), reinterpret_cast<const uint8_t*>(&b.is_dry) + sizeof(bool));
        write_vec(b.tile_indices);
    }

    write_vec(snap.terrain_trees);

    uint32_t num_pumps = (uint32_t)snap.pump_extractions.size();
    buffer.insert(buffer.end(), reinterpret_cast<const uint8_t*>(&num_pumps), reinterpret_cast<const uint8_t*>(&num_pumps) + sizeof(uint32_t));
    for (const auto& pe : snap.pump_extractions) {
        buffer.insert(buffer.end(), reinterpret_cast<const uint8_t*>(&pe.first), reinterpret_cast<const uint8_t*>(&pe.first) + sizeof(int32_t));
        buffer.insert(buffer.end(), reinterpret_cast<const uint8_t*>(&pe.second), reinterpret_cast<const uint8_t*>(&pe.second) + sizeof(int64_t));
    }

    buffer.insert(buffer.end(), reinterpret_cast<const uint8_t*>(&snap.time_of_day), reinterpret_cast<const uint8_t*>(&snap.time_of_day) + sizeof(int32_t));
    write_vec(snap.power_grid_id);
    write_vec(snap.power_generated);
    write_vec(snap.power_consumed);
    write_vec(snap.power_stored);
    write_vec(snap.tile_powered);
    write_vec(snap.placed_structures);
    buffer.insert(buffer.end(), reinterpret_cast<const uint8_t*>(&snap.total_power_gen), reinterpret_cast<const uint8_t*>(&snap.total_power_gen) + sizeof(int64_t));
    buffer.insert(buffer.end(), reinterpret_cast<const uint8_t*>(&snap.total_power_demand), reinterpret_cast<const uint8_t*>(&snap.total_power_demand) + sizeof(int64_t));
    buffer.insert(buffer.end(), reinterpret_cast<const uint8_t*>(&snap.total_power_stored), reinterpret_cast<const uint8_t*>(&snap.total_power_stored) + sizeof(int64_t));
    buffer.insert(buffer.end(), reinterpret_cast<const uint8_t*>(&snap.total_power_capacity), reinterpret_cast<const uint8_t*>(&snap.total_power_capacity) + sizeof(int64_t));
    buffer.insert(buffer.end(), reinterpret_cast<const uint8_t*>(&snap.solar_power_gen), reinterpret_cast<const uint8_t*>(&snap.solar_power_gen) + sizeof(int64_t));
    buffer.insert(buffer.end(), reinterpret_cast<const uint8_t*>(&snap.hydro_power_gen), reinterpret_cast<const uint8_t*>(&snap.hydro_power_gen) + sizeof(int64_t));

    // Dynamic voxel water, voxel terrain overrides, and player inventory
    write_vec(snap.voxel_water_level);
    write_vec(snap.voxel_water_y);
    write_vec(snap.voxel_water_source);
    write_vec(snap.voxel_water_vol);
    write_vec(snap.voxel_water_ground_y);
    write_vec(snap.voxel_water_queued);
    write_vec(snap.voxel_water_active);
    write_vec(snap.voxel_water_dirty_chunks);

    uint32_t num_overrides = static_cast<uint32_t>(snap.voxel_overrides.size());
    buffer.insert(buffer.end(), reinterpret_cast<const uint8_t*>(&num_overrides), reinterpret_cast<const uint8_t*>(&num_overrides) + sizeof(uint32_t));
    for (const auto& kv : snap.voxel_overrides) {
        buffer.insert(buffer.end(), reinterpret_cast<const uint8_t*>(&kv.first), reinterpret_cast<const uint8_t*>(&kv.first) + sizeof(uint64_t));
        buffer.insert(buffer.end(), reinterpret_cast<const uint8_t*>(&kv.second), reinterpret_cast<const uint8_t*>(&kv.second) + sizeof(uint8_t));
    }

    write_vec(snap.voxel_chunk_has_overrides);
    write_vec(snap.voxel_terrain_dirty_chunks);
    buffer.insert(buffer.end(), reinterpret_cast<const uint8_t*>(&snap.player_inventory), reinterpret_cast<const uint8_t*>(&snap.player_inventory) + sizeof(Inventory));
    buffer.insert(buffer.end(), reinterpret_cast<const uint8_t*>(&snap.voxel_elev_scale_fixed), reinterpret_cast<const uint8_t*>(&snap.voxel_elev_scale_fixed) + sizeof(int64_t));
    buffer.insert(buffer.end(), reinterpret_cast<const uint8_t*>(&snap.voxel_height_fixed), reinterpret_cast<const uint8_t*>(&snap.voxel_height_fixed) + sizeof(int64_t));
    write_vec(snap.voxel_water_rest_vol);
    write_vec(snap.water_stored);
    buffer.insert(buffer.end(), reinterpret_cast<const uint8_t*>(&snap.wind_power_gen), reinterpret_cast<const uint8_t*>(&snap.wind_power_gen) + sizeof(int64_t));
    write_vec(snap.terrain_props);

    return buffer;
}

/**
 * Reconstructs a BisectSnapshot from a binary buffer.
 */
const uint8_t* SimWorld::deserialize_snapshot(BisectSnapshot &snap, const uint8_t *ptr, size_t total_size) {
    const uint8_t* end_ptr = total_size > 0 ? (ptr + total_size) : reinterpret_cast<const uint8_t*>(UINTPTR_MAX);
    auto read_pod = [&](auto& val) -> bool {
        if (ptr + sizeof(val) > end_ptr) return false;
        memcpy(&val, ptr, sizeof(val));
        ptr += sizeof(val);
        return true;
    };
    auto read_vec = [&](auto& vec) -> bool {
        if (ptr + sizeof(uint32_t) > end_ptr) return false;
        uint32_t size;
        memcpy(&size, ptr, sizeof(uint32_t));
        ptr += sizeof(uint32_t);
        if (size > 0) {
            size_t bytes = static_cast<size_t>(size) * sizeof(vec[0]);
            if (ptr + bytes > end_ptr) return false;
            vec.resize(size);
            memcpy(vec.data(), ptr, bytes);
            ptr += bytes;
        } else {
            vec.clear();
        }
        return true;
    };

    if (!read_pod(snap.tick)) return nullptr;
    if (!read_pod(snap.next_id)) return nullptr;
    if (!read_pod(snap.shotgun_seed)) return nullptr;
    if (!read_pod(snap.tornado_seed)) return nullptr;
    if (!read_pod(snap.crit_seed)) return nullptr;

    if (!read_vec(snap.chaos.dense_ids)) return nullptr;
    if (!read_vec(snap.chaos.node_ids)) return nullptr;
    if (!read_vec(snap.chaos.tree_min_x)) return nullptr;
    if (!read_vec(snap.chaos.tree_min_y)) return nullptr;
    if (!read_vec(snap.chaos.tree_max_x)) return nullptr;
    if (!read_vec(snap.chaos.tree_max_y)) return nullptr;
    if (!read_vec(snap.chaos.positions_x)) return nullptr;
    if (!read_vec(snap.chaos.positions_y)) return nullptr;
    if (!read_vec(snap.chaos.velocities_x)) return nullptr;
    if (!read_vec(snap.chaos.velocities_y)) return nullptr;
    if (!read_vec(snap.chaos.radii)) return nullptr;
    if (!read_vec(snap.chaos.frictions)) return nullptr;
    if (!read_vec(snap.chaos.healths)) return nullptr;
    if (!read_vec(snap.chaos.pierces)) return nullptr;
    if (!read_vec(snap.chaos.types)) return nullptr;
    if (!read_vec(snap.chaos.tags)) return nullptr;
    if (!read_vec(snap.chaos.flags)) return nullptr;
    if (!read_vec(snap.heavy_stats)) return nullptr;
    if (!read_vec(snap.heavy_equip)) return nullptr;
    if (!read_vec(snap.entity_recycle_bin)) return nullptr;

    // Map properties for farming game
    if (!read_pod(snap.map_width)) return nullptr;
    if (!read_pod(snap.map_height)) return nullptr;
    if (!read_pod(snap.cell_size_fixed)) return nullptr;
    if (!read_vec(snap.water_table)) return nullptr;
    if (!read_vec(snap.aquifers)) return nullptr;
    if (!read_vec(snap.rivers)) return nullptr;
    if (!read_vec(snap.flow_targets)) return nullptr;
    if (!read_vec(snap.lakes)) return nullptr;
    if (!read_vec(snap.structure_type)) return nullptr;
    if (!read_vec(snap.water_pressure)) return nullptr;
    if (!read_vec(snap.actuator_activated)) return nullptr;
    if (!read_vec(snap.bot_states)) return nullptr;
    if (!read_vec(snap.chunk_tiers)) return nullptr;
    if (!read_vec(snap.soil_nitrogen)) return nullptr;
    if (!read_vec(snap.soil_phosphorus)) return nullptr;
    if (!read_vec(snap.soil_potassium)) return nullptr;
    if (!read_vec(snap.soil_calcium)) return nullptr;
    if (!read_vec(snap.soil_magnesium)) return nullptr;
    if (!read_vec(snap.soil_sulfur)) return nullptr;
    if (!read_vec(snap.soil_compactness)) return nullptr;
    if (!read_vec(snap.crop_type)) return nullptr;
    if (!read_vec(snap.crop_growth)) return nullptr;
    if (!read_vec(snap.crop_health)) return nullptr;
    if (!read_vec(snap.crop_prefix)) return nullptr;
    if (!read_vec(snap.crop_suffix)) return nullptr;
    if (!read_vec(snap.crop_implicit)) return nullptr;
    if (!read_vec(snap.planted_tile_indices)) return nullptr;
    if (!read_pod(snap.weather_state)) return nullptr;
    if (!read_pod(snap.weather_timer)) return nullptr;
    if (!read_pod(snap.co2_level)) return nullptr;
    if (!read_vec(snap.elevation)) return nullptr;
    if (!read_vec(snap.biome)) return nullptr;
    if (!read_vec(snap.surface_type)) return nullptr;
    if (!read_vec(snap.mineral_type)) return nullptr;
    if (!read_pod(snap.starter_spawn_x)) return nullptr;
    if (!read_pod(snap.starter_spawn_y)) return nullptr;
    if (!read_pod(snap.starter_pond_volume)) return nullptr;
    if (!read_pod(snap.starter_pond_max)) return nullptr;

    // Hydraulic Reservoirs
    uint32_t num_res = 0;
    if (!read_pod(num_res)) return nullptr;
    snap.hydraulic_reservoirs.resize(num_res);
    for (uint32_t i = 0; i < num_res; ++i) {
        auto& r = snap.hydraulic_reservoirs[i];
        if (!read_pod(r.id)) return nullptr;
        if (!read_pod(r.current_volume)) return nullptr;
        if (!read_pod(r.max_capacity)) return nullptr;
        if (!read_pod(r.water_level)) return nullptr;
        if (!read_pod(r.tile_count)) return nullptr;
        if (!read_pod(r.inflow_rate)) return nullptr;
        if (!read_pod(r.outflow_rate)) return nullptr;
        if (!read_pod(r.extraction_rate)) return nullptr;
        if (!read_pod(r.seepage_rate)) return nullptr;
        if (!read_pod(r.is_infinite)) return nullptr;
        if (!read_pod(r.is_dry)) return nullptr;
        if (!read_vec(r.tile_indices)) return nullptr;
    }

    // Hydraulic River Belts
    uint32_t num_belts = 0;
    if (!read_pod(num_belts)) return nullptr;
    snap.hydraulic_river_belts.resize(num_belts);
    for (uint32_t i = 0; i < num_belts; ++i) {
        auto& b = snap.hydraulic_river_belts[i];
        if (!read_pod(b.id)) return nullptr;
        if (!read_pod(b.from_node)) return nullptr;
        if (!read_pod(b.to_node)) return nullptr;
        if (!read_pod(b.upstream_belt_id)) return nullptr;
        if (!read_pod(b.downstream_belt_id)) return nullptr;
        if (!read_pod(b.tile_count)) return nullptr;
        if (!read_pod(b.max_rate)) return nullptr;
        if (!read_pod(b.pump_rate)) return nullptr;
        if (!read_pod(b.flow_rate)) return nullptr;
        if (!read_pod(b.water_level)) return nullptr;
        if (!read_pod(b.is_dry)) return nullptr;
        if (!read_vec(b.tile_indices)) return nullptr;
    }

    if (!read_vec(snap.terrain_trees)) return nullptr;

    uint32_t num_pumps = 0;
    if (ptr < end_ptr && read_pod(num_pumps)) {
        snap.pump_extractions.resize(num_pumps);
        for (uint32_t i = 0; i < num_pumps; ++i) {
            if (!read_pod(snap.pump_extractions[i].first)) return nullptr;
            if (!read_pod(snap.pump_extractions[i].second)) return nullptr;
        }
    } else {
        snap.pump_extractions.clear();
    }

    if (ptr < end_ptr) {
        if (!read_pod(snap.time_of_day)) return nullptr;
        if (!read_vec(snap.power_grid_id)) return nullptr;
        if (!read_vec(snap.power_generated)) return nullptr;
        if (!read_vec(snap.power_consumed)) return nullptr;
        if (!read_vec(snap.power_stored)) return nullptr;
        if (!read_vec(snap.tile_powered)) return nullptr;
        if (!read_vec(snap.placed_structures)) return nullptr;
        if (!read_pod(snap.total_power_gen)) return nullptr;
        if (!read_pod(snap.total_power_demand)) return nullptr;
        if (!read_pod(snap.total_power_stored)) return nullptr;
        if (!read_pod(snap.total_power_capacity)) return nullptr;
        if (!read_pod(snap.solar_power_gen)) return nullptr;
        if (!read_pod(snap.hydro_power_gen)) return nullptr;
    }

    if (ptr < end_ptr) {
        if (!read_vec(snap.voxel_water_level)) return nullptr;
        if (!read_vec(snap.voxel_water_y)) return nullptr;
        if (!read_vec(snap.voxel_water_source)) return nullptr;
        if (!read_vec(snap.voxel_water_vol)) return nullptr;
        if (!read_vec(snap.voxel_water_ground_y)) return nullptr;
        if (!read_vec(snap.voxel_water_queued)) return nullptr;
        if (!read_vec(snap.voxel_water_active)) return nullptr;
        if (!read_vec(snap.voxel_water_dirty_chunks)) return nullptr;

        uint32_t num_overrides = 0;
        if (!read_pod(num_overrides)) return nullptr;
        snap.voxel_overrides.clear();
        for (uint32_t i = 0; i < num_overrides; ++i) {
            uint64_t k = 0;
            uint8_t v = 0;
            if (!read_pod(k)) return nullptr;
            if (!read_pod(v)) return nullptr;
            snap.voxel_overrides[k] = v;
        }

        if (!read_vec(snap.voxel_chunk_has_overrides)) return nullptr;
        if (!read_vec(snap.voxel_terrain_dirty_chunks)) return nullptr;
        if (!read_pod(snap.player_inventory)) return nullptr;
        if (!read_pod(snap.voxel_elev_scale_fixed)) return nullptr;
        if (!read_pod(snap.voxel_height_fixed)) return nullptr;
        if (ptr < end_ptr) {
            if (!read_vec(snap.voxel_water_rest_vol)) return nullptr;
        }
        if (ptr < end_ptr) {
            if (!read_vec(snap.water_stored)) return nullptr;
            if (!read_pod(snap.wind_power_gen)) return nullptr;
        }
        if (ptr < end_ptr) {
            if (!read_vec(snap.terrain_props)) return nullptr;
        }
    }

    return ptr;
}

