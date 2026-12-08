#include "sim_bridge.h"
#include "item.h"
#include <godot_cpp/core/class_db.hpp>

using namespace godot;

SimBridge *SimBridge::singleton = nullptr;

void SimBridge::_bind_methods() {
    ClassDB::bind_method(D_METHOD("load_tile_registry", "path"), &SimBridge::load_tile_registry);
    ClassDB::bind_method(D_METHOD("set_seed", "seed"), &SimBridge::set_seed);
    ClassDB::bind_method(D_METHOD("set_config", "params"), &SimBridge::set_config);
    ClassDB::bind_method(D_METHOD("set_params", "params"), &SimBridge::set_params);
    ClassDB::bind_method(D_METHOD("get_config"), &SimBridge::get_config);
    ClassDB::bind_method(D_METHOD("set_tectonic_config", "plates_min", "plates_max", "center_bias", "continent_chance", "vel_min", "vel_max"), &SimBridge::set_tectonic_config, DEFVAL(50), DEFVAL(300));
    ClassDB::bind_method(D_METHOD("step", "move_x", "move_y", "aim_x", "aim_y", "actions"), &SimBridge::step);
    ClassDB::bind_method(D_METHOD("spawn_entity", "type", "x", "y", "radius", "health", "tags"), &SimBridge::spawn_entity, DEFVAL(0));
    ClassDB::bind_method(D_METHOD("kill_entity", "id"), &SimBridge::kill_entity);
    ClassDB::bind_method(D_METHOD("clear_entities"), &SimBridge::clear_entities);
    ClassDB::bind_method(D_METHOD("equip_item", "entity_id", "slot", "item_id"), &SimBridge::equip_item);
    ClassDB::bind_method(D_METHOD("unequip_item", "entity_id", "slot"), &SimBridge::unequip_item);
    ClassDB::bind_method(D_METHOD("generate_player_map", "seed", "width", "height", "cell_size_fixed"), &SimBridge::generate_player_map);
    ClassDB::bind_method(D_METHOD("get_room_type_info"), &SimBridge::get_room_type_info);
    ClassDB::bind_method(D_METHOD("get_map_width"), &SimBridge::get_map_width);
    ClassDB::bind_method(D_METHOD("get_map_height"), &SimBridge::get_map_height);
    ClassDB::bind_method(D_METHOD("get_water_table"), &SimBridge::get_water_table);
    ClassDB::bind_method(D_METHOD("get_aquifers"), &SimBridge::get_aquifers);
    ClassDB::bind_method(D_METHOD("get_rivers"), &SimBridge::get_rivers);
    ClassDB::bind_method(D_METHOD("get_flow_targets"), &SimBridge::get_flow_targets);
    ClassDB::bind_method(D_METHOD("get_lakes"), &SimBridge::get_lakes);
    ClassDB::bind_method(D_METHOD("get_structure_types"), &SimBridge::get_structure_types);
    ClassDB::bind_method(D_METHOD("get_water_pressures"), &SimBridge::get_water_pressures);
    ClassDB::bind_method(D_METHOD("get_chunk_tiers"), &SimBridge::get_chunk_tiers);
    ClassDB::bind_method(D_METHOD("get_soil_nitrogen"), &SimBridge::get_soil_nitrogen);
    ClassDB::bind_method(D_METHOD("get_soil_phosphorus"), &SimBridge::get_soil_phosphorus);
    ClassDB::bind_method(D_METHOD("get_soil_potassium"), &SimBridge::get_soil_potassium);
    ClassDB::bind_method(D_METHOD("get_soil_calcium"), &SimBridge::get_soil_calcium);
    ClassDB::bind_method(D_METHOD("get_soil_magnesium"), &SimBridge::get_soil_magnesium);
    ClassDB::bind_method(D_METHOD("get_soil_sulfur"), &SimBridge::get_soil_sulfur);
    ClassDB::bind_method(D_METHOD("get_soil_compactness"), &SimBridge::get_soil_compactness);
    ClassDB::bind_method(D_METHOD("till_soil", "x", "y"), &SimBridge::till_soil);
    ClassDB::bind_method(D_METHOD("water_soil", "x", "y", "amount"), &SimBridge::water_soil, DEFVAL(30.0));
    ClassDB::bind_method(D_METHOD("plant_crop", "x", "y", "crop_type", "prefix", "suffix", "implicit"), &SimBridge::plant_crop, DEFVAL(0), DEFVAL(0), DEFVAL(0));
    ClassDB::bind_method(D_METHOD("harvest_crop", "x", "y"), &SimBridge::harvest_crop);
    ClassDB::bind_method(D_METHOD("is_crop_mature", "x", "y"), &SimBridge::is_crop_mature);
    ClassDB::bind_method(D_METHOD("get_soil_moisture", "x", "y"), &SimBridge::get_soil_moisture);
    ClassDB::bind_method(D_METHOD("get_soil_moisture_at", "x", "y"), &SimBridge::get_soil_moisture);
    ClassDB::bind_method(D_METHOD("get_soil_moisture_fixed", "x", "y"), &SimBridge::get_soil_moisture_fixed);
    ClassDB::bind_method(D_METHOD("get_soil_compactness_at", "x", "y"), &SimBridge::get_soil_compactness_at);
    ClassDB::bind_method(D_METHOD("get_soil_compactness_fixed_at", "x", "y"), &SimBridge::get_soil_compactness_fixed_at);
    ClassDB::bind_method(D_METHOD("get_last_dropped_item"), &SimBridge::get_last_dropped_item);
    ClassDB::bind_method(D_METHOD("get_last_generated_item"), &SimBridge::get_last_generated_item);
    ClassDB::bind_method(D_METHOD("can_place_structure", "x", "y", "structure_type"), &SimBridge::can_place_structure);
    ClassDB::bind_method(D_METHOD("try_place_structure", "x", "y", "structure_type"), &SimBridge::try_place_structure);
    ClassDB::bind_method(D_METHOD("place_structure", "x", "y", "structure_type"), &SimBridge::place_structure);
    ClassDB::bind_method(D_METHOD("remove_structure", "x", "y"), &SimBridge::remove_structure);
    ClassDB::bind_method(D_METHOD("apply_fertilizer", "x", "y", "n", "p", "k", "ca", "mg", "s"), &SimBridge::apply_fertilizer);
    ClassDB::bind_method(D_METHOD("get_time_of_day"), &SimBridge::get_time_of_day);
    ClassDB::bind_method(D_METHOD("get_solar_irradiance"), &SimBridge::get_solar_irradiance);
    ClassDB::bind_method(D_METHOD("get_power_summary"), &SimBridge::get_power_summary);
    ClassDB::bind_method(D_METHOD("get_tile_info", "x", "y"), &SimBridge::get_tile_info);
    ClassDB::bind_method(D_METHOD("get_placed_structures"), &SimBridge::get_placed_structures);
    ClassDB::bind_method(D_METHOD("get_planted_crops"), &SimBridge::get_planted_crops);
    ClassDB::bind_method(D_METHOD("get_tilled_tiles"), &SimBridge::get_tilled_tiles);
    ClassDB::bind_method(D_METHOD("get_tilled_tiles_with_moisture"), &SimBridge::get_tilled_tiles_with_moisture);
    ClassDB::bind_method(D_METHOD("get_crop_types"), &SimBridge::get_crop_types);
    ClassDB::bind_method(D_METHOD("get_crop_prefixes"), &SimBridge::get_crop_prefixes);
    ClassDB::bind_method(D_METHOD("get_crop_suffixes"), &SimBridge::get_crop_suffixes);
    ClassDB::bind_method(D_METHOD("get_crop_implicits"), &SimBridge::get_crop_implicits);
    ClassDB::bind_method(D_METHOD("get_crop_growth"), &SimBridge::get_crop_growth);
    ClassDB::bind_method(D_METHOD("get_crop_health"), &SimBridge::get_crop_health);
    
    ClassDB::bind_method(D_METHOD("get_entity_state", "id"), &SimBridge::get_entity_state);
    ClassDB::bind_method(D_METHOD("get_active_entities"), &SimBridge::get_active_entities);
    ClassDB::bind_method(D_METHOD("get_render_states"), &SimBridge::get_render_states);
    ClassDB::bind_method(D_METHOD("get_player_render_state", "player_id"), &SimBridge::get_player_render_state, DEFVAL(0));
    ClassDB::bind_method(D_METHOD("generate_item", "id"), &SimBridge::generate_item);
    ClassDB::bind_method(D_METHOD("current_tick"), &SimBridge::current_tick);
    ClassDB::bind_method(D_METHOD("get_elevation"), &SimBridge::get_elevation);
    ClassDB::bind_method(D_METHOD("get_biome"), &SimBridge::get_biome);
    ClassDB::bind_method(D_METHOD("get_surface_types"), &SimBridge::get_surface_types);
    ClassDB::bind_method(D_METHOD("get_surface_type_at", "x", "y"), &SimBridge::get_surface_type_at);
    ClassDB::bind_method(D_METHOD("get_mineral_types"), &SimBridge::get_mineral_types);
    ClassDB::bind_method(D_METHOD("get_starter_spawn"), &SimBridge::get_starter_spawn);
    ClassDB::bind_method(D_METHOD("get_starter_pond_volume"), &SimBridge::get_starter_pond_volume);
    ClassDB::bind_method(D_METHOD("get_starter_pond_max"), &SimBridge::get_starter_pond_max);
    ClassDB::bind_method(D_METHOD("get_starter_pond_percent"), &SimBridge::get_starter_pond_percent);
    ClassDB::bind_method(D_METHOD("get_reservoir_volumes"), &SimBridge::get_reservoir_volumes);
    ClassDB::bind_method(D_METHOD("get_river_count"), &SimBridge::get_river_count);
    ClassDB::bind_method(D_METHOD("get_river_water_levels"), &SimBridge::get_river_water_levels);
    ClassDB::bind_method(D_METHOD("get_river_flow_rates"), &SimBridge::get_river_flow_rates);
    ClassDB::bind_method(D_METHOD("get_river_max_rates"), &SimBridge::get_river_max_rates);
    ClassDB::bind_method(D_METHOD("get_river_pump_rates"), &SimBridge::get_river_pump_rates);
    ClassDB::bind_method(D_METHOD("get_river_pipe_info", "index"), &SimBridge::get_river_pipe_info);
    
    ClassDB::bind_method(D_METHOD("get_state_hash"), &SimBridge::get_state_hash);
    ClassDB::bind_method(D_METHOD("take_snapshot"), &SimBridge::take_snapshot);
    ClassDB::bind_method(D_METHOD("restore_snapshot", "data"), &SimBridge::restore_snapshot);

    ClassDB::bind_method(D_METHOD("spawn_bot", "bot_type", "x", "y"), &SimBridge::spawn_bot);
    ClassDB::bind_method(D_METHOD("set_bot_job", "bot_id", "job", "tx", "ty", "seed_type"), &SimBridge::set_bot_job);
    ClassDB::bind_method(D_METHOD("upload_bot_program", "bot_id", "opcodes"), &SimBridge::upload_bot_program);
    ClassDB::bind_method(D_METHOD("wire_bot_ports", "bot_id", "sx", "sy", "ax", "ay"), &SimBridge::wire_bot_ports);
    ClassDB::bind_method(D_METHOD("get_bot_state", "bot_id"), &SimBridge::get_bot_state);
    ClassDB::bind_method(D_METHOD("get_all_bots"), &SimBridge::get_all_bots);
    ClassDB::bind_method(D_METHOD("get_actuator_activated"), &SimBridge::get_actuator_activated);
    ClassDB::bind_method(D_METHOD("get_weather_state"), &SimBridge::get_weather_state);
    ClassDB::bind_method(D_METHOD("get_weather_timer"), &SimBridge::get_weather_timer);
    ClassDB::bind_method(D_METHOD("get_co2_level"), &SimBridge::get_co2_level);

    ClassDB::bind_method(D_METHOD("get_tectonic_sample", "x", "y"), &SimBridge::get_tectonic_sample);
    ClassDB::bind_method(D_METHOD("get_tectonic_nodes"), &SimBridge::get_tectonic_nodes);
    ClassDB::bind_method(D_METHOD("get_macro_edges"), &SimBridge::get_macro_edges);
    ClassDB::bind_method(D_METHOD("get_macro_plates"), &SimBridge::get_macro_plates);
    ClassDB::bind_method(D_METHOD("get_wave_cage_data", "sea_level"), &SimBridge::get_wave_cage_data, DEFVAL(0.0));

    ClassDB::bind_method(D_METHOD("set_apply_coastal_erosion", "enable"), &SimBridge::set_apply_coastal_erosion);
    ClassDB::bind_method(D_METHOD("get_apply_coastal_erosion"), &SimBridge::get_apply_coastal_erosion);
    ClassDB::bind_method(D_METHOD("set_coastal_erosion_iterations", "iterations"), &SimBridge::set_coastal_erosion_iterations);
    ClassDB::bind_method(D_METHOD("get_coastal_erosion_iterations"), &SimBridge::get_coastal_erosion_iterations);
    ClassDB::bind_method(D_METHOD("set_coastal_erosion_strength", "strength"), &SimBridge::set_coastal_erosion_strength);
    ClassDB::bind_method(D_METHOD("get_coastal_erosion_strength"), &SimBridge::get_coastal_erosion_strength);
    ClassDB::bind_method(D_METHOD("set_apply_droplet_erosion", "enable"), &SimBridge::set_apply_droplet_erosion);
    ClassDB::bind_method(D_METHOD("get_apply_droplet_erosion"), &SimBridge::get_apply_droplet_erosion);
    ClassDB::bind_method(D_METHOD("set_droplet_count", "count"), &SimBridge::set_droplet_count);
    ClassDB::bind_method(D_METHOD("get_droplet_count"), &SimBridge::get_droplet_count);
    ClassDB::bind_method(D_METHOD("set_droplet_erosion_rate", "rate"), &SimBridge::set_droplet_erosion_rate);
    ClassDB::bind_method(D_METHOD("get_droplet_erosion_rate"), &SimBridge::get_droplet_erosion_rate);
    ClassDB::bind_method(D_METHOD("set_droplet_deposition_rate", "rate"), &SimBridge::set_droplet_deposition_rate);
    ClassDB::bind_method(D_METHOD("get_droplet_deposition_rate"), &SimBridge::get_droplet_deposition_rate);
    ClassDB::bind_method(D_METHOD("set_river_min_area", "area"), &SimBridge::set_river_min_area);
    ClassDB::bind_method(D_METHOD("get_river_min_area"), &SimBridge::get_river_min_area);
    ClassDB::bind_method(D_METHOD("set_river_width_multiplier", "mult"), &SimBridge::set_river_width_multiplier);
    ClassDB::bind_method(D_METHOD("get_river_width_multiplier"), &SimBridge::get_river_width_multiplier);
    ClassDB::bind_method(D_METHOD("set_river_carve_depth", "depth"), &SimBridge::set_river_carve_depth);
    ClassDB::bind_method(D_METHOD("get_river_carve_depth"), &SimBridge::get_river_carve_depth);
    ClassDB::bind_method(D_METHOD("set_aridity_k", "k"), &SimBridge::set_aridity_k);
    ClassDB::bind_method(D_METHOD("get_aridity_k"), &SimBridge::get_aridity_k);
    ClassDB::bind_method(D_METHOD("set_use_gpu_erosion", "enable"), &SimBridge::set_use_gpu_erosion);
    ClassDB::bind_method(D_METHOD("get_use_gpu_erosion"), &SimBridge::get_use_gpu_erosion);
    ClassDB::bind_method(D_METHOD("set_use_gpu_orogeny", "enable"), &SimBridge::set_use_gpu_orogeny);
    ClassDB::bind_method(D_METHOD("get_use_gpu_orogeny"), &SimBridge::get_use_gpu_orogeny);
    ClassDB::bind_method(D_METHOD("get_hydrology_dag_stats"), &SimBridge::get_hydrology_dag_stats);
    ClassDB::bind_method(D_METHOD("get_nearest_river_sample", "x", "y"), &SimBridge::get_nearest_river_sample);
    ClassDB::bind_method(D_METHOD("get_water_depth"), &SimBridge::get_water_depth);
    ClassDB::bind_method(D_METHOD("build_voxel_terrain_array_mesh", "cell_size", "elevation_scale", "voxel_height", "chunk_size"), &SimBridge::build_voxel_terrain_array_mesh, DEFVAL(1.0), DEFVAL(64));
    ClassDB::bind_method(D_METHOD("get_voxel", "gx", "gy", "gz"), &SimBridge::get_voxel);
    ClassDB::bind_method(D_METHOD("set_voxel", "gx", "gy", "gz", "block_type"), &SimBridge::set_voxel);
    ClassDB::bind_method(D_METHOD("get_dirty_terrain_chunks"), &SimBridge::get_dirty_terrain_chunks);
    ClassDB::bind_method(D_METHOD("clear_dirty_terrain_chunks"), &SimBridge::clear_dirty_terrain_chunks);
    ClassDB::bind_method(D_METHOD("dig_voxel", "gx", "gy", "gz"), &SimBridge::dig_voxel);
    ClassDB::bind_method(D_METHOD("place_voxel_from_inventory", "gx", "gy", "gz", "item_id"), &SimBridge::place_voxel_from_inventory);
    ClassDB::bind_method(D_METHOD("get_inventory"), &SimBridge::get_inventory);
    ClassDB::bind_method(D_METHOD("add_inventory_item", "item_id", "count"), &SimBridge::add_inventory_item, DEFVAL(1));
    ClassDB::bind_method(D_METHOD("remove_inventory_item", "item_id", "count"), &SimBridge::remove_inventory_item, DEFVAL(1));
    ClassDB::bind_method(D_METHOD("get_inventory_count", "item_id"), &SimBridge::get_inventory_count);
    ClassDB::bind_method(D_METHOD("move_inventory_slot", "from_slot", "to_slot"), &SimBridge::move_inventory_slot);
    ClassDB::bind_method(D_METHOD("build_voxel_water_array_mesh", "cell_size", "elevation_scale", "voxel_height", "chunk_size"), &SimBridge::build_voxel_water_array_mesh, DEFVAL(1.0), DEFVAL(64));
    ClassDB::bind_method(D_METHOD("build_voxel_water_chunk_mesh", "cx", "cy", "cell_size", "elevation_scale", "voxel_height", "chunk_size"), &SimBridge::build_voxel_water_chunk_mesh, DEFVAL(1.0), DEFVAL(64));
    ClassDB::bind_method(D_METHOD("get_dirty_water_chunks"), &SimBridge::get_dirty_water_chunks);
    ClassDB::bind_method(D_METHOD("clear_dirty_water_chunks"), &SimBridge::clear_dirty_water_chunks);
    ClassDB::bind_method(D_METHOD("step_voxel_water", "max_updates"), &SimBridge::step_voxel_water, DEFVAL(4096));
    ClassDB::bind_method(D_METHOD("place_voxel_water", "gx", "gy", "is_source"), &SimBridge::place_voxel_water, DEFVAL(true));
    ClassDB::bind_method(D_METHOD("remove_voxel_water", "gx", "gy"), &SimBridge::remove_voxel_water);
    ClassDB::bind_method(D_METHOD("get_parametric_river_reaches"), &SimBridge::get_parametric_river_reaches);
    ClassDB::bind_method(D_METHOD("get_estuary_mouths"), &SimBridge::get_estuary_mouths);
    ClassDB::bind_method(D_METHOD("get_river_flow_vector_at", "x", "y"), &SimBridge::get_river_flow_vector_at);

    // Terrain Tree / Chunked Vegetation APIs
    ClassDB::bind_method(D_METHOD("chop_tree", "world_pos", "damage", "max_reach"), &SimBridge::chop_tree, DEFVAL(25), DEFVAL(0.0));
    ClassDB::bind_method(D_METHOD("chop_tree_fixed", "world_x", "world_z", "damage", "max_reach"), &SimBridge::chop_tree_fixed, DEFVAL(25), DEFVAL(0));
    ClassDB::bind_method(D_METHOD("get_tree_health", "tree_id"), &SimBridge::get_tree_health);
    ClassDB::bind_method(D_METHOD("is_tree_alive", "tree_id"), &SimBridge::is_tree_alive);
    ClassDB::bind_method(D_METHOD("get_nearest_tree", "world_pos", "max_reach"), &SimBridge::get_nearest_tree, DEFVAL(0.0));
    ClassDB::bind_method(D_METHOD("get_tree_count"), &SimBridge::get_tree_count);
    ClassDB::bind_method(D_METHOD("get_trees_in_chunk", "cx", "cy"), &SimBridge::get_trees_in_chunk);
    ClassDB::bind_method(D_METHOD("get_all_trees"), &SimBridge::get_all_trees);
    ClassDB::bind_method(D_METHOD("get_tree_render_data", "cx", "cy"), &SimBridge::get_tree_render_data, DEFVAL(-1), DEFVAL(-1));
    ClassDB::bind_method(D_METHOD("fast_forward_chunk_trees", "cx", "cy", "target_tick"), &SimBridge::fast_forward_chunk_trees);
    ClassDB::bind_method(D_METHOD("get_chunk_tree_counts"), &SimBridge::get_chunk_tree_counts);
    ClassDB::bind_method(D_METHOD("get_chunk_grid_size"), &SimBridge::get_chunk_grid_size);

    ClassDB::bind_method(D_METHOD("harvest_prop", "world_pos", "damage", "max_reach"), &SimBridge::harvest_prop, DEFVAL(25), DEFVAL(0.0));
    ClassDB::bind_method(D_METHOD("get_prop_render_data", "cx", "cy"), &SimBridge::get_prop_render_data);
}


SimBridge::SimBridge() {
    singleton = this;
    _world.set_orogeny_hook([this](
        const Tectonics::ContinuousTectonicHeightmap& tect,
        int32_t w, int32_t h,
        int64_t cell_size_fixed,
        std::vector<int32_t>& out_elev,
        std::vector<Tectonics::TectonicSample>* out_samples
    ) -> bool {
        if (!_use_gpu_orogeny) return false;
        return _gpu_orogeny.generate_grid_gpu(tect, w, h, cell_size_fixed, out_elev, out_samples);
    });
    _world.set_erosion_hook([this](
        std::vector<int32_t>& elevation,
        int32_t w, int32_t h,
        int64_t cell_size_fixed,
        const Erosion::StagedErosionConfig& cfg,
        std::vector<int32_t>* out_sediment
    ) -> bool {
        if (!_use_gpu_erosion) return false;
        return _gpu_erosion.run_hybrid_eroder_gpu(elevation, w, h, cell_size_fixed, cfg, out_sediment, nullptr);
    });
}

SimBridge::~SimBridge() {
    if (singleton == this) {
        singleton = nullptr;
    }
}

SimBridge *SimBridge::get_singleton() {
    return singleton;
}

void SimBridge::set_seed(int64_t seed) {
    _world.set_seed((uint64_t)seed);
}

void SimBridge::set_config(const godot::Dictionary &params) {
    auto& cfg = _world.get_tectonic_config_mut();

    if (params.has("seed")) {
        int64_t s = params["seed"];
        set_seed(s);
    }
    if (params.has("num_plates")) cfg.num_plates = (int32_t)(int64_t)params["num_plates"];
    if (params.has("num_fine_plates")) cfg.num_fine_plates = (int32_t)(int64_t)params["num_fine_plates"];
    if (params.has("continent_chance")) {
        double c = params["continent_chance"];
        cfg.continent_chance_pct = (c <= 1.0) ? (int32_t)(c * 100.0) : (int32_t)c;
    }
    if (params.has("warp_scale")) cfg.warp_scale = (int64_t)((double)params["warp_scale"] * 65536.0);
    if (params.has("warp_frequency")) cfg.warp_frequency = (int64_t)params["warp_frequency"];
    if (params.has("collision_uplift")) cfg.collision_uplift_scale = (int64_t)((double)params["collision_uplift"] * 65536.0);
    if (params.has("subduction_arc")) cfg.subduction_arc_scale = (int64_t)((double)params["subduction_arc"] * 65536.0);
    if (params.has("subduction_trench")) cfg.subduction_trench_scale = (int64_t)((double)params["subduction_trench"] * 65536.0);
    if (params.has("fold_belt_width")) cfg.fold_belt_base_width = (int64_t)((double)params["fold_belt_width"] * 65536.0);
    if (params.has("rift_graben")) cfg.rift_graben_scale = (int64_t)((double)params["rift_graben"] * 65536.0);
    if (params.has("rift_shoulder")) cfg.rift_shoulder_scale = (int64_t)((double)params["rift_shoulder"] * 65536.0);
    if (params.has("continental_base_elevation")) cfg.continental_base_elevation = (int64_t)((double)params["continental_base_elevation"] * 65536.0);
    if (params.has("margin_fraction")) cfg.margin_fraction = (int64_t)((double)params["margin_fraction"] * 65536.0);
    if (params.has("sea_floor_elevation")) cfg.sea_floor_elevation = (int64_t)((double)params["sea_floor_elevation"] * 65536.0);
    if (params.has("oceanic_base_elevation")) cfg.oceanic_base_elevation = (int64_t)((double)params["oceanic_base_elevation"] * 65536.0);
    if (params.has("island_arc_base_elevation")) cfg.island_arc_base_elevation = (int64_t)((double)params["island_arc_base_elevation"] * 65536.0);
    if (params.has("coastal_boundary_elevation")) cfg.coastal_boundary_elevation = (int64_t)((double)params["coastal_boundary_elevation"] * 65536.0);
    if (params.has("shelf_width")) cfg.shelf_width = (int64_t)((double)params["shelf_width"] * 65536.0);
    if (params.has("shelf_depth")) cfg.shelf_depth = (int64_t)((double)params["shelf_depth"] * 65536.0);
    if (params.has("detail_noise_scale")) cfg.detail_noise_scale = (int64_t)((double)params["detail_noise_scale"] * 65536.0);
    if (params.has("noise_octaves")) cfg.noise_octaves = (int)(int64_t)params["noise_octaves"];

    if (params.has("apply_erosion")) {
        bool e = params["apply_erosion"];
        _world.set_apply_erosion(e);
    }
    if (params.has("apply_coastal_erosion")) {
        bool ce = params["apply_coastal_erosion"];
        _world.set_apply_coastal_erosion(ce);
    }
    if (params.has("coastal_erosion_iterations")) {
        int64_t ci = params["coastal_erosion_iterations"];
        _world.set_coastal_erosion_iterations((int32_t)ci);
    }
    if (params.has("coastal_erosion_strength")) {
        double cs = params["coastal_erosion_strength"];
        _world.set_coastal_erosion_strength((int64_t)(cs * 65536.0));
    }
    if (params.has("apply_droplet_erosion")) {
        bool ade = params["apply_droplet_erosion"];
        _world.set_apply_droplet_erosion(ade);
    }
    if (params.has("droplet_count")) {
        int64_t dc = params["droplet_count"];
        _world.get_droplet_config_mut().droplet_count = (int32_t)dc;
    }
    if (params.has("droplet_erosion_rate")) {
        double er = params["droplet_erosion_rate"];
        _world.get_droplet_config_mut().erosion_rate = (int64_t)(er * 65536.0);
    }
    if (params.has("droplet_deposition_rate")) {
        double dr = params["droplet_deposition_rate"];
        _world.get_droplet_config_mut().deposition_rate = (int64_t)(dr * 65536.0);
    }
    if (params.has("river_min_area")) {
        int64_t rma = params["river_min_area"];
        _world.set_river_min_area((int32_t)rma);
    }
    if (params.has("river_width_multiplier")) {
        double rwm = params["river_width_multiplier"];
        _world.set_river_width_multiplier((int64_t)(rwm * 65536.0));
    }
    if (params.has("river_width_mult")) {
        double rwm = params["river_width_mult"];
        _world.set_river_width_multiplier((int64_t)(rwm * 65536.0));
    }
    if (params.has("river_carve_depth")) {
        double rcd = params["river_carve_depth"];
        _world.set_river_carve_depth((int64_t)(rcd * 65536.0));
    }
    if (params.has("center_bias")) {
        double val = (double)params["center_bias"];
        if (std::abs(val) > 1.5) {
            cfg.center_bias = (int64_t)((val / 100.0) * 65536.0);
        } else {
            cfg.center_bias = (int64_t)(val * 65536.0);
        }
    }
    if (params.has("velocity_min")) {
        double v = (double)params["velocity_min"];
        cfg.velocity_min = (int64_t)(v * 65536.0);
    }
    if (params.has("velocity_max")) {
        double v = (double)params["velocity_max"];
        cfg.velocity_max = (int64_t)(v * 65536.0);
    }
}

void SimBridge::set_params(const godot::Dictionary &params) {
    set_config(params);
}

godot::Dictionary SimBridge::get_config() const {
    godot::Dictionary dict;
    const auto& cfg = _world.get_tectonic_config();

    dict["seed"] = (int64_t)cfg.seed;
    dict["num_plates"] = (int64_t)cfg.num_plates;
    dict["num_fine_plates"] = (int64_t)cfg.num_fine_plates;
    dict["continent_chance"] = (double)cfg.continent_chance_pct;
    dict["warp_scale"] = (double)cfg.warp_scale / 65536.0;
    dict["warp_frequency"] = (int64_t)cfg.warp_frequency;
    dict["collision_uplift"] = (double)cfg.collision_uplift_scale / 65536.0;
    dict["subduction_arc"] = (double)cfg.subduction_arc_scale / 65536.0;
    dict["subduction_trench"] = (double)cfg.subduction_trench_scale / 65536.0;
    dict["fold_belt_width"] = (double)cfg.fold_belt_base_width / 65536.0;
    dict["rift_graben"] = (double)cfg.rift_graben_scale / 65536.0;
    dict["rift_shoulder"] = (double)cfg.rift_shoulder_scale / 65536.0;
    dict["continental_base_elevation"] = (double)cfg.continental_base_elevation / 65536.0;
    dict["margin_fraction"] = (double)cfg.margin_fraction / 65536.0;
    dict["sea_floor_elevation"] = (double)cfg.sea_floor_elevation / 65536.0;
    dict["oceanic_base_elevation"] = (double)cfg.oceanic_base_elevation / 65536.0;
    dict["island_arc_base_elevation"] = (double)cfg.island_arc_base_elevation / 65536.0;
    dict["coastal_boundary_elevation"] = (double)cfg.coastal_boundary_elevation / 65536.0;
    dict["shelf_width"] = (double)cfg.shelf_width / 65536.0;
    dict["shelf_depth"] = (double)cfg.shelf_depth / 65536.0;
    dict["detail_noise_scale"] = (double)cfg.detail_noise_scale / 65536.0;
    dict["noise_octaves"] = (int64_t)cfg.noise_octaves;

    dict["apply_erosion"] = _world.get_apply_erosion();
    dict["apply_coastal_erosion"] = _world.get_apply_coastal_erosion();
    dict["coastal_erosion_iterations"] = (int64_t)_world.get_coastal_erosion_iterations();
    dict["coastal_erosion_strength"] = (double)_world.get_coastal_erosion_strength() / 65536.0;
    dict["apply_droplet_erosion"] = _world.get_apply_droplet_erosion();
    dict["droplet_count"] = (int64_t)_world.get_droplet_config().droplet_count;
    dict["droplet_erosion_rate"] = (double)_world.get_droplet_config().erosion_rate / 65536.0;
    dict["droplet_deposition_rate"] = (double)_world.get_droplet_config().deposition_rate / 65536.0;
    dict["river_min_area"] = (int64_t)_world.get_river_min_area();
    dict["river_width_multiplier"] = (double)_world.get_river_width_multiplier() / 65536.0;
    dict["river_carve_depth"] = (double)_world.get_river_carve_depth() / 65536.0;
    dict["center_bias"] = (double)cfg.center_bias / 65536.0;
    dict["velocity_min"] = (double)cfg.velocity_min / 65536.0;
    dict["velocity_max"] = (double)cfg.velocity_max / 65536.0;

    return dict;
}

void SimBridge::set_tectonic_config(int64_t plates_min, int64_t plates_max, int64_t center_bias, int64_t continent_chance, int64_t vel_min, int64_t vel_max) {
    auto& cfg = _world.get_tectonic_config_mut();
    cfg.num_plates = (int32_t)plates_max;
    cfg.continent_chance_pct = (int32_t)continent_chance;
    if (std::abs(center_bias) > 1 && std::abs(center_bias) <= 100) {
        cfg.center_bias = (center_bias * ONE) / 100;
    } else if (std::abs(center_bias) > 100) {
        cfg.center_bias = center_bias;
    } else {
        cfg.center_bias = center_bias * ONE;
    }
    if (vel_min > 0) cfg.velocity_min = vel_min * 65536 / 1000;
    if (vel_max > 0) cfg.velocity_max = vel_max * 65536 / 1000;
}

bool SimBridge::load_tile_registry(godot::String path) {
    _world.load_tile_registry(path.utf8().get_data());
    return true; // Or return success based on if _tile_registry actually loaded it successfully (load_from_file returns void currently)
}

void SimBridge::step(int64_t move_x, int64_t move_y, int64_t aim_x, int64_t aim_y, int64_t actions) {
    InputFrame input;
    input.payload.player.move_x = (int32_t)move_x;
    input.payload.player.move_y = (int32_t)move_y;
    input.payload.player.aim_x = aim_x;
    input.payload.player.aim_y = aim_y;
    input.payload.player.actions = (uint32_t)actions;
    input.tick = _world.current_tick();

    _world.tick(input);
}

int64_t SimBridge::spawn_entity(int64_t type, int64_t x, int64_t y, int64_t radius, int64_t health, int64_t tags) {
    return (int64_t)_world.spawn_entity((EntityType)type, x, y, radius, (int32_t)health, (uint32_t)tags);
}

void SimBridge::kill_entity(int64_t id) {
    _world.kill_entity((uint32_t)id);
}

void SimBridge::clear_entities() {
    _world.clear_entities();
}

void SimBridge::equip_item(int64_t entity_id, int64_t slot, int64_t item_id) {
    _world.equip_item((uint32_t)entity_id, (int)slot, (uint64_t)item_id);
}

void SimBridge::unequip_item(int64_t entity_id, int64_t slot) {
    _world.unequip_item((uint32_t)entity_id, (int)slot);
}

int64_t SimBridge::get_map_width() const {
    return (int64_t)_world.get_map_width();
}

int64_t SimBridge::get_map_height() const {
    return (int64_t)_world.get_map_height();
}

godot::PackedInt64Array SimBridge::get_water_table() const {
    godot::PackedInt64Array arr;
    const auto& wt = _world.get_water_table();
    arr.resize(wt.size());
    int64_t* ptr = arr.ptrw();
    for (size_t i = 0; i < wt.size(); ++i) {
        ptr[i] = wt[i];
    }
    return arr;
}

godot::PackedByteArray SimBridge::get_aquifers() const {
    godot::PackedByteArray arr;
    const auto& aq = _world.get_aquifers();
    arr.resize(aq.size());
    if (!aq.empty()) {
        memcpy(arr.ptrw(), aq.data(), aq.size());
    }
    return arr;
}

godot::PackedByteArray SimBridge::get_rivers() const {
    godot::PackedByteArray arr;
    const auto& r = _world.get_rivers();
    arr.resize(r.size());
    if (!r.empty()) {
        memcpy(arr.ptrw(), r.data(), r.size());
    }
    return arr;
}

godot::PackedInt32Array SimBridge::get_flow_targets() const {
    godot::PackedInt32Array arr;
    const auto& ft = _world.get_flow_targets();
    arr.resize(ft.size());
    if (!ft.empty()) {
        memcpy(arr.ptrw(), ft.data(), ft.size() * sizeof(int32_t));
    }
    return arr;
}

godot::PackedByteArray SimBridge::get_chunk_tiers() const {
    godot::PackedByteArray arr;
    const auto& t = _world.get_chunk_tiers();
    arr.resize(t.size());
    if (!t.empty()) {
        memcpy(arr.ptrw(), t.data(), t.size());
    }
    return arr;
}

godot::PackedInt64Array SimBridge::get_soil_phosphorus() const {
    godot::PackedInt64Array arr;
    const auto& t = _world.get_soil_phosphorus();
    arr.resize(t.size());
    int64_t* ptr = arr.ptrw();
    for (size_t i = 0; i < t.size(); ++i) {
        ptr[i] = t[i];
    }
    return arr;
}

godot::PackedInt64Array SimBridge::get_soil_potassium() const {
    godot::PackedInt64Array arr;
    const auto& t = _world.get_soil_potassium();
    arr.resize(t.size());
    int64_t* ptr = arr.ptrw();
    for (size_t i = 0; i < t.size(); ++i) {
        ptr[i] = t[i];
    }
    return arr;
}

godot::PackedInt64Array SimBridge::get_soil_calcium() const {
    godot::PackedInt64Array arr;
    const auto& t = _world.get_soil_calcium();
    arr.resize(t.size());
    int64_t* ptr = arr.ptrw();
    for (size_t i = 0; i < t.size(); ++i) {
        ptr[i] = t[i];
    }
    return arr;
}

godot::PackedInt64Array SimBridge::get_soil_magnesium() const {
    godot::PackedInt64Array arr;
    const auto& t = _world.get_soil_magnesium();
    arr.resize(t.size());
    int64_t* ptr = arr.ptrw();
    for (size_t i = 0; i < t.size(); ++i) {
        ptr[i] = t[i];
    }
    return arr;
}

godot::PackedInt64Array SimBridge::get_soil_sulfur() const {
    godot::PackedInt64Array arr;
    const auto& t = _world.get_soil_sulfur();
    arr.resize(t.size());
    int64_t* ptr = arr.ptrw();
    for (size_t i = 0; i < t.size(); ++i) {
        ptr[i] = t[i];
    }
    return arr;
}


godot::PackedInt64Array SimBridge::get_soil_nitrogen() const {
    godot::PackedInt64Array arr;
    const auto& t = _world.get_soil_nitrogen();
    arr.resize(t.size());
    int64_t* ptr = arr.ptrw();
    for (size_t i = 0; i < t.size(); ++i) {
        ptr[i] = t[i];
    }
    return arr;
}

godot::PackedInt64Array SimBridge::get_soil_compactness() const {
    godot::PackedInt64Array arr;
    const auto& t = _world.get_soil_compactness();
    arr.resize(t.size());
    int64_t* ptr = arr.ptrw();
    for (size_t i = 0; i < t.size(); ++i) {
        ptr[i] = t[i];
    }
    return arr;
}

godot::Dictionary SimBridge::get_room_type_info() const {
    godot::Dictionary dict;
    for (const auto& pair : _world.get_tile_registry().get_blueprints()) {
        if (pair.second.type_hash != 0) {
            dict[(int64_t)pair.second.type_hash] = String(pair.second.type_name.c_str());
        }
    }
    return dict;
}

TypedArray<int64_t> SimBridge::get_entity_state(int64_t id) const {
    TypedArray<int64_t> state;
    uint32_t idx = _world.get_dense_idx((uint32_t)id);
    
    if (idx != 0xFFFFFFFF) {
        const ChaosState& chaos = _world.get_chaos();
        state.push_back(chaos.positions_x[idx]);
        state.push_back(chaos.positions_y[idx]);
        state.push_back(chaos.velocities_x[idx]);
        state.push_back(chaos.velocities_y[idx]);
        state.push_back((int64_t)chaos.healths[idx]);
        state.push_back((int64_t)chaos.flags[idx]);
        state.push_back(chaos.radii[idx]);
        state.push_back((int64_t)chaos.tags[idx]);
    }
    
    return state;
}

godot::Dictionary SimBridge::get_active_entities() const {
    godot::Dictionary dict;
    const ChaosState& chaos = _world.get_chaos();
    for (size_t i = 0; i < chaos.size(); ++i) {
        if (!(chaos.flags[i] & (uint8_t)EntityFlags::DEAD)) {
            dict[(int64_t)chaos.dense_ids[i]] = (int64_t)chaos.types[i];
        }
    }
    return dict;
}

godot::PackedFloat64Array SimBridge::get_render_states() const {
    godot::PackedFloat64Array arr;
    const ChaosState& chaos = _world.get_chaos();
    
    size_t active_count = 0;
    for (size_t i = 0; i < chaos.size(); ++i) {
        if (!(chaos.flags[i] & (uint8_t)EntityFlags::DEAD)) {
            active_count++;
        }
    }
    
    arr.resize((int64_t)(active_count * 8));
    double* ptr = arr.ptrw();
    
    size_t out_idx = 0;
    for (size_t i = 0; i < chaos.size(); ++i) {
        if (!(chaos.flags[i] & (uint8_t)EntityFlags::DEAD)) {
            ptr[out_idx++] = (double)chaos.dense_ids[i];
            ptr[out_idx++] = (double)chaos.types[i];
            ptr[out_idx++] = (double)chaos.positions_x[i] / 65536.0;
            ptr[out_idx++] = (double)chaos.positions_y[i] / 65536.0;
            ptr[out_idx++] = (double)chaos.velocities_x[i] / 65536.0;
            ptr[out_idx++] = (double)chaos.velocities_y[i] / 65536.0;
            ptr[out_idx++] = (double)chaos.radii[i] / 65536.0;
            ptr[out_idx++] = (double)chaos.tags[i];
        }
    }
    
    return arr;
}

godot::PackedFloat64Array SimBridge::get_player_render_state(int64_t player_id) const {
    godot::PackedFloat64Array arr;
    const ChaosState& chaos = _world.get_chaos();
    uint32_t idx = 0xFFFFFFFF;
    if (player_id > 0) {
        idx = _world.get_dense_idx(static_cast<EntityID>(player_id));
    } else {
        for (size_t i = 0; i < chaos.size(); ++i) {
            if (chaos.types[i] == EntityType::PLAYER && !(chaos.flags[i] & (uint8_t)EntityFlags::DEAD)) {
                idx = static_cast<uint32_t>(i);
                break;
            }
        }
    }
    if (idx == 0xFFFFFFFF || idx >= chaos.size() || (chaos.flags[idx] & (uint8_t)EntityFlags::DEAD)) {
        return arr;
    }
    arr.resize(8);
    double* ptr = arr.ptrw();
    ptr[0] = (double)chaos.dense_ids[idx];
    ptr[1] = (double)chaos.types[idx];
    ptr[2] = (double)chaos.positions_x[idx] / 65536.0;
    ptr[3] = (double)chaos.positions_y[idx] / 65536.0;
    ptr[4] = (double)chaos.velocities_x[idx] / 65536.0;
    ptr[5] = (double)chaos.velocities_y[idx] / 65536.0;
    ptr[6] = (double)chaos.radii[idx] / 65536.0;
    ptr[7] = (double)chaos.tags[idx];
    return arr;
}

godot::Dictionary SimBridge::generate_item(int64_t id) const {
    ItemData item = ItemData::generate((uint64_t)id);
    return item.to_dict();
}

int64_t SimBridge::current_tick() const {
    return (int64_t)_world.current_tick();
}

int64_t SimBridge::get_state_hash() const {
    return (int64_t)_world.get_state_hash();
}

godot::PackedByteArray SimBridge::take_snapshot() const {
    std::vector<uint8_t> buf = SimWorld::serialize_snapshot(_world.snapshot());
    
    godot::PackedByteArray pba;
    pba.resize((int64_t)buf.size());
    memcpy(pba.ptrw(), buf.data(), buf.size());
    return pba;
}

void SimBridge::restore_snapshot(godot::PackedByteArray data) {
    if (data.is_empty()) return;
    if (data.size() < 32) return;
    BisectSnapshot snap;
    if (SimWorld::deserialize_snapshot(snap, data.ptr(), (size_t)data.size()) != nullptr) {
        _world.restore(snap);
    }
}

bool SimBridge::till_soil(int64_t x, int64_t y) {
    return _world.till_soil((int32_t)x, (int32_t)y);
}

bool SimBridge::water_soil(int64_t x, int64_t y, double amount) {
    int64_t amt_fixed = (amount > 0.0) ? (int64_t)(amount * 65536.0) : (30LL * ONE);
    return _world.water_soil((int32_t)x, (int32_t)y, amt_fixed);
}

bool SimBridge::plant_crop(int64_t x, int64_t y, int64_t crop_type, int64_t prefix, int64_t suffix, int64_t implicit) {
    return _world.plant_crop((int32_t)x, (int32_t)y, (uint8_t)crop_type, (uint8_t)prefix, (uint8_t)suffix, (uint8_t)implicit);
}

bool SimBridge::harvest_crop(int64_t x, int64_t y) {
    return _world.harvest_crop((int32_t)x, (int32_t)y);
}

bool SimBridge::is_crop_mature(int64_t x, int64_t y) const {
    return _world.is_crop_mature((int32_t)x, (int32_t)y);
}

double SimBridge::get_soil_moisture(int64_t x, int64_t y) const {
    return (double)_world.get_soil_moisture((int32_t)x, (int32_t)y) / 65536.0;
}

int64_t SimBridge::get_soil_moisture_fixed(int64_t x, int64_t y) const {
    return (int64_t)_world.get_soil_moisture((int32_t)x, (int32_t)y);
}

double SimBridge::get_soil_compactness_at(int64_t x, int64_t y) const {
    return (double)_world.get_soil_compactness((int32_t)x, (int32_t)y) / 65536.0;
}

int64_t SimBridge::get_soil_compactness_fixed_at(int64_t x, int64_t y) const {
    return (int64_t)_world.get_soil_compactness((int32_t)x, (int32_t)y);
}

int64_t SimBridge::get_last_dropped_item() const {
    return (int64_t)_world.get_last_dropped_item();
}

godot::Dictionary SimBridge::get_last_generated_item() const {
    return _world.get_last_generated_item().to_dict();
}

godot::PackedByteArray SimBridge::get_crop_types() const {
    godot::PackedByteArray arr;
    const auto& t = _world.get_crop_type();
    arr.resize(t.size());
    if (!t.empty()) {
        memcpy(arr.ptrw(), t.data(), t.size());
    }
    return arr;
}

godot::PackedByteArray SimBridge::get_crop_prefixes() const {
    godot::PackedByteArray arr;
    const auto& t = _world.get_crop_prefix();
    arr.resize(t.size());
    if (!t.empty()) {
        memcpy(arr.ptrw(), t.data(), t.size());
    }
    return arr;
}

godot::PackedByteArray SimBridge::get_crop_suffixes() const {
    godot::PackedByteArray arr;
    const auto& t = _world.get_crop_suffix();
    arr.resize(t.size());
    if (!t.empty()) {
        memcpy(arr.ptrw(), t.data(), t.size());
    }
    return arr;
}

godot::PackedByteArray SimBridge::get_crop_implicits() const {
    godot::PackedByteArray arr;
    const auto& t = _world.get_crop_implicit();
    arr.resize(t.size());
    if (!t.empty()) {
        memcpy(arr.ptrw(), t.data(), t.size());
    }
    return arr;
}

godot::PackedInt64Array SimBridge::get_crop_growth() const {
    godot::PackedInt64Array arr;
    const auto& t = _world.get_crop_growth();
    arr.resize(t.size());
    int64_t* ptr = arr.ptrw();
    for (size_t i = 0; i < t.size(); ++i) {
        ptr[i] = t[i];
    }
    return arr;
}

godot::PackedInt64Array SimBridge::get_crop_health() const {
    godot::PackedInt64Array arr;
    const auto& t = _world.get_crop_health();
    arr.resize(t.size());
    int64_t* ptr = arr.ptrw();
    for (size_t i = 0; i < t.size(); ++i) {
        ptr[i] = t[i];
    }
    return arr;
}

void SimBridge::apply_fertilizer(int64_t x, int64_t y, int64_t n, int64_t p, int64_t k, int64_t ca, int64_t mg, int64_t s) {
    _world.apply_fertilizer((int32_t)x, (int32_t)y, n, p, k, ca, mg, s);
}

godot::PackedByteArray SimBridge::get_lakes() const {
    godot::PackedByteArray arr;
    const auto& t = _world.get_lakes();
    arr.resize(t.size());
    if (!t.empty()) {
        memcpy(arr.ptrw(), t.data(), t.size());
    }
    return arr;
}

godot::PackedByteArray SimBridge::get_structure_types() const {
    godot::PackedByteArray arr;
    const auto& t = _world.get_structure_type();
    arr.resize(t.size());
    if (!t.empty()) {
        memcpy(arr.ptrw(), t.data(), t.size());
    }
    return arr;
}

godot::PackedInt64Array SimBridge::get_water_pressures() const {
    godot::PackedInt64Array arr;
    const auto& t = _world.get_water_pressure();
    arr.resize(t.size());
    int64_t* ptr = arr.ptrw();
    for (size_t i = 0; i < t.size(); ++i) {
        ptr[i] = t[i];
    }
    return arr;
}

bool SimBridge::can_place_structure(int64_t x, int64_t y, int64_t structure_type) const {
    return _world.can_place_structure((int32_t)x, (int32_t)y, (uint8_t)structure_type);
}

bool SimBridge::try_place_structure(int64_t x, int64_t y, int64_t structure_type) {
    return _world.try_place_structure((int32_t)x, (int32_t)y, (uint8_t)structure_type);
}

void SimBridge::place_structure(int64_t x, int64_t y, int64_t structure_type) {
    _world.place_structure((int32_t)x, (int32_t)y, (uint8_t)structure_type);
}

bool SimBridge::remove_structure(int64_t x, int64_t y) {
    int32_t w = _world.get_map_width();
    int32_t h = _world.get_map_height();
    if (x < 0 || x >= w || y < 0 || y >= h) return false;
    const auto& st = _world.get_structure_type();
    size_t idx = static_cast<size_t>(y) * w + static_cast<size_t>(x);
    if (idx >= st.size() || st[idx] == 0) return false;
    _world.remove_structure((int32_t)x, (int32_t)y);
    return true;
}

double SimBridge::get_time_of_day() const {
    return (double)_world.get_time_of_day() / 65536.0;
}

double SimBridge::get_solar_irradiance() const {
    return (double)_world.get_solar_irradiance() / 65536.0;
}

godot::Dictionary SimBridge::get_power_summary() const {
    godot::Dictionary d;
    d["total_gen"] = (double)_world.get_total_power_gen() / 65536.0;
    d["solar_gen"] = (double)_world.get_solar_power_gen() / 65536.0;
    d["hydro_gen"] = (double)_world.get_hydro_power_gen() / 65536.0;
    d["total_demand"] = (double)_world.get_total_power_demand() / 65536.0;
    d["total_stored"] = (double)_world.get_total_power_stored() / 65536.0;
    d["total_capacity"] = (double)_world.get_total_power_capacity() / 65536.0;
    d["time_of_day"] = get_time_of_day();
    d["solar_irradiance"] = get_solar_irradiance();
    return d;
}

godot::Dictionary SimBridge::get_tile_info(int64_t x, int64_t y) const {
    godot::Dictionary d;
    int32_t w = _world.get_map_width();
    int32_t h = _world.get_map_height();
    if (x < 0 || x >= w || y < 0 || y >= h) {
        d["valid"] = false;
        return d;
    }
    size_t idx = static_cast<size_t>(y) * w + x;
    d["valid"] = true;
    d["x"] = x;
    d["y"] = y;

    const auto& surf = _world.get_surface_type();
    const auto& wt = _world.get_water_table();
    const auto& comp = _world.get_soil_compactness();
    const auto& n_arr = _world.get_soil_nitrogen();
    const auto& p_arr = _world.get_soil_phosphorus();
    const auto& k_arr = _world.get_soil_potassium();
    const auto& ct = _world.get_crop_type();
    const auto& cg = _world.get_crop_growth();
    const auto& ch = _world.get_crop_health();
    const auto& cp = _world.get_crop_prefix();
    const auto& cs = _world.get_crop_suffix();
    const auto& ci = _world.get_crop_implicit();
    const auto& st = _world.get_structure_type();
    const auto& wp = _world.get_water_pressure();
    const auto& aq = _world.get_aquifers();
    const auto& tp = _world.get_tile_powered();
    const auto& pg = _world.get_power_generated();
    const auto& pc = _world.get_power_consumed();
    const auto& ps = _world.get_power_stored();
    const auto& gid = _world.get_power_grid_id();

    d["surface_type"] = idx < surf.size() ? (int64_t)surf[idx] : 0;
    d["moisture"] = idx < wt.size() ? (double)wt[idx] / 65536.0 : 0.0;
    d["compactness"] = idx < comp.size() ? (double)comp[idx] / 65536.0 : 0.0;
    d["nitrogen"] = idx < n_arr.size() ? (double)n_arr[idx] / 65536.0 : 0.0;
    d["phosphorus"] = idx < p_arr.size() ? (double)p_arr[idx] / 65536.0 : 0.0;
    d["potassium"] = idx < k_arr.size() ? (double)k_arr[idx] / 65536.0 : 0.0;
    d["crop_type"] = idx < ct.size() ? (int64_t)ct[idx] : 0;
    d["crop_growth"] = idx < cg.size() ? (double)cg[idx] / 65536.0 : 0.0;
    d["crop_health"] = idx < ch.size() ? (double)ch[idx] / 65536.0 : 0.0;
    d["crop_prefix"] = idx < cp.size() ? (int64_t)cp[idx] : 0;
    d["crop_suffix"] = idx < cs.size() ? (int64_t)cs[idx] : 0;
    d["crop_implicit"] = idx < ci.size() ? (int64_t)ci[idx] : 0;
    d["structure_type"] = idx < st.size() ? (int64_t)st[idx] : 0;
    d["water_pressure"] = idx < wp.size() ? (double)wp[idx] / 65536.0 : 0.0;
    d["has_aquifer"] = idx < aq.size() ? (aq[idx] != 0) : false;
    d["powered"] = idx < tp.size() ? (int64_t)tp[idx] : 0;
    d["power_gen"] = idx < pg.size() ? (double)pg[idx] / 65536.0 : 0.0;
    d["power_demand"] = idx < pc.size() ? (double)pc[idx] / 65536.0 : 0.0;
    d["power_stored"] = idx < ps.size() ? (double)ps[idx] / 65536.0 : 0.0;
    d["power_capacity"] = (double)SimWorld::BATTERY_CAPACITY / 65536.0;
    d["power_grid_id"] = idx < gid.size() ? (int64_t)gid[idx] : -1;
    d["has_tree"] = _world.has_alive_tree_at((int32_t)x, (int32_t)y);
    return d;
}

godot::TypedArray<godot::Dictionary> SimBridge::get_placed_structures() const {
    godot::TypedArray<godot::Dictionary> arr;
    int32_t w = _world.get_map_width();
    if (w <= 0) return arr;

    const auto& indices = _world.get_placed_structures();
    const auto& st = _world.get_structure_type();
    const auto& wp = _world.get_water_pressure();
    const auto& tp = _world.get_tile_powered();
    const auto& pg = _world.get_power_generated();
    const auto& pc = _world.get_power_consumed();
    const auto& ps = _world.get_power_stored();
    const auto& gid = _world.get_power_grid_id();

    for (int32_t idx : indices) {
        if (idx < 0 || (size_t)idx >= st.size() || st[idx] == 0) continue;
        godot::Dictionary d;
        d["x"] = (int64_t)(idx % w);
        d["y"] = (int64_t)(idx / w);
        d["type"] = (int64_t)st[idx];
        d["water_pressure"] = (size_t)idx < wp.size() ? (double)wp[idx] / 65536.0 : 0.0;
        d["powered"] = (size_t)idx < tp.size() ? (int64_t)tp[idx] : 0;
        d["power_gen"] = (size_t)idx < pg.size() ? (double)pg[idx] / 65536.0 : 0.0;
        d["power_demand"] = (size_t)idx < pc.size() ? (double)pc[idx] / 65536.0 : 0.0;
        d["power_stored"] = (size_t)idx < ps.size() ? (double)ps[idx] / 65536.0 : 0.0;
        d["grid_id"] = (size_t)idx < gid.size() ? (int64_t)gid[idx] : -1;
        arr.push_back(d);
    }
    return arr;
}

godot::TypedArray<godot::Dictionary> SimBridge::get_planted_crops() const {
    godot::TypedArray<godot::Dictionary> arr;
    int32_t w = _world.get_map_width();
    if (w <= 0) return arr;

    const auto& indices = _world.get_planted_tile_indices();
    const auto& ct = _world.get_crop_type();
    const auto& cg = _world.get_crop_growth();
    const auto& ch = _world.get_crop_health();
    const auto& cp = _world.get_crop_prefix();
    const auto& cs = _world.get_crop_suffix();
    const auto& ci = _world.get_crop_implicit();

    for (int32_t idx : indices) {
        if (idx < 0 || (size_t)idx >= ct.size() || ct[idx] == 0) continue;
        godot::Dictionary d;
        d["x"] = (int64_t)(idx % w);
        d["y"] = (int64_t)(idx / w);
        d["type"] = (int64_t)ct[idx];
        d["growth"] = (size_t)idx < cg.size() ? (double)cg[idx] / 65536.0 : 0.0;
        d["health"] = (size_t)idx < ch.size() ? (double)ch[idx] / 65536.0 : 0.0;
        d["prefix"] = (size_t)idx < cp.size() ? (int64_t)cp[idx] : 0;
        d["suffix"] = (size_t)idx < cs.size() ? (int64_t)cs[idx] : 0;
        d["implicit"] = (size_t)idx < ci.size() ? (int64_t)ci[idx] : 0;
        arr.push_back(d);
    }
    return arr;
}

godot::PackedInt32Array SimBridge::get_tilled_tiles() const {
    godot::PackedInt32Array arr;
    const auto& surf = _world.get_surface_type();
    for (size_t i = 0; i < surf.size(); ++i) {
        if (surf[i] == static_cast<uint8_t>(Generation::SurfaceType::TILLED_SOIL)) {
            arr.push_back(static_cast<int32_t>(i));
        }
    }
    return arr;
}

godot::TypedArray<godot::Dictionary> SimBridge::get_tilled_tiles_with_moisture() const {
    godot::TypedArray<godot::Dictionary> arr;
    int32_t w = _world.get_map_width();
    if (w <= 0) return arr;
    const auto& surf = _world.get_surface_type();
    const auto& wt = _world.get_water_table();
    const uint8_t tilled = static_cast<uint8_t>(Generation::SurfaceType::TILLED_SOIL);
    for (size_t i = 0; i < surf.size(); ++i) {
        if (surf[i] == tilled) {
            godot::Dictionary d;
            d["x"] = static_cast<int64_t>(i % w);
            d["y"] = static_cast<int64_t>(i / w);
            d["moisture"] = (i < wt.size()) ? (static_cast<double>(wt[i]) / 65536.0) : 0.0;
            arr.push_back(d);
        }
    }
    return arr;
}

int64_t SimBridge::spawn_bot(int64_t bot_type, int64_t x, int64_t y) {
    return (int64_t)_world.spawn_bot((uint8_t)bot_type, x, y);
}

void SimBridge::set_bot_job(int64_t bot_id, int64_t job, int64_t tx, int64_t ty, int64_t seed_type) {
    _world.set_bot_job((EntityID)bot_id, (uint8_t)job, (int32_t)tx, (int32_t)ty, (uint8_t)seed_type);
}

void SimBridge::upload_bot_program(int64_t bot_id, godot::PackedInt64Array opcodes) {
    std::vector<uint16_t> vec(opcodes.size());
    for (int i = 0; i < opcodes.size(); ++i) {
        vec[i] = (uint16_t)opcodes[i];
    }
    _world.upload_bot_program((EntityID)bot_id, vec);
}

void SimBridge::wire_bot_ports(int64_t bot_id, int64_t sx, int64_t sy, int64_t ax, int64_t ay) {
    _world.wire_bot_ports((EntityID)bot_id, (int32_t)sx, (int32_t)sy, (int32_t)ax, (int32_t)ay);
}

godot::Dictionary SimBridge::get_bot_state(int64_t bot_id) const {
    godot::Dictionary dict;
    for (const auto& b : _world.get_bot_states()) {
        if (b.entity_id == (EntityID)bot_id) {
            dict["entity_id"] = (int64_t)b.entity_id;
            dict["bot_type"] = (int64_t)b.bot_type;
            dict["current_job"] = (int64_t)b.current_job;
            dict["target_x"] = (int64_t)b.target_x;
            dict["target_y"] = (int64_t)b.target_y;
            dict["seed_type"] = (int64_t)b.seed_type;
            dict["pc"] = (int64_t)b.pc;
            dict["program_size"] = (int64_t)b.program_size;
            dict["cmp_result"] = (int64_t)b.cmp_result;
            dict["sensor_x"] = (int64_t)b.sensor_x;
            dict["sensor_y"] = (int64_t)b.sensor_y;
            dict["actuator_x"] = (int64_t)b.actuator_x;
            dict["actuator_y"] = (int64_t)b.actuator_y;
            
            godot::PackedInt64Array regs;
            regs.resize(4);
            for (int i = 0; i < 4; ++i) {
                regs[i] = b.registers[i];
            }
            dict["registers"] = regs;
            break;
        }
    }
    return dict;
}

godot::Array SimBridge::get_all_bots() const {
    godot::Array arr;
    for (const auto& b : _world.get_bot_states()) {
        arr.push_back((int64_t)b.entity_id);
    }
    return arr;
}

godot::PackedByteArray SimBridge::get_actuator_activated() const {
    godot::PackedByteArray arr;
    const auto& t = _world.get_actuator_activated();
    arr.resize(t.size());
    for (size_t i = 0; i < t.size(); ++i) {
        arr[i] = t[i];
    }
    return arr;
}

int64_t SimBridge::get_weather_state() const {
    return (int64_t)_world.get_weather_state();
}

int64_t SimBridge::get_weather_timer() const {
    return (int64_t)_world.get_weather_timer();
}

int64_t SimBridge::get_co2_level() const {
    return (int64_t)_world.get_co2_level();
}

godot::PackedInt32Array SimBridge::get_elevation() const {
    godot::PackedInt32Array arr;
    const auto& t = _world.get_elevation();
    arr.resize(t.size());
    if (!t.empty()) {
        memcpy(arr.ptrw(), t.data(), t.size() * sizeof(int32_t));
    }
    return arr;
}

godot::PackedByteArray SimBridge::get_biome() const {
    godot::PackedByteArray arr;
    const auto& t = _world.get_biome();
    arr.resize(t.size());
    if (!t.empty()) {
        memcpy(arr.ptrw(), t.data(), t.size());
    }
    return arr;
}

void SimBridge::generate_player_map(int64_t seed, int64_t width, int64_t height, int64_t cell_size_fixed) {
    _world.generate_player_map((uint64_t)seed, width, height, cell_size_fixed);
}

godot::PackedByteArray SimBridge::get_surface_types() const {
    godot::PackedByteArray arr;
    const auto& t = _world.get_surface_type();
    arr.resize(t.size());
    if (!t.empty()) {
        memcpy(arr.ptrw(), t.data(), t.size());
    }
    return arr;
}

int64_t SimBridge::get_surface_type_at(int64_t x, int64_t y) const {
    int32_t w = _world.get_map_width();
    int32_t h = _world.get_map_height();
    if (x < 0 || x >= w || y < 0 || y >= h) return 0;
    const auto& t = _world.get_surface_type();
    size_t idx = static_cast<size_t>(y) * w + static_cast<size_t>(x);
    if (idx >= t.size()) return 0;
    return static_cast<int64_t>(t[idx]);
}

godot::PackedByteArray SimBridge::get_mineral_types() const {
    godot::PackedByteArray arr;
    const auto& t = _world.get_mineral_type();
    arr.resize(t.size());
    if (!t.empty()) {
        memcpy(arr.ptrw(), t.data(), t.size());
    }
    return arr;
}

godot::Vector2i SimBridge::get_starter_spawn() const {
    return godot::Vector2i(_world.get_starter_spawn_x(), _world.get_starter_spawn_y());
}

int64_t SimBridge::get_starter_pond_volume() const {
    return _world.get_starter_pond_volume();
}

int64_t SimBridge::get_starter_pond_max() const {
    return _world.get_starter_pond_max();
}

double SimBridge::get_starter_pond_percent() const {
    int64_t max_v = _world.get_starter_pond_max();
    if (max_v <= 0) return 0.0;
    return (double)_world.get_starter_pond_volume() / (double)max_v * 100.0;
}

godot::PackedInt64Array SimBridge::get_reservoir_volumes() const {
    godot::PackedInt64Array arr;
    const auto& res = _world.get_hydraulic_graph().get_reservoirs();
    arr.resize(res.size());
    int64_t* ptr = arr.ptrw();
    for (size_t i = 0; i < res.size(); ++i) {
        ptr[i] = res[i].current_volume;
    }
    return arr;
}

int64_t SimBridge::get_river_count() const {
    return static_cast<int64_t>(_world.get_hydraulic_graph().get_river_belts().size());
}

godot::PackedInt64Array SimBridge::get_river_water_levels() const {
    godot::PackedInt64Array arr;
    const auto& rivers = _world.get_hydraulic_graph().get_river_belts();
    arr.resize(rivers.size());
    int64_t* ptr = arr.ptrw();
    for (size_t i = 0; i < rivers.size(); ++i) {
        ptr[i] = rivers[i].water_level;
    }
    return arr;
}

godot::PackedInt64Array SimBridge::get_river_flow_rates() const {
    godot::PackedInt64Array arr;
    const auto& rivers = _world.get_hydraulic_graph().get_river_belts();
    arr.resize(rivers.size());
    int64_t* ptr = arr.ptrw();
    for (size_t i = 0; i < rivers.size(); ++i) {
        ptr[i] = rivers[i].flow_rate;
    }
    return arr;
}

godot::PackedInt64Array SimBridge::get_river_max_rates() const {
    godot::PackedInt64Array arr;
    const auto& rivers = _world.get_hydraulic_graph().get_river_belts();
    arr.resize(rivers.size());
    int64_t* ptr = arr.ptrw();
    for (size_t i = 0; i < rivers.size(); ++i) {
        ptr[i] = rivers[i].max_rate;
    }
    return arr;
}

godot::PackedInt64Array SimBridge::get_river_pump_rates() const {
    godot::PackedInt64Array arr;
    const auto& rivers = _world.get_hydraulic_graph().get_river_belts();
    arr.resize(rivers.size());
    int64_t* ptr = arr.ptrw();
    for (size_t i = 0; i < rivers.size(); ++i) {
        ptr[i] = rivers[i].pump_rate;
    }
    return arr;
}

godot::Dictionary SimBridge::get_river_pipe_info(int64_t index) const {
    godot::Dictionary dict;
    const auto& rivers = _world.get_hydraulic_graph().get_river_belts();
    if (index >= 0 && index < static_cast<int64_t>(rivers.size())) {
        const auto& b = rivers[index];
        dict["id"] = (int64_t)b.id;
        dict["from_node"] = (int64_t)b.from_node;
        dict["to_node"] = (int64_t)b.to_node;
        dict["tile_count"] = (int64_t)b.tile_count;
        dict["max_rate"] = b.max_rate;
        dict["pump_rate"] = b.pump_rate;
        dict["flow_rate"] = b.flow_rate;
        dict["water_level"] = b.water_level;
        dict["water_level_pct"] = (double)b.water_level / 65536.0;
        dict["is_dry"] = b.is_dry;
    }
    return dict;
}

godot::Dictionary SimBridge::get_tectonic_sample(double x, double y) const {
    godot::Dictionary dict;
    int64_t xf = static_cast<int64_t>(x * 65536.0);
    int64_t yf = static_cast<int64_t>(y * 65536.0);
    const auto& tmap = _world.get_tectonic_heightmap();
    Tectonics::TectonicSample sample = tmap.sample(xf, yf);

    dict["elevation"] = sample.final_elevation_float();
    dict["elevation_base"] = sample.base_elevation_float();
    dict["elevation_tectonic"] = sample.tectonic_elevation_float();
    dict["elevation_noise"] = static_cast<double>(sample.elevation_noise) / 65536.0;
    dict["primary_plate_id"] = static_cast<int64_t>(sample.primary_plate_id);
    dict["secondary_plate_id"] = static_cast<int64_t>(sample.secondary_plate_id);
    dict["dist_to_boundary"] = static_cast<double>(sample.dist_to_boundary) / 65536.0;
    dict["convergence_rate"] = static_cast<double>(sample.convergence_rate) / 65536.0;
    dict["shear_rate"] = static_cast<double>(sample.shear_rate) / 65536.0;
    dict["boundary_type"] = static_cast<int64_t>(sample.boundary_type);
    return dict;
}

godot::TypedArray<godot::Dictionary> SimBridge::get_tectonic_nodes() const {
    godot::TypedArray<godot::Dictionary> arr;
    const auto& nodes = _world.get_tectonic_heightmap().get_nodes();
    for (const auto& node : nodes) {
        godot::Dictionary d;
        d["id"] = static_cast<int64_t>(node.id);
        d["plate_id"] = static_cast<int64_t>(node.get_plate_id());
        d["pos_x"] = static_cast<double>(node.position.x) / 65536.0;
        d["pos_y"] = static_cast<double>(node.position.y) / 65536.0;
        d["vel_x"] = static_cast<double>(node.velocity.x) / 65536.0;
        d["vel_y"] = static_cast<double>(node.velocity.y) / 65536.0;
        d["plate_type"] = static_cast<int64_t>(node.plate_type);
        d["base_elevation"] = static_cast<double>(node.base_elevation) / 65536.0;
        d["crust_thickness"] = static_cast<double>(node.crust_thickness) / 65536.0;
        d["crust_rigidity"] = static_cast<double>(node.crust_rigidity) / 65536.0;
        arr.push_back(d);
    }
    return arr;
}

godot::TypedArray<godot::Dictionary> SimBridge::get_macro_edges() const {
    godot::TypedArray<godot::Dictionary> arr;
    const auto& edges = _world.get_tectonic_heightmap().get_macro_edges();
    for (const auto& e : edges) {
        godot::Dictionary d;
        d["id"] = static_cast<int64_t>(e.id);
        d["plate_a"] = static_cast<int64_t>(e.plate_a);
        d["plate_b"] = static_cast<int64_t>(e.plate_b);
        d["plate_id_a"] = static_cast<int64_t>(e.plate_id_a);
        d["plate_id_b"] = static_cast<int64_t>(e.plate_id_b);
        d["plate_type_a"] = static_cast<int64_t>(e.plate_type_a);
        d["plate_type_b"] = static_cast<int64_t>(e.plate_type_b);
        d["v0_x"] = static_cast<double>(e.v0.x) / 65536.0;
        d["v0_y"] = static_cast<double>(e.v0.y) / 65536.0;
        d["v1_x"] = static_cast<double>(e.v1.x) / 65536.0;
        d["v1_y"] = static_cast<double>(e.v1.y) / 65536.0;
        d["length"] = static_cast<double>(e.length) / 65536.0;
        d["normal_x"] = static_cast<double>(e.normal.x) / 65536.0;
        d["normal_y"] = static_cast<double>(e.normal.y) / 65536.0;
        d["tangent_x"] = static_cast<double>(e.tangent.x) / 65536.0;
        d["tangent_y"] = static_cast<double>(e.tangent.y) / 65536.0;
        d["convergence_rate"] = static_cast<double>(e.convergence_rate) / 65536.0;
        d["shear_rate"] = static_cast<double>(e.shear_rate) / 65536.0;
        d["impact_force"] = static_cast<double>(e.impact_force) / 65536.0;
        d["boundary_type"] = static_cast<int64_t>(e.boundary_type);
        d["alpha"] = static_cast<double>(e.alpha) / 65536.0;
        d["peak_uplift"] = static_cast<double>(e.peak_uplift) / 65536.0;
        d["a_overrides"] = e.a_overrides;
        arr.push_back(d);
    }
    return arr;
}

godot::TypedArray<godot::Dictionary> SimBridge::get_macro_plates() const {
    godot::TypedArray<godot::Dictionary> arr;
    const auto& plates = _world.get_tectonic_heightmap().get_macro_plates();
    for (const auto& plate : plates) {
        godot::Dictionary d;
        d["id"] = static_cast<int64_t>(plate.id);
        d["plate_id"] = static_cast<int64_t>(plate.get_plate_id());
        d["pos_x"] = static_cast<double>(plate.position.x) / 65536.0;
        d["pos_y"] = static_cast<double>(plate.position.y) / 65536.0;
        d["vel_x"] = static_cast<double>(plate.velocity.x) / 65536.0;
        d["vel_y"] = static_cast<double>(plate.velocity.y) / 65536.0;
        d["plate_type"] = static_cast<int64_t>(plate.plate_type);
        d["base_elevation"] = static_cast<double>(plate.base_elevation) / 65536.0;
        d["crust_thickness"] = static_cast<double>(plate.crust_thickness) / 65536.0;
        d["crust_rigidity"] = static_cast<double>(plate.crust_rigidity) / 65536.0;
        arr.push_back(d);
    }
    return arr;
}

godot::PackedFloat32Array SimBridge::get_wave_cage_data(double sea_level) const {
    godot::PackedFloat32Array cage;
    int32_t w = _world.get_map_width();
    int32_t h = _world.get_map_height();
    if (w <= 0 || h <= 0) return cage;

    const auto& elevation = _world.get_elevation();
    if (elevation.size() < static_cast<size_t>(w * h)) return cage;

    size_t total_floats = static_cast<size_t>(w * h * 4);
    cage.resize(static_cast<int64_t>(total_floats));
    float* ptr = cage.ptrw();

    int64_t sea_level_fixed = static_cast<int64_t>(sea_level * 65536.0);
    int64_t cell_size_fixed = _world.get_cell_size_fixed();
    if (cell_size_fixed <= 0) cell_size_fixed = 2 * ONE;

    std::vector<int64_t> boundary_mask;
    std::vector<Vec2Fixed> plume_vel;
    _world.get_parametric_rivers().compute_estuary_fields(
        elevation, w, h, cell_size_fixed, sea_level_fixed, boundary_mask, plume_vel
    );

    for (int32_t y = 0; y < h; ++y) {
        for (int32_t x = 0; x < w; ++x) {
            size_t idx = static_cast<size_t>(y * w + x);
            float el = static_cast<float>(elevation[idx]) / 65536.0f;
            float b_mask = (idx < boundary_mask.size()) ? (static_cast<float>(boundary_mask[idx]) / 65536.0f) : 0.0f;
            float vx = (idx < plume_vel.size()) ? (static_cast<float>(plume_vel[idx].x) / 65536.0f) : 0.0f;
            float vy = (idx < plume_vel.size()) ? (static_cast<float>(plume_vel[idx].y) / 65536.0f) : 0.0f;

            // If elevation is at or above sea level, always mark as solid land boundary
            if (el >= static_cast<float>(sea_level)) {
                b_mask = 1.0f;
            }

            size_t out_idx = idx * 4;
            ptr[out_idx + 0] = el;       // R: Physical elevation in meters (sea level = 0.0m)
            ptr[out_idx + 1] = b_mask;   // G: Boundary / Estuary Damping Mask (1.0 = solid boundary, 0.0 = ocean)
            ptr[out_idx + 2] = vx;       // B: River outflow plume velocity X (m/s)
            ptr[out_idx + 3] = vy;       // A: River outflow plume velocity Y (m/s)
        }
    }

    return cage;
}

godot::TypedArray<godot::Dictionary> SimBridge::get_estuary_mouths() const {
    godot::TypedArray<godot::Dictionary> arr;
    auto mouths = _world.get_parametric_rivers().get_estuary_mouths(0);
    for (const auto& m : mouths) {
        godot::Dictionary d;
        d["reach_id"] = (int64_t)m.reach_id;
        d["position"] = godot::Vector2((double)m.position.x / 65536.0, (double)m.position.y / 65536.0);
        d["direction"] = godot::Vector2((double)m.outflow_direction.x / 65536.0, (double)m.outflow_direction.y / 65536.0);
        d["width"] = (double)m.width / 65536.0;
        d["velocity"] = (double)m.discharge_velocity / 65536.0;
        arr.push_back(d);
    }
    return arr;
}

godot::TypedArray<godot::Dictionary> SimBridge::get_parametric_river_reaches() const {
    godot::TypedArray<godot::Dictionary> arr;
    const auto& net = _world.get_parametric_rivers();
    for (const auto& r : net.reaches) {
        godot::Dictionary d;
        d["id"] = (int64_t)r.id;
        d["tier"] = (int64_t)r.tier;
        d["total_length"] = (double)r.total_length / 65536.0;
        d["flow_rate"] = (double)r.flow_rate / 65536.0;
        d["max_capacity"] = (double)r.max_capacity / 65536.0;
        d["water_level"] = (double)r.water_level / 65536.0;
        d["is_dry"] = r.is_dry;

        godot::PackedVector2Array wps;
        for (const auto& pt : r.waypoints) {
            wps.push_back(godot::Vector2((double)pt.x / 65536.0, (double)pt.y / 65536.0));
        }
        d["waypoints"] = wps;

        godot::PackedFloat32Array widths;
        for (int64_t w_val : r.widths) {
            widths.push_back((float)w_val / 65536.0f);
        }
        d["widths"] = widths;

        godot::PackedFloat32Array arc_lengths;
        for (int64_t a_val : r.arc_lengths) {
            arc_lengths.push_back((float)a_val / 65536.0f);
        }
        d["arc_lengths"] = arc_lengths;

        godot::PackedFloat32Array bed_elevs;
        for (int64_t b_val : r.bed_elevations) {
            bed_elevs.push_back((float)b_val / 65536.0f);
        }
        d["bed_elevations"] = bed_elevs;

        godot::PackedFloat32Array water_elevs;
        for (int64_t w_val : r.water_elevations) {
            water_elevs.push_back((float)w_val / 65536.0f);
        }
        d["water_elevations"] = water_elevs;

        arr.push_back(d);
    }
    return arr;
}

godot::Vector2 SimBridge::get_river_flow_vector_at(double x, double y) const {
    int64_t dist = 0, width = 0, depth = 0;
    Vec2Fixed flow_vec;
    uint32_t reach_id = 0;
    Vec2Fixed p((int64_t)(x * 65536.0), (int64_t)(y * 65536.0));
    if (_world.get_parametric_rivers().sample_nearest_river(p, dist, width, flow_vec, depth, reach_id)) {
        if (dist <= width / 2) {
            return godot::Vector2((double)flow_vec.x / 65536.0, (double)flow_vec.y / 65536.0);
        }
    }
    return godot::Vector2(0, 0);
}

void SimBridge::set_apply_coastal_erosion(bool enable) {
    _world.set_apply_coastal_erosion(enable);
}

bool SimBridge::get_apply_coastal_erosion() const {
    return _world.get_apply_coastal_erosion();
}

void SimBridge::set_coastal_erosion_iterations(int64_t iterations) {
    _world.set_coastal_erosion_iterations((int32_t)iterations);
}

int64_t SimBridge::get_coastal_erosion_iterations() const {
    return _world.get_coastal_erosion_iterations();
}

void SimBridge::set_coastal_erosion_strength(double strength) {
    _world.set_coastal_erosion_strength((int64_t)(strength * 65536.0));
}

double SimBridge::get_coastal_erosion_strength() const {
    return (double)_world.get_coastal_erosion_strength() / 65536.0;
}

void SimBridge::set_apply_droplet_erosion(bool enable) {
    _world.set_apply_droplet_erosion(enable);
}

bool SimBridge::get_apply_droplet_erosion() const {
    return _world.get_apply_droplet_erosion();
}

void SimBridge::set_droplet_count(int64_t count) {
    _world.get_droplet_config_mut().droplet_count = (int32_t)count;
}

int64_t SimBridge::get_droplet_count() const {
    return (int64_t)_world.get_droplet_config().droplet_count;
}

void SimBridge::set_droplet_erosion_rate(double rate) {
    _world.get_droplet_config_mut().erosion_rate = (int64_t)(rate * 65536.0);
}

double SimBridge::get_droplet_erosion_rate() const {
    return (double)_world.get_droplet_config().erosion_rate / 65536.0;
}

void SimBridge::set_droplet_deposition_rate(double rate) {
    _world.get_droplet_config_mut().deposition_rate = (int64_t)(rate * 65536.0);
}

double SimBridge::get_droplet_deposition_rate() const {
    return (double)_world.get_droplet_config().deposition_rate / 65536.0;
}

void SimBridge::set_river_min_area(int64_t area) {
    _world.set_river_min_area((int32_t)area);
}

int64_t SimBridge::get_river_min_area() const {
    return (int64_t)_world.get_river_min_area();
}

void SimBridge::set_river_width_multiplier(double mult) {
    _world.set_river_width_multiplier((int64_t)(mult * 65536.0));
}

double SimBridge::get_river_width_multiplier() const {
    return (double)_world.get_river_width_multiplier() / 65536.0;
}

void SimBridge::set_river_carve_depth(double depth) {
    _world.set_river_carve_depth((int64_t)(depth * 65536.0));
}

double SimBridge::get_river_carve_depth() const {
    return (double)_world.get_river_carve_depth() / 65536.0;
}

godot::Dictionary SimBridge::get_nearest_river_sample(double x, double y) const {
    godot::Dictionary d;
    int64_t dist = 0, width = 0, depth = 0;
    Vec2Fixed flow_vec;
    uint32_t reach_id = 0;
    Vec2Fixed p((int64_t)(x * 65536.0), (int64_t)(y * 65536.0));
    bool found = _world.get_parametric_rivers().sample_nearest_river(p, dist, width, flow_vec, depth, reach_id);
    d["found"] = found;
    if (found) {
        d["reach_id"] = (int64_t)reach_id;
        d["dist_to_center"] = (double)dist / 65536.0;
        d["width"] = (double)width / 65536.0;
        d["depth"] = (double)depth / 65536.0;
        d["flow_vector"] = godot::Vector2((double)flow_vec.x / 65536.0, (double)flow_vec.y / 65536.0);
        d["in_channel"] = (dist <= width / 2);

        int64_t tier = 1;
        double flow_rate = 0.0;
        for (const auto& r : _world.get_parametric_rivers().reaches) {
            if (r.id == reach_id) {
                tier = (int64_t)r.tier;
                flow_rate = (double)r.flow_rate / 65536.0;
                break;
            }
        }
        d["tier"] = tier;
        d["flow_rate"] = flow_rate;
    }
    return d;
}

godot::PackedFloat32Array SimBridge::get_water_depth() const {
    godot::PackedFloat32Array arr;
    const auto& wd = _world.get_water_depth();
    arr.resize(wd.size());
    float* ptr = arr.ptrw();
    for (size_t i = 0; i < wd.size(); ++i) {
        ptr[i] = static_cast<float>(wd[i]) / 65536.0f;
    }
    return arr;
}

namespace {
inline godot::Color voxel_top_color(uint8_t btype) {
    switch (static_cast<VoxelBlock>(btype)) {
        case VoxelBlock::SEABED:   return godot::Color(0.18f, 0.27f, 0.34f, 1.0f);
        case VoxelBlock::SAND:     return godot::Color(0.78f, 0.72f, 0.52f, 1.0f);
        case VoxelBlock::GRASS:    return godot::Color(0.34f, 0.55f, 0.24f, 1.0f);
        case VoxelBlock::FOREST:   return godot::Color(0.21f, 0.43f, 0.19f, 1.0f);
        case VoxelBlock::DIRT:     return godot::Color(0.44f, 0.31f, 0.21f, 1.0f);
        case VoxelBlock::ROCK:     return godot::Color(0.47f, 0.47f, 0.50f, 1.0f);
        case VoxelBlock::SNOW:     return godot::Color(0.92f, 0.95f, 0.98f, 1.0f);
        case VoxelBlock::RIVERBED: return godot::Color(0.32f, 0.36f, 0.32f, 1.0f);
        case VoxelBlock::ORE:      return godot::Color(0.76f, 0.60f, 0.24f, 1.0f);
        case VoxelBlock::BEDROCK:  return godot::Color(0.16f, 0.16f, 0.18f, 1.0f);
        case VoxelBlock::WOOD:     return godot::Color(0.54f, 0.36f, 0.20f, 1.0f);
        default:                   return godot::Color(0.50f, 0.50f, 0.50f, 1.0f);
    }
}

inline void emit_voxel_quad(
    std::vector<godot::Vector3>& verts,
    std::vector<godot::Vector3>& norms,
    std::vector<godot::Vector2>& uvs,
    std::vector<godot::Color>& colors,
    std::vector<int32_t>& indices,
    const godot::Vector3& p0, const godot::Vector3& p1,
    const godot::Vector3& p2, const godot::Vector3& p3,
    const godot::Vector3& n,
    const godot::Vector2& uv_scale,
    const godot::Color& col) {
    const int32_t base = static_cast<int32_t>(verts.size());
    verts.push_back(p0);
    verts.push_back(p1);
    verts.push_back(p2);
    verts.push_back(p3);
    norms.push_back(n);
    norms.push_back(n);
    norms.push_back(n);
    norms.push_back(n);
    uvs.push_back(godot::Vector2(0.0f, 0.0f));
    uvs.push_back(godot::Vector2(uv_scale.x, 0.0f));
    uvs.push_back(godot::Vector2(0.0f, uv_scale.y));
    uvs.push_back(uv_scale);
    colors.push_back(col);
    colors.push_back(col);
    colors.push_back(col);
    colors.push_back(col);
    indices.push_back(base + 0);
    indices.push_back(base + 1);
    indices.push_back(base + 2);
    indices.push_back(base + 1);
    indices.push_back(base + 3);
    indices.push_back(base + 2);
}
inline void emit_voxel_tri(
    std::vector<godot::Vector3>& verts,
    std::vector<godot::Vector3>& norms,
    std::vector<godot::Vector2>& uvs,
    std::vector<godot::Color>& colors,
    std::vector<int32_t>& indices,
    const godot::Vector3& p0, const godot::Vector3& p1, const godot::Vector3& p2,
    const godot::Vector3& n,
    const godot::Color& col) {
    const int32_t base = static_cast<int32_t>(verts.size());
    verts.push_back(p0);
    verts.push_back(p1);
    verts.push_back(p2);
    norms.push_back(n);
    norms.push_back(n);
    norms.push_back(n);
    uvs.push_back(godot::Vector2(0.0f, 0.0f));
    uvs.push_back(godot::Vector2(1.0f, 0.0f));
    uvs.push_back(godot::Vector2(0.0f, 1.0f));
    colors.push_back(col);
    colors.push_back(col);
    colors.push_back(col);
    indices.push_back(base + 0);
    indices.push_back(base + 1);
    indices.push_back(base + 2);
}
} // namespace

godot::Ref<godot::ArrayMesh> SimBridge::build_voxel_terrain_array_mesh(
    double cell_size, double elevation_scale, double voxel_height, int32_t chunk_size) const {
    godot::Ref<godot::ArrayMesh> mesh;
    const int32_t w = _world.get_map_width();
    const int32_t h = _world.get_map_height();
    const auto& elev = _world.get_elevation();
    const auto& biome = _world.get_biome();
    const auto& rivers = _world.get_rivers();
    const auto& water_depth = _world.get_water_depth();

    const size_t total = static_cast<size_t>(w) * static_cast<size_t>(h);
    if (w <= 1 || h <= 1 || elev.size() != total || cell_size <= 0.0 || voxel_height <= 0.0) {
        return mesh;
    }

    mesh.instantiate();
    const int32_t csize = std::max<int32_t>(8, chunk_size);
    const int32_t chunks_x = (w + csize - 1) / csize;
    const int32_t chunks_y = (h + csize - 1) / csize;
    const float cs_f = static_cast<float>(cell_size);
    const float es_f = static_cast<float>(elevation_scale);
    const float vh_f = static_cast<float>(voxel_height);
    const float half_vh = vh_f * 0.5f;
    const float inv_fixed = 1.0f / 65536.0f;
    const bool has_biome = (biome.size() == total);
    const bool has_rivers = (rivers.size() == total);
    const bool has_wd = (water_depth.size() == total);

    // Quantize elevation in half-voxel steps so odd values form half-slabs
    std::vector<int32_t> hy_grid(total, 0);
    std::vector<uint8_t> btype_grid(total, static_cast<uint8_t>(VoxelBlock::GRASS));

    for (size_t i = 0; i < total; ++i) {
        const float el = static_cast<float>(elev[i]) * inv_fixed;
        const float el_world = el * es_f;
        const int32_t hy = static_cast<int32_t>(std::round(el_world / half_vh));
        hy_grid[i] = hy;

        uint8_t bt = static_cast<uint8_t>(VoxelBlock::GRASS);
        if (el <= 0.0f) {
            bt = (hy >= -2) ? static_cast<uint8_t>(VoxelBlock::SAND) : static_cast<uint8_t>(VoxelBlock::SEABED);
        } else if ((has_rivers && rivers[i] > 0) || (has_wd && water_depth[i] > (65536 / 4))) {
            bt = static_cast<uint8_t>(VoxelBlock::RIVERBED);
        } else if (el >= 60.0f) {
            bt = static_cast<uint8_t>(VoxelBlock::SNOW);
        } else if (el >= 35.0f) {
            bt = static_cast<uint8_t>(VoxelBlock::ROCK);
        } else if (hy <= 2) {
            bt = static_cast<uint8_t>(VoxelBlock::SAND);
        } else if (has_biome && biome[i] == 4) {
            bt = static_cast<uint8_t>(VoxelBlock::FOREST);
        } else {
            bt = static_cast<uint8_t>(VoxelBlock::GRASS);
        }
        btype_grid[i] = bt;
    }

    // Detect cardinal ramps (1 or 2 half-steps up toward a unique higher neighbor)
    // ramp_dir: 0=flat/slab, 1=-X high, 2=+X high, 3=-Z high, 4=+Z high
    std::vector<uint8_t> ramp_dir(total, 0);
    std::vector<uint8_t> ramp_delta(total, 0);
    for (int32_t gy = 0; gy < h; ++gy) {
        for (int32_t gx = 0; gx < w; ++gx) {
            const size_t i = static_cast<size_t>(gy) * w + gx;
            const uint8_t bt = btype_grid[i];
            if (bt == static_cast<uint8_t>(VoxelBlock::SEABED) ||
                bt == static_cast<uint8_t>(VoxelBlock::RIVERBED)) continue;

            const int32_t h0 = hy_grid[i];
            const int32_t d_nx = (gx > 0) ? (hy_grid[i - 1] - h0) : 0;
            const int32_t d_px = (gx + 1 < w) ? (hy_grid[i + 1] - h0) : 0;
            const int32_t d_nz = (gy > 0) ? (hy_grid[i - w] - h0) : 0;
            const int32_t d_pz = (gy + 1 < h) ? (hy_grid[i + w] - h0) : 0;

            const int32_t max_d = std::max(std::max(d_nx, d_px), std::max(d_nz, d_pz));
            if (max_d != 1 && max_d != 2) continue;

            uint8_t dir = 0;
            int32_t count = 0;
            if (d_nx == max_d && d_px <= 0) { dir = 1; count++; }
            if (d_px == max_d && d_nx <= 0) { dir = 2; count++; }
            if (d_nz == max_d && d_pz <= 0) { dir = 3; count++; }
            if (d_pz == max_d && d_nz <= 0) { dir = 4; count++; }
            if (count == 1) {
                ramp_dir[i] = dir;
                ramp_delta[i] = static_cast<uint8_t>(max_d);
            }
        }
    }

    auto get_corners = [&](size_t idx, int32_t& c00, int32_t& c10, int32_t& c01, int32_t& c11) {
        const int32_t base_h = hy_grid[idx];
        const int32_t d = static_cast<int32_t>(ramp_delta[idx]);
        c00 = base_h; c10 = base_h; c01 = base_h; c11 = base_h;
        switch (ramp_dir[idx]) {
            case 1: c00 += d; c01 += d; break; // -X high
            case 2: c10 += d; c11 += d; break; // +X high
            case 3: c00 += d; c10 += d; break; // -Z high
            case 4: c01 += d; c11 += d; break; // +Z high
            default: break;
        }
    };

    const godot::Color dirt_col(0.44f, 0.31f, 0.21f, 1.0f);
    const godot::Color rock_col(0.39f, 0.39f, 0.42f, 1.0f);

    std::vector<uint8_t> visited;
    std::vector<godot::Vector3> verts;
    std::vector<godot::Vector3> norms;
    std::vector<godot::Vector2> uvs;
    std::vector<godot::Color> colors;
    std::vector<int32_t> indices;

    for (int32_t cy = 0; cy < chunks_y; ++cy) {
        const int32_t y_start = cy * csize;
        const int32_t y_end = std::min(h, y_start + csize);
        const int32_t ch = y_end - y_start;
        if (ch <= 0) continue;

        for (int32_t cx = 0; cx < chunks_x; ++cx) {
            const int32_t x_start = cx * csize;
            const int32_t x_end = std::min(w, x_start + csize);
            const int32_t cw = x_end - x_start;
            if (cw <= 0) continue;

            verts.clear();
            norms.clear();
            uvs.clear();
            colors.clear();
            indices.clear();

            // Check if this chunk has 3D non-surface voxel overrides (caves, overhangs, placed blocks)
            bool chunk_has_3d = false;
            int32_t ov_min_z = 32767;
            int32_t ov_max_z = -32768;
            if (_world.has_voxel_overrides()) {
                for (const auto& kv : _world.get_voxel_overrides()) {
                    int32_t ox = 0, oy = 0, oz = 0;
                    unpack_voxel_key(kv.first, ox, oy, oz);
                    if (ox >= x_start && ox < x_end && oy >= y_start && oy < y_end) {
                        chunk_has_3d = true;
                        if (oz < ov_min_z) ov_min_z = oz;
                        if (oz > ov_max_z) ov_max_z = oz;
                    }
                }
            }

            if (chunk_has_3d) {
                const uint8_t air = static_cast<uint8_t>(VoxelBlock::AIR);
                const int32_t z_lo = std::max<int32_t>(SimWorld::VOXEL_MIN_Z, ov_min_z - 1);
                for (int32_t ly = 0; ly < ch; ++ly) {
                    const int32_t gy = y_start + ly;
                    const float z0 = static_cast<float>(gy) * cs_f;
                    const float z1 = static_cast<float>(gy + 1) * cs_f;
                    for (int32_t lx = 0; lx < cw; ++lx) {
                        const int32_t gx = x_start + lx;
                        const float x0 = static_cast<float>(gx) * cs_f;
                        const float x1 = static_cast<float>(gx + 1) * cs_f;
                        const size_t gidx = static_cast<size_t>(gy) * w + gx;
                        const int32_t hg = hy_grid[gidx];
                        const int32_t z_hi = std::max(hg, ov_max_z);
                        const int32_t z_start = std::min(z_lo, hg - 1);

                        for (int32_t gz = z_start; gz <= z_hi; ++gz) {
                            const uint8_t bt = _world.get_voxel(gx, gy, gz);
                            if (bt == air) continue;
                            const float yb = static_cast<float>(gz) * half_vh;
                            const float yt = static_cast<float>(gz + 1) * half_vh;
                            const godot::Color base_c = voxel_top_color(bt);

                            if (_world.get_voxel(gx, gy, gz + 1) == air) {
                                emit_voxel_quad(verts, norms, uvs, colors, indices,
                                    godot::Vector3(x0, yt, z0), godot::Vector3(x1, yt, z0),
                                    godot::Vector3(x0, yt, z1), godot::Vector3(x1, yt, z1),
                                    godot::Vector3(0.0f, 1.0f, 0.0f), godot::Vector2(1.0f, 1.0f), base_c);
                            }
                            if (gz > SimWorld::VOXEL_MIN_Z && _world.get_voxel(gx, gy, gz - 1) == air) {
                                const godot::Color bot_c(base_c.r * 0.65f, base_c.g * 0.65f, base_c.b * 0.65f, 1.0f);
                                emit_voxel_quad(verts, norms, uvs, colors, indices,
                                    godot::Vector3(x0, yb, z1), godot::Vector3(x1, yb, z1),
                                    godot::Vector3(x0, yb, z0), godot::Vector3(x1, yb, z0),
                                    godot::Vector3(0.0f, -1.0f, 0.0f), godot::Vector2(1.0f, 1.0f), bot_c);
                            }
                            auto emit_3d_side = [&](int32_t nx, int32_t ny, const godot::Vector3& bl, const godot::Vector3& br, const godot::Vector3& norm, float shade) {
                                if (nx < 0 || nx >= w || ny < 0 || ny >= h) return;
                                if (_world.get_voxel(nx, ny, gz) != air) return;
                                const godot::Color sc(base_c.r * shade, base_c.g * shade, base_c.b * shade, 1.0f);
                                emit_voxel_quad(verts, norms, uvs, colors, indices,
                                    godot::Vector3(bl.x, yt, bl.z), godot::Vector3(br.x, yt, br.z),
                                    godot::Vector3(bl.x, yb, bl.z), godot::Vector3(br.x, yb, br.z),
                                    norm, godot::Vector2(1.0f, 0.5f), sc);
                            };
                            emit_3d_side(gx - 1, gy, godot::Vector3(x0, 0.0f, z0), godot::Vector3(x0, 0.0f, z1), godot::Vector3(-1.0f, 0.0f, 0.0f), 0.90f);
                            emit_3d_side(gx + 1, gy, godot::Vector3(x1, 0.0f, z1), godot::Vector3(x1, 0.0f, z0), godot::Vector3(1.0f, 0.0f, 0.0f), 0.90f);
                            emit_3d_side(gx, gy - 1, godot::Vector3(x1, 0.0f, z0), godot::Vector3(x0, 0.0f, z0), godot::Vector3(0.0f, 0.0f, -1.0f), 0.84f);
                            emit_3d_side(gx, gy + 1, godot::Vector3(x0, 0.0f, z1), godot::Vector3(x1, 0.0f, z1), godot::Vector3(0.0f, 0.0f, 1.0f), 0.84f);
                        }
                    }
                }
            } else {
                visited.assign(static_cast<size_t>(cw) * static_cast<size_t>(ch), 0);

            // 1. Top (+Y) faces: greedy-mesh flat/slab tiles, emit tilted quads for ramps
            for (int32_t ly = 0; ly < ch; ++ly) {
                for (int32_t lx = 0; lx < cw; ++lx) {
                    const size_t lidx = static_cast<size_t>(ly) * cw + lx;
                    if (visited[lidx]) continue;

                    const int32_t gx = x_start + lx;
                    const int32_t gy = y_start + ly;
                    const size_t gidx = static_cast<size_t>(gy) * w + gx;
                    const uint8_t rdir = ramp_dir[gidx];
                    const uint8_t bt = btype_grid[gidx];

                    if (rdir != 0) {
                        visited[lidx] = 1;
                        int32_t c00, c10, c01, c11;
                        get_corners(gidx, c00, c10, c01, c11);
                        const float x0 = static_cast<float>(gx) * cs_f;
                        const float x1 = static_cast<float>(gx + 1) * cs_f;
                        const float z0 = static_cast<float>(gy) * cs_f;
                        const float z1 = static_cast<float>(gy + 1) * cs_f;
                        const godot::Vector3 p00(x0, static_cast<float>(c00) * half_vh, z0);
                        const godot::Vector3 p10(x1, static_cast<float>(c10) * half_vh, z0);
                        const godot::Vector3 p01(x0, static_cast<float>(c01) * half_vh, z1);
                        const godot::Vector3 p11(x1, static_cast<float>(c11) * half_vh, z1);
                        godot::Vector3 n = (p01 - p00).cross(p10 - p00);
                        n.normalize();
                        emit_voxel_quad(
                            verts, norms, uvs, colors, indices,
                            p00, p10, p01, p11, n,
                            godot::Vector2(1.0f, 1.0f),
                            voxel_top_color(bt));
                        continue;
                    }

                    const int32_t hy = hy_grid[gidx];
                    int32_t run_w = 1;
                    while (lx + run_w < cw) {
                        const size_t nlidx = static_cast<size_t>(ly) * cw + (lx + run_w);
                        if (visited[nlidx]) break;
                        const size_t ngidx = static_cast<size_t>(gy) * w + (gx + run_w);
                        if (ramp_dir[ngidx] != 0 || hy_grid[ngidx] != hy || btype_grid[ngidx] != bt) break;
                        run_w++;
                    }

                    int32_t run_h = 1;
                    while (ly + run_h < ch) {
                        bool row_ok = true;
                        const int32_t ngy = gy + run_h;
                        for (int32_t dx = 0; dx < run_w; ++dx) {
                            const size_t nlidx = static_cast<size_t>(ly + run_h) * cw + (lx + dx);
                            if (visited[nlidx]) { row_ok = false; break; }
                            const size_t ngidx = static_cast<size_t>(ngy) * w + (gx + dx);
                            if (ramp_dir[ngidx] != 0 || hy_grid[ngidx] != hy || btype_grid[ngidx] != bt) { row_ok = false; break; }
                        }
                        if (!row_ok) break;
                        run_h++;
                    }

                    for (int32_t dy = 0; dy < run_h; ++dy) {
                        for (int32_t dx = 0; dx < run_w; ++dx) {
                            visited[static_cast<size_t>(ly + dy) * cw + (lx + dx)] = 1;
                        }
                    }

                    const float x0 = static_cast<float>(gx) * cs_f;
                    const float x1 = static_cast<float>(gx + run_w) * cs_f;
                    const float z0 = static_cast<float>(gy) * cs_f;
                    const float z1 = static_cast<float>(gy + run_h) * cs_f;
                    const float y_top = static_cast<float>(hy) * half_vh;

                    emit_voxel_quad(
                        verts, norms, uvs, colors, indices,
                        godot::Vector3(x0, y_top, z0),
                        godot::Vector3(x1, y_top, z0),
                        godot::Vector3(x0, y_top, z1),
                        godot::Vector3(x1, y_top, z1),
                        godot::Vector3(0.0f, 1.0f, 0.0f),
                        godot::Vector2(static_cast<float>(run_w), static_cast<float>(run_h)),
                        voxel_top_color(bt));
                }
            }

            // 2. Exposed side faces (handles blocks, half-slabs, and ramp profiles)
            auto emit_edge = [&](
                int32_t a0, int32_t a1, int32_t b0, int32_t b1, uint8_t bt,
                const godot::Vector3& bl, const godot::Vector3& br,
                const godot::Vector3& normal, float shade) {
                if (a0 <= b0 && a1 <= b1) return;

                const bool has_soil_lip = (bt == static_cast<uint8_t>(VoxelBlock::GRASS) ||
                                           bt == static_cast<uint8_t>(VoxelBlock::FOREST) ||
                                           bt == static_cast<uint8_t>(VoxelBlock::SAND) ||
                                           bt == static_cast<uint8_t>(VoxelBlock::SNOW));
                const godot::Color lip_base = (bt == static_cast<uint8_t>(VoxelBlock::SAND))
                    ? voxel_top_color(static_cast<uint8_t>(VoxelBlock::SAND))
                    : dirt_col;
                const godot::Color lip_col(lip_base.r * shade, lip_base.g * shade, lip_base.b * shade, 1.0f);
                const godot::Color r_col(rock_col.r * shade, rock_col.g * shade, rock_col.b * shade, 1.0f);

                if (a0 >= b0 && a1 >= b1) {
                    const float ya0 = static_cast<float>(a0) * half_vh;
                    const float ya1 = static_cast<float>(a1) * half_vh;
                    const float yb0 = static_cast<float>(b0) * half_vh;
                    const float yb1 = static_cast<float>(b1) * half_vh;
                    if (a0 > b0 && a1 > b1) {
                        const int32_t min_drop = std::min(a0 - b0, a1 - b1);
                        if (has_soil_lip && min_drop > 2) {
                            const float ym0 = static_cast<float>(a0 - 2) * half_vh;
                            const float ym1 = static_cast<float>(a1 - 2) * half_vh;
                            emit_voxel_quad(verts, norms, uvs, colors, indices,
                                godot::Vector3(bl.x, ya0, bl.z), godot::Vector3(br.x, ya1, br.z),
                                godot::Vector3(bl.x, ym0, bl.z), godot::Vector3(br.x, ym1, br.z),
                                normal, godot::Vector2(1.0f, 1.0f), lip_col);
                            emit_voxel_quad(verts, norms, uvs, colors, indices,
                                godot::Vector3(bl.x, ym0, bl.z), godot::Vector3(br.x, ym1, br.z),
                                godot::Vector3(bl.x, yb0, bl.z), godot::Vector3(br.x, yb1, br.z),
                                normal, godot::Vector2(1.0f, static_cast<float>(min_drop - 2) * 0.5f), r_col);
                        } else {
                            emit_voxel_quad(verts, norms, uvs, colors, indices,
                                godot::Vector3(bl.x, ya0, bl.z), godot::Vector3(br.x, ya1, br.z),
                                godot::Vector3(bl.x, yb0, bl.z), godot::Vector3(br.x, yb1, br.z),
                                normal, godot::Vector2(1.0f, static_cast<float>(min_drop) * 0.5f),
                                has_soil_lip ? lip_col : r_col);
                        }
                    } else if (a0 > b0) {
                        emit_voxel_tri(verts, norms, uvs, colors, indices,
                            godot::Vector3(bl.x, ya0, bl.z),
                            godot::Vector3(br.x, ya1, br.z),
                            godot::Vector3(bl.x, yb0, bl.z),
                            normal, has_soil_lip ? lip_col : r_col);
                    } else {
                        emit_voxel_tri(verts, norms, uvs, colors, indices,
                            godot::Vector3(bl.x, ya0, bl.z),
                            godot::Vector3(br.x, ya1, br.z),
                            godot::Vector3(br.x, yb1, br.z),
                            normal, has_soil_lip ? lip_col : r_col);
                    }
                } else {
                    // Crossing ramp edges
                    const float d0 = static_cast<float>(a0 - b0);
                    const float d1 = static_cast<float>(b1 - a1);
                    const float t = d0 / (d0 + d1);
                    const godot::Vector3 pm = bl.lerp(br, t);
                    const float ym = (static_cast<float>(a0) + t * static_cast<float>(a1 - a0)) * half_vh;
                    const godot::Color col = has_soil_lip ? lip_col : r_col;
                    if (a0 > b0) {
                        emit_voxel_tri(verts, norms, uvs, colors, indices,
                            godot::Vector3(bl.x, static_cast<float>(a0) * half_vh, bl.z),
                            godot::Vector3(pm.x, ym, pm.z),
                            godot::Vector3(bl.x, static_cast<float>(b0) * half_vh, bl.z),
                            normal, col);
                    }
                    if (a1 > b1) {
                        emit_voxel_tri(verts, norms, uvs, colors, indices,
                            godot::Vector3(pm.x, ym, pm.z),
                            godot::Vector3(br.x, static_cast<float>(a1) * half_vh, br.z),
                            godot::Vector3(br.x, static_cast<float>(b1) * half_vh, br.z),
                            normal, col);
                    }
                }
            };

            for (int32_t ly = 0; ly < ch; ++ly) {
                const int32_t gy = y_start + ly;
                const float z0 = static_cast<float>(gy) * cs_f;
                const float z1 = static_cast<float>(gy + 1) * cs_f;
                for (int32_t lx = 0; lx < cw; ++lx) {
                    const int32_t gx = x_start + lx;
                    const float x0 = static_cast<float>(gx) * cs_f;
                    const float x1 = static_cast<float>(gx + 1) * cs_f;
                    const size_t gidx = static_cast<size_t>(gy) * w + gx;
                    const uint8_t bt = btype_grid[gidx];

                    int32_t c00, c10, c01, c11;
                    get_corners(gidx, c00, c10, c01, c11);

                    if (gx > 0) {
                        int32_t n00, n10, n01, n11;
                        get_corners(gidx - 1, n00, n10, n01, n11);
                        emit_edge(c00, c01, n10, n11, bt,
                            godot::Vector3(x0, 0.0f, z0), godot::Vector3(x0, 0.0f, z1),
                            godot::Vector3(-1.0f, 0.0f, 0.0f), 0.90f);
                    }
                    if (gx + 1 < w) {
                        int32_t n00, n10, n01, n11;
                        get_corners(gidx + 1, n00, n10, n01, n11);
                        emit_edge(c11, c10, n01, n00, bt,
                            godot::Vector3(x1, 0.0f, z1), godot::Vector3(x1, 0.0f, z0),
                            godot::Vector3(1.0f, 0.0f, 0.0f), 0.90f);
                    }
                    if (gy > 0) {
                        int32_t n00, n10, n01, n11;
                        get_corners(gidx - w, n00, n10, n01, n11);
                        emit_edge(c10, c00, n11, n01, bt,
                            godot::Vector3(x1, 0.0f, z0), godot::Vector3(x0, 0.0f, z0),
                            godot::Vector3(0.0f, 0.0f, -1.0f), 0.84f);
                    }
                    if (gy + 1 < h) {
                        int32_t n00, n10, n01, n11;
                        get_corners(gidx + w, n00, n10, n01, n11);
                        emit_edge(c01, c11, n00, n10, bt,
                            godot::Vector3(x0, 0.0f, z1), godot::Vector3(x1, 0.0f, z1),
                            godot::Vector3(0.0f, 0.0f, 1.0f), 0.84f);
                    }
                }
            }
            } // end fast 2D chunk path

            if (verts.empty()) continue;

            godot::PackedVector3Array p_verts;
            godot::PackedVector3Array p_norms;
            godot::PackedVector2Array p_uvs;
            godot::PackedColorArray p_cols;
            godot::PackedInt32Array p_idx;
            p_verts.resize(static_cast<int64_t>(verts.size()));
            p_norms.resize(static_cast<int64_t>(norms.size()));
            p_uvs.resize(static_cast<int64_t>(uvs.size()));
            p_cols.resize(static_cast<int64_t>(colors.size()));
            p_idx.resize(static_cast<int64_t>(indices.size()));

            std::memcpy(p_verts.ptrw(), verts.data(), verts.size() * sizeof(godot::Vector3));
            std::memcpy(p_norms.ptrw(), norms.data(), norms.size() * sizeof(godot::Vector3));
            std::memcpy(p_uvs.ptrw(), uvs.data(), uvs.size() * sizeof(godot::Vector2));
            std::memcpy(p_cols.ptrw(), colors.data(), colors.size() * sizeof(godot::Color));
            std::memcpy(p_idx.ptrw(), indices.data(), indices.size() * sizeof(int32_t));

            godot::Array arrays;
            arrays.resize(godot::Mesh::ARRAY_MAX);
            arrays[godot::Mesh::ARRAY_VERTEX] = p_verts;
            arrays[godot::Mesh::ARRAY_NORMAL] = p_norms;
            arrays[godot::Mesh::ARRAY_TEX_UV] = p_uvs;
            arrays[godot::Mesh::ARRAY_COLOR] = p_cols;
            arrays[godot::Mesh::ARRAY_INDEX] = p_idx;
            mesh->add_surface_from_arrays(godot::Mesh::PRIMITIVE_TRIANGLES, arrays);
        }
    }
    return mesh;
}

namespace {
inline godot::Color voxel_water_color(uint8_t kind, uint8_t lvl) {
    const float lvl_norm = static_cast<float>(lvl) * (1.0f / 8.0f);
    switch (kind) {
        case 1:  return godot::Color(0.14f, 0.65f, 0.78f, lvl_norm);
        case 2:  return godot::Color(0.06f, 0.42f, 0.68f, lvl_norm);
        case 3:  return godot::Color(0.02f, 0.22f, 0.46f, lvl_norm);
        case 4:  return godot::Color(0.14f, 0.56f, 0.86f, lvl_norm);
        case 5:  return godot::Color(0.20f, 0.64f, 0.90f, lvl_norm);
        default: return godot::Color(0.14f, 0.56f, 0.86f, lvl_norm);
    }
}

inline void emit_water_quad_vc(
    std::vector<godot::Vector3>& verts,
    std::vector<godot::Vector3>& norms,
    std::vector<godot::Vector2>& uvs,
    std::vector<godot::Color>& colors,
    std::vector<int32_t>& indices,
    const godot::Vector3& p0, const godot::Vector3& p1,
    const godot::Vector3& p2, const godot::Vector3& p3,
    const godot::Vector3& n,
    const godot::Vector2& uv0, const godot::Vector2& uv1,
    const godot::Vector2& uv2, const godot::Vector2& uv3,
    const godot::Color& c0, const godot::Color& c1,
    const godot::Color& c2, const godot::Color& c3) {
    const int32_t base = static_cast<int32_t>(verts.size());
    verts.push_back(p0);
    verts.push_back(p1);
    verts.push_back(p2);
    verts.push_back(p3);
    norms.push_back(n);
    norms.push_back(n);
    norms.push_back(n);
    norms.push_back(n);
    uvs.push_back(uv0);
    uvs.push_back(uv1);
    uvs.push_back(uv2);
    uvs.push_back(uv3);
    colors.push_back(c0);
    colors.push_back(c1);
    colors.push_back(c2);
    colors.push_back(c3);
    indices.push_back(base + 0);
    indices.push_back(base + 1);
    indices.push_back(base + 2);
    indices.push_back(base + 1);
    indices.push_back(base + 3);
    indices.push_back(base + 2);
}

inline void emit_water_tri_vc(
    std::vector<godot::Vector3>& verts,
    std::vector<godot::Vector3>& norms,
    std::vector<godot::Vector2>& uvs,
    std::vector<godot::Color>& colors,
    std::vector<int32_t>& indices,
    const godot::Vector3& p0, const godot::Vector3& p1, const godot::Vector3& p2,
    const godot::Vector2& uv0, const godot::Vector2& uv1, const godot::Vector2& uv2,
    const godot::Color& c0, const godot::Color& c1, const godot::Color& c2) {
    godot::Vector3 n = (p2 - p0).cross(p1 - p0);
    if (n.length_squared() > 1e-10f) n.normalize();
    else n = godot::Vector3(0.0f, 1.0f, 0.0f);
    const int32_t base = static_cast<int32_t>(verts.size());
    verts.push_back(p0);
    verts.push_back(p1);
    verts.push_back(p2);
    norms.push_back(n);
    norms.push_back(n);
    norms.push_back(n);
    uvs.push_back(uv0);
    uvs.push_back(uv1);
    uvs.push_back(uv2);
    colors.push_back(c0);
    colors.push_back(c1);
    colors.push_back(c2);
    indices.push_back(base + 0);
    indices.push_back(base + 1);
    indices.push_back(base + 2);
}

void append_voxel_water_chunk_surface(
    const SimWorld& world,
    int32_t cx, int32_t cy, int32_t csize,
    float cs_f, float es_f, float half_vh,
    std::vector<uint8_t>& visited,
    std::vector<godot::Vector3>& verts,
    std::vector<godot::Vector3>& norms,
    std::vector<godot::Vector2>& uvs,
    std::vector<godot::Color>& colors,
    std::vector<int32_t>& indices,
    const godot::Ref<godot::ArrayMesh>& mesh) {
    const int32_t w = world.get_map_width();
    const int32_t h = world.get_map_height();
    const int32_t x_start = cx * csize;
    const int32_t y_start = cy * csize;
    const int32_t x_end = std::min(w, x_start + csize);
    const int32_t y_end = std::min(h, y_start + csize);
    const int32_t cw = x_end - x_start;
    const int32_t ch = y_end - y_start;
    if (cw <= 0 || ch <= 0) return;

    const auto& elev = world.get_elevation();
    const auto& v_lvl = world.get_voxel_water_level();
    const auto& v_wy = world.get_voxel_water_y();
    const auto& v_src = world.get_voxel_water_source();
    const float inv_fixed = 1.0f / 65536.0f;
    const float vh_f = half_vh * 2.0f;

    auto get_hg = [&](size_t idx) -> int32_t {
        const float el = static_cast<float>(elev[idx]) * inv_fixed;
        return static_cast<int32_t>(std::round((el * es_f) / half_vh));
    };
    auto get_kind = [&](size_t idx, int32_t hg) -> uint8_t {
        if (v_lvl[idx] == 0) return 0;
        if (elev[idx] <= 0 && hg < 0) {
            if (hg >= -3) return 1;
            if (hg >= -10) return 2;
            return 3;
        }
        return (!v_src.empty() && v_src[idx]) ? 4 : 5;
    };
    auto get_water_y = [&](size_t idx) -> float {
        const int32_t hw = v_wy[idx];
        const int32_t hg = get_hg(idx);
        const float lvl_norm = static_cast<float>(v_lvl[idx]) * (1.0f / 8.0f);
        const float recess = (0.12f + (1.0f - lvl_norm) * 0.40f) * vh_f;
        const float min_y = static_cast<float>(hg) * half_vh + 0.06f * vh_f;
        return std::max(min_y, static_cast<float>(hw) * half_vh - recess);
    };

    // Equivalence-partitioned corner water height smoothing for seamless 1..2 step ramps
    auto get_corner_y = [&](int32_t vx, int32_t vz, int32_t hw_self, float y_self) -> float {
        struct Sample { int32_t hw; float y; };
        Sample samples[4];
        int32_t n = 0;
        const int32_t ox[4] = {-1, 0, -1, 0};
        const int32_t oz[4] = {-1, -1, 0, 0};
        for (int k = 0; k < 4; ++k) {
            const int32_t gx = vx + ox[k];
            const int32_t gy = vz + oz[k];
            if (gx < 0 || gx >= w || gy < 0 || gy >= h) continue;
            const size_t idx = static_cast<size_t>(gy) * w + gx;
            if (v_lvl[idx] == 0) continue;
            samples[n++] = {v_wy[idx], get_water_y(idx)};
        }
        if (n <= 1) return y_self;

        for (int a = 1; a < n; ++a) {
            Sample key = samples[a];
            int b = a - 1;
            while (b >= 0 && samples[b].hw > key.hw) {
                samples[b + 1] = samples[b];
                b--;
            }
            samples[b + 1] = key;
        }

        // Split into connected elevation tiers separated by gaps > 2 half-voxels
        int32_t tier_start = 0;
        for (int k = 0; k < n; ++k) {
            const bool end_tier = (k + 1 == n) || ((samples[k + 1].hw - samples[k].hw) > 2);
            if (end_tier) {
                bool in_tier = false;
                float sum_y = 0.0f;
                for (int m = tier_start; m <= k; ++m) {
                    sum_y += samples[m].y;
                    if (samples[m].hw == hw_self) in_tier = true;
                }
                if (in_tier) {
                    return sum_y / static_cast<float>(k - tier_start + 1);
                }
                tier_start = k + 1;
            }
        }
        return y_self;
    };

    auto get_edge_info = [&](
        int32_t hw_self, int32_t hg_self, size_t nidx,
        bool& out_is_wf, bool& out_is_skirt, bool& out_bot_water, float& out_y_bot) {
        out_is_wf = false;
        out_is_skirt = false;
        out_bot_water = false;
        out_y_bot = 0.0f;
        const bool n_wet = (v_lvl[nidx] != 0);
        if (n_wet) {
            const int32_t nhw = v_wy[nidx];
            if (hw_self - nhw > 2) {
                out_is_wf = true;
                out_bot_water = true;
                out_y_bot = get_water_y(nidx);
            }
            // If 0 < hw_self - nhw <= 2, smooth corner ramp handles transition seamlessly
        } else {
            const int32_t nhg = get_hg(nidx);
            const int32_t bot_h = std::max(nhg, hg_self);
            if (hw_self > bot_h) {
                out_y_bot = static_cast<float>(bot_h) * half_vh;
                if (hw_self - bot_h > 2) {
                    out_is_wf = true;
                } else {
                    out_is_skirt = true;
                }
            }
        }
    };

    auto is_flat_mergeable = [&](int32_t gx, int32_t gy) -> bool {
        const size_t gidx = static_cast<size_t>(gy) * w + gx;
        if (v_lvl[gidx] == 0) return false;
        const int32_t hw = v_wy[gidx];
        const int32_t hg = get_hg(gidx);
        const float y_s = get_water_y(gidx);
        auto corner_matches = [&](int32_t vx, int32_t vz) -> bool {
            return std::abs(get_corner_y(vx, vz, hw, y_s) - y_s) < 1e-4f;
        };
        if (!corner_matches(gx, gy) || !corner_matches(gx + 1, gy) ||
            !corner_matches(gx, gy + 1) || !corner_matches(gx + 1, gy + 1)) {
            return false;
        }
        auto check_wf = [&](size_t nidx) -> bool {
            bool wf = false, sk = false, bw = false;
            float yb = 0.0f;
            get_edge_info(hw, hg, nidx, wf, sk, bw, yb);
            return wf;
        };
        if (gx > 0 && check_wf(gidx - 1)) return false;
        if (gx + 1 < w && check_wf(gidx + 1)) return false;
        if (gy > 0 && check_wf(gidx - w)) return false;
        if (gy + 1 < h && check_wf(gidx + w)) return false;
        return true;
    };

    visited.assign(static_cast<size_t>(cw) * static_cast<size_t>(ch), 0);
    verts.clear();
    norms.clear();
    uvs.clear();
    colors.clear();
    indices.clear();

    // 1. Greedy-meshed flat interior water top faces
    for (int32_t ly = 0; ly < ch; ++ly) {
        for (int32_t lx = 0; lx < cw; ++lx) {
            const size_t lidx = static_cast<size_t>(ly) * cw + lx;
            if (visited[lidx]) continue;

            const int32_t gx = x_start + lx;
            const int32_t gy = y_start + ly;
            const size_t gidx = static_cast<size_t>(gy) * w + gx;
            const uint8_t wk = get_kind(gidx, get_hg(gidx));
            if (wk == 0) {
                visited[lidx] = 1;
                continue;
            }
            if (!is_flat_mergeable(gx, gy)) continue;

            const int32_t hw = v_wy[gidx];
            const uint8_t lvl = v_lvl[gidx];
            const float y_top = get_water_y(gidx);

            int32_t run_w = 1;
            while (lx + run_w < cw) {
                const size_t nlidx = static_cast<size_t>(ly) * cw + (lx + run_w);
                if (visited[nlidx]) break;
                const size_t ngidx = static_cast<size_t>(gy) * w + (gx + run_w);
                if (get_kind(ngidx, get_hg(ngidx)) != wk || v_wy[ngidx] != hw || v_lvl[ngidx] != lvl ||
                    !is_flat_mergeable(gx + run_w, gy)) break;
                run_w++;
            }

            int32_t run_h = 1;
            while (ly + run_h < ch) {
                bool row_ok = true;
                const int32_t ngy = gy + run_h;
                for (int32_t dx = 0; dx < run_w; ++dx) {
                    const size_t nlidx = static_cast<size_t>(ly + run_h) * cw + (lx + dx);
                    if (visited[nlidx]) { row_ok = false; break; }
                    const size_t ngidx = static_cast<size_t>(ngy) * w + (gx + dx);
                    if (get_kind(ngidx, get_hg(ngidx)) != wk || v_wy[ngidx] != hw || v_lvl[ngidx] != lvl ||
                        !is_flat_mergeable(gx + dx, ngy)) { row_ok = false; break; }
                }
                if (!row_ok) break;
                run_h++;
            }

            for (int32_t dy = 0; dy < run_h; ++dy) {
                for (int32_t dx = 0; dx < run_w; ++dx) {
                    visited[static_cast<size_t>(ly + dy) * cw + (lx + dx)] = 1;
                }
            }

            const float x0 = static_cast<float>(gx) * cs_f;
            const float x1 = static_cast<float>(gx + run_w) * cs_f;
            const float z0 = static_cast<float>(gy) * cs_f;
            const float z1 = static_cast<float>(gy + run_h) * cs_f;
            const godot::Color c = voxel_water_color(wk, lvl);
            const godot::Vector2 ruv(1.0f, 0.0f);

            emit_water_quad_vc(
                verts, norms, uvs, colors, indices,
                godot::Vector3(x0, y_top, z0),
                godot::Vector3(x1, y_top, z0),
                godot::Vector3(x0, y_top, z1),
                godot::Vector3(x1, y_top, z1),
                godot::Vector3(0.0f, 1.0f, 0.0f),
                ruv, ruv, ruv, ruv, c, c, c, c);
        }
    }

    // 2. Smooth water transition ramps, waterfall crests, curtains, plunge aprons, and aligned side skirts
    const float inset = 0.18f * cs_f;
    const float crest_out = 0.03f * cs_f;
    const float curtain_out = 0.09f * cs_f;
    const float plunge_out = 0.34f * cs_f;
    const godot::Color foam_col(0.82f, 0.95f, 1.0f, 0.92f);

    for (int32_t ly = 0; ly < ch; ++ly) {
        const int32_t gy = y_start + ly;
        const float z0 = static_cast<float>(gy) * cs_f;
        const float z1 = static_cast<float>(gy + 1) * cs_f;
        for (int32_t lx = 0; lx < cw; ++lx) {
            const int32_t gx = x_start + lx;
            const float x0 = static_cast<float>(gx) * cs_f;
            const float x1 = static_cast<float>(gx + 1) * cs_f;
            const size_t gidx = static_cast<size_t>(gy) * w + gx;
            const int32_t hg_self = get_hg(gidx);
            const uint8_t wk = get_kind(gidx, hg_self);
            if (wk == 0) continue;

            const int32_t hw = v_wy[gidx];
            const uint8_t lvl = v_lvl[gidx];
            const float y_self = get_water_y(gidx);
            const godot::Color base_c = voxel_water_color(wk, lvl);

            const float y00 = get_corner_y(gx, gy, hw, y_self);
            const float y10 = get_corner_y(gx + 1, gy, hw, y_self);
            const float y01 = get_corner_y(gx, gy + 1, hw, y_self);
            const float y11 = get_corner_y(gx + 1, gy + 1, hw, y_self);

            struct EdgeState {
                bool is_wf = false;
                bool is_skirt = false;
                bool bot_water = false;
                float y_bot = 0.0f;
                godot::Color bot_col;
            };
            EdgeState edges[4]; // 0:-X, 1:+X, 2:-Z, 3:+Z
            const size_t nidxs[4] = {
                (gx > 0) ? (gidx - 1) : gidx,
                (gx + 1 < w) ? (gidx + 1) : gidx,
                (gy > 0) ? (gidx - w) : gidx,
                (gy + 1 < h) ? (gidx + w) : gidx
            };
            const bool valid_nbr[4] = {gx > 0, gx + 1 < w, gy > 0, gy + 1 < h};

            for (int e = 0; e < 4; ++e) {
                if (!valid_nbr[e]) continue;
                get_edge_info(hw, hg_self, nidxs[e], edges[e].is_wf, edges[e].is_skirt, edges[e].bot_water, edges[e].y_bot);
                if (edges[e].bot_water) {
                    const uint8_t nwk = get_kind(nidxs[e], get_hg(nidxs[e]));
                    edges[e].bot_col = voxel_water_color(nwk ? nwk : wk, v_lvl[nidxs[e]]);
                } else {
                    edges[e].bot_col = base_c;
                }
            }

            const size_t lidx = static_cast<size_t>(ly) * cw + lx;
            const float ix0 = edges[0].is_wf ? (x0 + inset) : x0;
            const float ix1 = edges[1].is_wf ? (x1 - inset) : x1;
            const float iz0 = edges[2].is_wf ? (z0 + inset) : z0;
            const float iz1 = edges[3].is_wf ? (z1 - inset) : z1;

            auto sample_top_y = [&](float px, float pz) -> float {
                const float tx = std::clamp((px - x0) / cs_f, 0.0f, 1.0f);
                const float tz = std::clamp((pz - z0) / cs_f, 0.0f, 1.0f);
                const float ya = y00 + (y10 - y00) * tx;
                const float yb = y01 + (y11 - y01) * tx;
                return ya + (yb - ya) * tz;
            };

            const float iy00 = sample_top_y(ix0, iz0);
            const float iy10 = sample_top_y(ix1, iz0);
            const float iy01 = sample_top_y(ix0, iz1);
            const float iy11 = sample_top_y(ix1, iz1);

            if (!visited[lidx]) {
                const godot::Vector3 p00(ix0, iy00, iz0);
                const godot::Vector3 p10(ix1, iy10, iz0);
                const godot::Vector3 p01(ix0, iy01, iz1);
                const godot::Vector3 p11(ix1, iy11, iz1);
                const godot::Vector2 ruv(1.0f, 0.0f);
                emit_water_tri_vc(verts, norms, uvs, colors, indices, p00, p10, p01, ruv, ruv, ruv, base_c, base_c, base_c);
                emit_water_tri_vc(verts, norms, uvs, colors, indices, p10, p11, p01, ruv, ruv, ruv, base_c, base_c, base_c);
            }

            // Edge endpoints matching emit_water_side winding:
            // 0 (-X): (x0,z0)->(x0,z1), out=(-1,0,0)
            // 1 (+X): (x1,z1)->(x1,z0), out=(+1,0,0)
            // 2 (-Z): (x1,z0)->(x0,z0), out=(0,0,-1)
            // 3 (+Z): (x0,z1)->(x1,z1), out=(0,0,+1)
            const godot::Vector3 edge_bl[4] = {
                godot::Vector3(x0, y00, z0), godot::Vector3(x1, y11, z1),
                godot::Vector3(x1, y10, z0), godot::Vector3(x0, y01, z1)
            };
            const godot::Vector3 edge_br[4] = {
                godot::Vector3(x0, y01, z1), godot::Vector3(x1, y10, z0),
                godot::Vector3(x0, y00, z0), godot::Vector3(x1, y11, z1)
            };
            const godot::Vector3 in_bl[4] = {
                godot::Vector3(ix0, iy00, iz0), godot::Vector3(ix1, iy11, iz1),
                godot::Vector3(ix1, iy10, iz0), godot::Vector3(ix0, iy01, iz1)
            };
            const godot::Vector3 in_br[4] = {
                godot::Vector3(ix0, iy01, iz1), godot::Vector3(ix1, iy10, iz0),
                godot::Vector3(ix0, iy00, iz0), godot::Vector3(ix1, iy11, iz1)
            };
            const godot::Vector3 out_dirs[4] = {
                godot::Vector3(-1.0f, 0.0f, 0.0f), godot::Vector3(1.0f, 0.0f, 0.0f),
                godot::Vector3(0.0f, 0.0f, -1.0f), godot::Vector3(0.0f, 0.0f, 1.0f)
            };

            for (int e = 0; e < 4; ++e) {
                const EdgeState& es = edges[e];
                if (es.is_skirt) {
                    const godot::Vector3& bl = edge_bl[e];
                    const godot::Vector3& br = edge_br[e];
                    if (bl.y <= es.y_bot && br.y <= es.y_bot) continue;
                    const float yb0 = std::min(bl.y, es.y_bot);
                    const float yb1 = std::min(br.y, es.y_bot);
                    emit_water_quad_vc(
                        verts, norms, uvs, colors, indices,
                        bl, br,
                        godot::Vector3(bl.x, yb0, bl.z),
                        godot::Vector3(br.x, yb1, br.z),
                        out_dirs[e],
                        godot::Vector2(1.0f, 0.0f), godot::Vector2(1.0f, 0.0f),
                        godot::Vector2(0.0f, 0.0f), godot::Vector2(0.0f, 0.0f),
                        base_c, base_c, base_c, base_c);
                } else if (es.is_wf) {
                    const godot::Vector3& ibl = in_bl[e];
                    const godot::Vector3& ibr = in_br[e];
                    const godot::Vector3& ebl = edge_bl[e];
                    const godot::Vector3& ebr = edge_br[e];
                    const godot::Vector3& od = out_dirs[e];
                    const float drop_l = std::max(0.05f, ibl.y - es.y_bot);
                    const float drop_r = std::max(0.05f, ibr.y - es.y_bot);

                    const float crest_drop_l = std::min(0.24f * vh_f, drop_l * 0.22f);
                    const float crest_drop_r = std::min(0.24f * vh_f, drop_r * 0.22f);
                    const float plunge_h_l = std::min(0.26f * vh_f, drop_l * 0.28f);
                    const float plunge_h_r = std::min(0.26f * vh_f, drop_r * 0.28f);

                    const godot::Vector3 c_bl(ebl.x + od.x * crest_out, ibl.y - crest_drop_l, ebl.z + od.z * crest_out);
                    const godot::Vector3 c_br(ebr.x + od.x * crest_out, ibr.y - crest_drop_r, ebr.z + od.z * crest_out);

                    const godot::Vector3 p_bl(ebl.x + od.x * curtain_out, es.y_bot + plunge_h_l, ebl.z + od.z * curtain_out);
                    const godot::Vector3 p_br(ebr.x + od.x * curtain_out, es.y_bot + plunge_h_r, ebr.z + od.z * curtain_out);

                    const godot::Vector3 end_bl(ebl.x + od.x * plunge_out, es.y_bot, ebl.z + od.z * plunge_out);
                    const godot::Vector3 end_br(ebr.x + od.x * plunge_out, es.y_bot, ebr.z + od.z * plunge_out);

                    const godot::Color crest_c(
                        base_c.r * 0.72f + foam_col.r * 0.28f,
                        base_c.g * 0.72f + foam_col.g * 0.28f,
                        base_c.b * 0.72f + foam_col.b * 0.28f, base_c.a);
                    const godot::Color curtain_c(
                        base_c.r * 0.45f + foam_col.r * 0.55f,
                        base_c.g * 0.45f + foam_col.g * 0.55f,
                        base_c.b * 0.45f + foam_col.b * 0.55f, 0.88f);
                    const godot::Color plunge_c = foam_col;

                    godot::Vector3 n_crest = (od * 0.5f + godot::Vector3(0.0f, 0.866f, 0.0f)).normalized();
                    godot::Vector3 n_curtain = (od + godot::Vector3(0.0f, 0.14f, 0.0f)).normalized();
                    godot::Vector3 n_apron = (od * 0.45f + godot::Vector3(0.0f, 0.89f, 0.0f)).normalized();

                    const godot::Vector2 r_top(1.0f, 0.0f);
                    const godot::Vector2 r_mid(0.5f, 0.0f);
                    const godot::Vector2 r_end(es.bot_water ? 1.0f : 0.0f, 0.0f);

                    // 1) Rounded waterfall crest lip
                    emit_water_quad_vc(
                        verts, norms, uvs, colors, indices,
                        ibl, ibr, c_bl, c_br, n_crest,
                        r_top, r_top, r_mid, r_mid,
                        base_c, base_c, crest_c, crest_c);

                    // 2) Slightly sloped waterfall curtain (offset forward of rock cliff)
                    emit_water_quad_vc(
                        verts, norms, uvs, colors, indices,
                        c_bl, c_br, p_bl, p_br, n_curtain,
                        r_mid, r_mid, r_end, r_end,
                        crest_c, crest_c, curtain_c, curtain_c);

                    // 3) Waterfall end / flared plunge foam apron onto lower water or bed
                    emit_water_quad_vc(
                        verts, norms, uvs, colors, indices,
                        p_bl, p_br, end_bl, end_br, n_apron,
                        r_end, r_end, r_end, r_end,
                        plunge_c, plunge_c, es.bot_col, es.bot_col);
                }
            }

            // Fill convex corners where two orthogonal waterfall edges meet on the same cell
            const int corner_pairs[4][2] = {{0, 2}, {2, 1}, {1, 3}, {3, 0}}; // (-X,-Z), (-Z,+X), (+X,+Z), (+Z,-X)
            for (int cp = 0; cp < 4; ++cp) {
                const int e_a = corner_pairs[cp][0];
                const int e_b = corner_pairs[cp][1];
                if (!edges[e_a].is_wf || !edges[e_b].is_wf) continue;

                const godot::Vector3& od_a = out_dirs[e_a];
                const godot::Vector3& od_b = out_dirs[e_b];
                const float cx_in = (od_a.x + od_b.x > 0.0f) ? ix1 : ix0;
                const float cz_in = (od_a.z + od_b.z > 0.0f) ? iz1 : iz0;
                const float cx_ed = (od_a.x + od_b.x > 0.0f) ? x1 : x0;
                const float cz_ed = (od_a.z + od_b.z > 0.0f) ? z1 : z0;
                const float cy_in = sample_top_y(cx_in, cz_in);
                const float y_bot_c = std::min(edges[e_a].y_bot, edges[e_b].y_bot);
                const float drop_c = std::max(0.05f, cy_in - y_bot_c);
                const float y_crest_c = cy_in - std::min(0.24f * vh_f, drop_c * 0.22f);
                const float y_plunge_c = y_bot_c + std::min(0.26f * vh_f, drop_c * 0.28f);

                const godot::Vector3 p_in(cx_in, cy_in, cz_in);
                const godot::Vector3 p_ca(cx_ed + od_a.x * crest_out, y_crest_c, cz_in + od_a.z * crest_out);
                const godot::Vector3 p_cb(cx_in + od_b.x * crest_out, y_crest_c, cz_ed + od_b.z * crest_out);
                const godot::Vector3 p_cc(cx_ed + (od_a.x + od_b.x) * crest_out, y_crest_c, cz_ed + (od_a.z + od_b.z) * crest_out);

                const godot::Vector3 p_pa(cx_ed + od_a.x * curtain_out, y_plunge_c, cz_in + od_a.z * curtain_out);
                const godot::Vector3 p_pb(cx_in + od_b.x * curtain_out, y_plunge_c, cz_ed + od_b.z * curtain_out);
                const godot::Vector3 p_pc(cx_ed + (od_a.x + od_b.x) * curtain_out, y_plunge_c, cz_ed + (od_a.z + od_b.z) * curtain_out);

                const godot::Vector3 p_ea(cx_ed + od_a.x * plunge_out, y_bot_c, cz_in + od_a.z * plunge_out);
                const godot::Vector3 p_eb(cx_in + od_b.x * plunge_out, y_bot_c, cz_ed + od_b.z * plunge_out);
                const godot::Vector3 p_ec(cx_ed + (od_a.x + od_b.x) * plunge_out, y_bot_c, cz_ed + (od_a.z + od_b.z) * plunge_out);

                const godot::Color crest_c(
                    base_c.r * 0.72f + foam_col.r * 0.28f,
                    base_c.g * 0.72f + foam_col.g * 0.28f,
                    base_c.b * 0.72f + foam_col.b * 0.28f, base_c.a);
                const godot::Color curtain_c(
                    base_c.r * 0.45f + foam_col.r * 0.55f,
                    base_c.g * 0.45f + foam_col.g * 0.55f,
                    base_c.b * 0.45f + foam_col.b * 0.55f, 0.88f);
                const godot::Color end_c = edges[e_a].bot_water ? edges[e_a].bot_col : edges[e_b].bot_col;
                const godot::Vector2 r_top(1.0f, 0.0f);
                const godot::Vector2 r_mid(0.5f, 0.0f);
                const godot::Vector2 r_end((edges[e_a].bot_water || edges[e_b].bot_water) ? 1.0f : 0.0f, 0.0f);

                // Note: (e_a -> e_b) in corner_pairs goes clockwise around +Y, so p_ca is to the right of p_cb from outside
                emit_water_tri_vc(verts, norms, uvs, colors, indices, p_in, p_cb, p_cc, r_top, r_mid, r_mid, base_c, crest_c, crest_c);
                emit_water_tri_vc(verts, norms, uvs, colors, indices, p_in, p_cc, p_ca, r_top, r_mid, r_mid, base_c, crest_c, crest_c);

                emit_water_tri_vc(verts, norms, uvs, colors, indices, p_cb, p_cc, p_pb, r_mid, r_mid, r_end, crest_c, crest_c, curtain_c);
                emit_water_tri_vc(verts, norms, uvs, colors, indices, p_cc, p_pc, p_pb, r_mid, r_end, r_end, crest_c, curtain_c, curtain_c);
                emit_water_tri_vc(verts, norms, uvs, colors, indices, p_cc, p_ca, p_pc, r_mid, r_mid, r_end, crest_c, crest_c, curtain_c);
                emit_water_tri_vc(verts, norms, uvs, colors, indices, p_ca, p_pa, p_pc, r_mid, r_end, r_end, crest_c, curtain_c, curtain_c);

                emit_water_tri_vc(verts, norms, uvs, colors, indices, p_pb, p_pc, p_eb, r_end, r_end, r_end, foam_col, foam_col, end_c);
                emit_water_tri_vc(verts, norms, uvs, colors, indices, p_pc, p_ec, p_eb, r_end, r_end, r_end, foam_col, end_c, end_c);
                emit_water_tri_vc(verts, norms, uvs, colors, indices, p_pc, p_pa, p_ec, r_end, r_end, r_end, foam_col, foam_col, end_c);
                emit_water_tri_vc(verts, norms, uvs, colors, indices, p_pa, p_ea, p_ec, r_end, r_end, r_end, foam_col, end_c, end_c);
            }
        }
    }

    if (verts.empty()) return;

    godot::PackedVector3Array p_verts;
    godot::PackedVector3Array p_norms;
    godot::PackedVector2Array p_uvs;
    godot::PackedColorArray p_cols;
    godot::PackedInt32Array p_idx;
    p_verts.resize(static_cast<int64_t>(verts.size()));
    p_norms.resize(static_cast<int64_t>(norms.size()));
    p_uvs.resize(static_cast<int64_t>(uvs.size()));
    p_cols.resize(static_cast<int64_t>(colors.size()));
    p_idx.resize(static_cast<int64_t>(indices.size()));

    std::memcpy(p_verts.ptrw(), verts.data(), verts.size() * sizeof(godot::Vector3));
    std::memcpy(p_norms.ptrw(), norms.data(), norms.size() * sizeof(godot::Vector3));
    std::memcpy(p_uvs.ptrw(), uvs.data(), uvs.size() * sizeof(godot::Vector2));
    std::memcpy(p_cols.ptrw(), colors.data(), colors.size() * sizeof(godot::Color));
    std::memcpy(p_idx.ptrw(), indices.data(), indices.size() * sizeof(int32_t));

    godot::Array arrays;
    arrays.resize(godot::Mesh::ARRAY_MAX);
    arrays[godot::Mesh::ARRAY_VERTEX] = p_verts;
    arrays[godot::Mesh::ARRAY_NORMAL] = p_norms;
    arrays[godot::Mesh::ARRAY_TEX_UV] = p_uvs;
    arrays[godot::Mesh::ARRAY_COLOR] = p_cols;
    arrays[godot::Mesh::ARRAY_INDEX] = p_idx;
    mesh->add_surface_from_arrays(godot::Mesh::PRIMITIVE_TRIANGLES, arrays);
}
} // namespace

godot::Ref<godot::ArrayMesh> SimBridge::build_voxel_water_array_mesh(
    double cell_size, double elevation_scale, double voxel_height, int32_t chunk_size) const {
    godot::Ref<godot::ArrayMesh> mesh;
    const int32_t w = _world.get_map_width();
    const int32_t h = _world.get_map_height();
    const auto& elev = _world.get_elevation();
    const auto& v_lvl = _world.get_voxel_water_level();
    const auto& v_wy = _world.get_voxel_water_y();

    const size_t total = static_cast<size_t>(w) * static_cast<size_t>(h);
    if (w <= 1 || h <= 1 || elev.size() != total || v_lvl.size() != total ||
        v_wy.size() != total || cell_size <= 0.0 || voxel_height <= 0.0) {
        return mesh;
    }

    const int32_t csize = std::max<int32_t>(8, chunk_size);
    const int32_t chunks_x = (w + csize - 1) / csize;
    const int32_t chunks_y = (h + csize - 1) / csize;
    const float cs_f = static_cast<float>(cell_size);
    const float es_f = static_cast<float>(elevation_scale);
    const float half_vh = static_cast<float>(voxel_height) * 0.5f;

    mesh.instantiate();
    std::vector<uint8_t> visited;
    std::vector<godot::Vector3> verts;
    std::vector<godot::Vector3> norms;
    std::vector<godot::Vector2> uvs;
    std::vector<godot::Color> colors;
    std::vector<int32_t> indices;

    for (int32_t cy = 0; cy < chunks_y; ++cy) {
        for (int32_t cx = 0; cx < chunks_x; ++cx) {
            append_voxel_water_chunk_surface(
                _world, cx, cy, csize, cs_f, es_f, half_vh,
                visited, verts, norms, uvs, colors, indices, mesh);
        }
    }
    return mesh;
}

godot::Ref<godot::ArrayMesh> SimBridge::build_voxel_water_chunk_mesh(
    int32_t cx, int32_t cy, double cell_size, double elevation_scale, double voxel_height, int32_t chunk_size) const {
    godot::Ref<godot::ArrayMesh> mesh;
    const int32_t w = _world.get_map_width();
    const int32_t h = _world.get_map_height();
    const size_t total = static_cast<size_t>(w) * static_cast<size_t>(h);
    if (w <= 1 || h <= 1 || _world.get_elevation().size() != total ||
        _world.get_voxel_water_level().size() != total || _world.get_voxel_water_y().size() != total ||
        cell_size <= 0.0 || voxel_height <= 0.0) {
        return mesh;
    }

    const int32_t csize = std::max<int32_t>(8, chunk_size);
    const int32_t chunks_x = (w + csize - 1) / csize;
    const int32_t chunks_y = (h + csize - 1) / csize;
    if (cx < 0 || cx >= chunks_x || cy < 0 || cy >= chunks_y) return mesh;

    mesh.instantiate();
    std::vector<uint8_t> visited;
    std::vector<godot::Vector3> verts;
    std::vector<godot::Vector3> norms;
    std::vector<godot::Vector2> uvs;
    std::vector<godot::Color> colors;
    std::vector<int32_t> indices;

    append_voxel_water_chunk_surface(
        _world, cx, cy, csize,
        static_cast<float>(cell_size),
        static_cast<float>(elevation_scale),
        static_cast<float>(voxel_height) * 0.5f,
        visited, verts, norms, uvs, colors, indices, mesh);
    return mesh;
}

godot::PackedInt32Array SimBridge::get_dirty_water_chunks() const {
    godot::PackedInt32Array out;
    const int32_t w = _world.get_map_width();
    const int32_t h = _world.get_map_height();
    if (w <= 1 || h <= 1) return out;
    const int32_t chunks_x = (w + SimWorld::VOXEL_WATER_CHUNK_SIZE - 1) / SimWorld::VOXEL_WATER_CHUNK_SIZE;
    const int32_t chunks_y = (h + SimWorld::VOXEL_WATER_CHUNK_SIZE - 1) / SimWorld::VOXEL_WATER_CHUNK_SIZE;
    const auto& dirty = _world.get_voxel_water_dirty_chunks();
    if (dirty.size() != static_cast<size_t>(chunks_x) * chunks_y) return out;

    for (int32_t cy = 0; cy < chunks_y; ++cy) {
        for (int32_t cx = 0; cx < chunks_x; ++cx) {
            if (dirty[static_cast<size_t>(cy) * chunks_x + cx]) {
                out.push_back(cx);
                out.push_back(cy);
            }
        }
    }
    return out;
}

void SimBridge::clear_dirty_water_chunks() {
    _world.clear_voxel_water_dirty_chunks();
}

bool SimBridge::step_voxel_water(int32_t max_updates) {
    return _world.tick_voxel_water(max_updates);
}

void SimBridge::place_voxel_water(int32_t gx, int32_t gy, bool is_source) {
    _world.place_voxel_water(gx, gy, is_source);
}

void SimBridge::remove_voxel_water(int32_t gx, int32_t gy) {
    _world.remove_voxel_water(gx, gy);
}

int32_t SimBridge::get_voxel(int32_t gx, int32_t gy, int32_t gz) const {
    return static_cast<int32_t>(_world.get_voxel(gx, gy, gz));
}

void SimBridge::set_voxel(int32_t gx, int32_t gy, int32_t gz, int32_t block_type) {
    _world.set_voxel(gx, gy, gz, static_cast<uint8_t>(block_type));
}

godot::PackedInt32Array SimBridge::get_dirty_terrain_chunks() const {
    godot::PackedInt32Array out;
    const int32_t w = _world.get_map_width();
    const int32_t h = _world.get_map_height();
    if (w <= 1 || h <= 1) return out;
    const int32_t chunks_x = (w + SimWorld::VOXEL_WATER_CHUNK_SIZE - 1) / SimWorld::VOXEL_WATER_CHUNK_SIZE;
    const int32_t chunks_y = (h + SimWorld::VOXEL_WATER_CHUNK_SIZE - 1) / SimWorld::VOXEL_WATER_CHUNK_SIZE;
    const auto& dirty = _world.get_voxel_terrain_dirty_chunks();
    if (dirty.size() != static_cast<size_t>(chunks_x) * chunks_y) return out;

    for (int32_t cy = 0; cy < chunks_y; ++cy) {
        for (int32_t cx = 0; cx < chunks_x; ++cx) {
            if (dirty[static_cast<size_t>(cy) * chunks_x + cx]) {
                out.push_back(cx);
                out.push_back(cy);
            }
        }
    }
    return out;
}

void SimBridge::clear_dirty_terrain_chunks() {
    _world.clear_voxel_terrain_dirty_chunks();
}

bool SimBridge::dig_voxel(int32_t gx, int32_t gy, int32_t gz) {
    return _world.dig_voxel(gx, gy, gz);
}

bool SimBridge::place_voxel_from_inventory(int32_t gx, int32_t gy, int32_t gz, int64_t item_id) {
    return _world.place_voxel_from_inventory(gx, gy, gz, static_cast<uint64_t>(item_id));
}

namespace {
inline const char* voxel_item_name(VoxelBlock b) {
    switch (b) {
        case VoxelBlock::SEABED:   return "Seabed";
        case VoxelBlock::SAND:     return "Sand";
        case VoxelBlock::GRASS:    return "Grass";
        case VoxelBlock::FOREST:   return "Forest Turf";
        case VoxelBlock::DIRT:     return "Dirt";
        case VoxelBlock::ROCK:     return "Rock";
        case VoxelBlock::SNOW:     return "Snow";
        case VoxelBlock::RIVERBED: return "Riverbed";
        case VoxelBlock::ORE:      return "Ore";
        case VoxelBlock::BEDROCK:  return "Bedrock";
        case VoxelBlock::WOOD:     return "Wood";
        default:                   return "Item";
    }
}
inline const char* crop_item_name(uint8_t crop_type) {
    switch (crop_type) {
        case 1:  return "Wheat";
        case 2:  return "Corn";
        case 3:  return "Soy";
        case 4:  return "Carrot";
        case 5:  return "Potato";
        default: return "Crop";
    }
}
} // namespace

godot::TypedArray<godot::Dictionary> SimBridge::get_inventory() const {
    godot::TypedArray<godot::Dictionary> arr;
    const Inventory& inv = _world.get_player_inventory();
    for (int i = 0; i < Inventory::MAX_SLOTS; ++i) {
        godot::Dictionary d;
        const uint64_t iid = inv.slots[i].item_id;
        d["slot"] = i;
        d["item_id"] = static_cast<int64_t>(iid);
        d["count"] = static_cast<int64_t>(inv.slots[i].count);
        const VoxelBlock vb = item_id_to_voxel(iid);
        const uint8_t crop_t = item_id_to_crop(iid);
        d["is_block"] = (vb != VoxelBlock::AIR);
        if (vb != VoxelBlock::AIR) {
            d["name"] = godot::String(voxel_item_name(vb));
        } else if (iid == ITEM_WOOD) {
            d["name"] = godot::String("Wood");
        } else if (crop_t != 0) {
            d["name"] = godot::String(crop_item_name(crop_t));
        } else if (iid != 0) {
            d["name"] = godot::String("Item #") + godot::String::num_int64(static_cast<int64_t>(iid));
        } else {
            d["name"] = godot::String("");
        }
        arr.push_back(d);
    }
    return arr;
}

bool SimBridge::add_inventory_item(int64_t item_id, int64_t count) {
    if (item_id <= 0 || count <= 0) return false;
    return _world.add_inventory_item(static_cast<uint64_t>(item_id), static_cast<uint32_t>(count));
}

bool SimBridge::remove_inventory_item(int64_t item_id, int64_t count) {
    if (item_id <= 0 || count <= 0) return false;
    return _world.remove_inventory_item(static_cast<uint64_t>(item_id), static_cast<uint32_t>(count));
}

int64_t SimBridge::get_inventory_count(int64_t item_id) const {
    if (item_id <= 0) return 0;
    return static_cast<int64_t>(_world.get_inventory_count(static_cast<uint64_t>(item_id)));
}

bool SimBridge::move_inventory_slot(int32_t from_slot, int32_t to_slot) {
    return _world.move_inventory_slot(from_slot, to_slot);
}

bool SimBridge::chop_tree(const godot::Vector2 &world_pos, int64_t damage, double max_reach) {
    int64_t fx = (int64_t)(world_pos.x * 65536.0);
    int64_t fz = (int64_t)(world_pos.y * 65536.0);
    int64_t reach_fixed = (max_reach > 0.0) ? (int64_t)(max_reach * 65536.0) : 0;
    return _world.chop_tree(fx, fz, (int32_t)damage, reach_fixed);
}

bool SimBridge::chop_tree_fixed(int64_t world_x, int64_t world_z, int64_t damage, int64_t max_reach) {
    return _world.chop_tree(world_x, world_z, (int32_t)damage, max_reach);
}

int64_t SimBridge::get_tree_health(int64_t tree_id) const {
    return (int64_t)_world.get_tree_health((uint32_t)tree_id);
}

bool SimBridge::is_tree_alive(int64_t tree_id) const {
    return _world.is_tree_alive((uint32_t)tree_id);
}

godot::Dictionary SimBridge::get_nearest_tree(const godot::Vector2 &world_pos, double max_reach) const {
    int64_t fx = (int64_t)(world_pos.x * 65536.0);
    int64_t fz = (int64_t)(world_pos.y * 65536.0);
    int64_t reach_fixed = (max_reach > 0.0) ? (int64_t)(max_reach * 65536.0) : 0;
    const TerrainTree* t = _world.get_nearest_tree(fx, fz, reach_fixed);
    godot::Dictionary d;
    if (t) {
        d["id"] = (int64_t)t->id;
        d["chunk_x"] = (int64_t)t->chunk_x;
        d["chunk_y"] = (int64_t)t->chunk_y;
        d["position"] = godot::Vector3((float)t->x / 65536.0f, (float)t->elevation / 65536.0f, (float)t->z / 65536.0f);
        d["normal"] = godot::Vector3((float)t->normal_x / 65536.0f, (float)t->normal_y / 65536.0f, (float)t->normal_z / 65536.0f);
        d["species"] = (int64_t)t->species;
        d["growth"] = (double)t->age_growth / 65536.0;
        d["scale"] = (double)t->max_scale / 65536.0;
        d["seed"] = (int64_t)t->seed;
        d["last_sim_tick"] = (int64_t)t->last_sim_tick;
        d["flags"] = (int64_t)t->flags;
        d["health"] = (int64_t)t->health;
        d["max_health"] = (int64_t)t->max_health;
        d["is_alive"] = t->is_alive();
        d["is_felled"] = t->is_felled();
    }
    return d;
}

int64_t SimBridge::get_tree_count() const {
    return (int64_t)_world.get_tree_count();
}

godot::TypedArray<godot::Dictionary> SimBridge::get_trees_in_chunk(int64_t cx, int64_t cy) const {
    godot::TypedArray<godot::Dictionary> arr;
    const auto& tree_indices = _world.get_trees_in_chunk((int32_t)cx, (int32_t)cy);
    const auto& all_trees = _world.get_terrain_trees();

    for (uint32_t idx : tree_indices) {
        if (idx >= all_trees.size()) continue;
        const auto& t = all_trees[idx];
        godot::Dictionary d;
        d["id"] = (int64_t)t.id;
        d["chunk_x"] = (int64_t)t.chunk_x;
        d["chunk_y"] = (int64_t)t.chunk_y;
        d["position"] = godot::Vector3((float)t.x / 65536.0f, (float)t.elevation / 65536.0f, (float)t.z / 65536.0f);
        d["normal"] = godot::Vector3((float)t.normal_x / 65536.0f, (float)t.normal_y / 65536.0f, (float)t.normal_z / 65536.0f);
        d["species"] = (int64_t)t.species;
        d["growth"] = (double)t.age_growth / 65536.0;
        d["scale"] = (double)t.max_scale / 65536.0;
        d["seed"] = (int64_t)t.seed;
        d["last_sim_tick"] = (int64_t)t.last_sim_tick;
        d["flags"] = (int64_t)t.flags;
        d["health"] = (int64_t)t.health;
        d["max_health"] = (int64_t)t.max_health;
        d["is_alive"] = t.is_alive();
        d["is_felled"] = t.is_felled();
        arr.push_back(d);
    }
    return arr;
}

godot::TypedArray<godot::Dictionary> SimBridge::get_all_trees() const {
    godot::TypedArray<godot::Dictionary> arr;
    const auto& all_trees = _world.get_terrain_trees();
    for (const auto& t : all_trees) {
        godot::Dictionary d;
        d["id"] = (int64_t)t.id;
        d["chunk_x"] = (int64_t)t.chunk_x;
        d["chunk_y"] = (int64_t)t.chunk_y;
        d["position"] = godot::Vector3((float)t.x / 65536.0f, (float)t.elevation / 65536.0f, (float)t.z / 65536.0f);
        d["normal"] = godot::Vector3((float)t.normal_x / 65536.0f, (float)t.normal_y / 65536.0f, (float)t.normal_z / 65536.0f);
        d["species"] = (int64_t)t.species;
        d["growth"] = (double)t.age_growth / 65536.0;
        d["scale"] = (double)t.max_scale / 65536.0;
        d["seed"] = (int64_t)t.seed;
        d["last_sim_tick"] = (int64_t)t.last_sim_tick;
        d["flags"] = (int64_t)t.flags;
        d["health"] = (int64_t)t.health;
        d["max_health"] = (int64_t)t.max_health;
        d["is_alive"] = t.is_alive();
        d["is_felled"] = t.is_felled();
        arr.push_back(d);
    }
    return arr;
}

godot::PackedFloat32Array SimBridge::get_tree_render_data(int64_t cx, int64_t cy) const {
    godot::PackedFloat32Array arr;
    const auto& all_trees = _world.get_terrain_trees();

    if (cx >= 0 && cy >= 0) {
        const auto& indices = _world.get_trees_in_chunk((int32_t)cx, (int32_t)cy);
        arr.resize(indices.size() * 10);
        float* ptr = arr.ptrw();
        int64_t out_idx = 0;
        for (uint32_t idx : indices) {
            if (idx >= all_trees.size()) continue;
            const auto& t = all_trees[idx];
            ptr[out_idx + 0] = (float)t.x / 65536.0f;
            ptr[out_idx + 1] = (float)t.elevation / 65536.0f;
            ptr[out_idx + 2] = (float)t.z / 65536.0f;
            ptr[out_idx + 3] = (float)t.normal_x / 65536.0f;
            ptr[out_idx + 4] = (float)t.normal_y / 65536.0f;
            ptr[out_idx + 5] = (float)t.normal_z / 65536.0f;
            ptr[out_idx + 6] = (float)t.species;
            ptr[out_idx + 7] = (float)t.max_scale / 65536.0f;
            ptr[out_idx + 8] = (float)t.age_growth / 65536.0f;
            ptr[out_idx + 9] = (float)(t.seed & 0xFFFFFF);
            out_idx += 10;
        }
        if (out_idx < (int64_t)indices.size() * 10) {
            arr.resize(out_idx);
        }
    } else {
        arr.resize(all_trees.size() * 10);
        float* ptr = arr.ptrw();
        int64_t out_idx = 0;
        for (const auto& t : all_trees) {
            ptr[out_idx + 0] = (float)t.x / 65536.0f;
            ptr[out_idx + 1] = (float)t.elevation / 65536.0f;
            ptr[out_idx + 2] = (float)t.z / 65536.0f;
            ptr[out_idx + 3] = (float)t.normal_x / 65536.0f;
            ptr[out_idx + 4] = (float)t.normal_y / 65536.0f;
            ptr[out_idx + 5] = (float)t.normal_z / 65536.0f;
            ptr[out_idx + 6] = (float)t.species;
            ptr[out_idx + 7] = (float)t.max_scale / 65536.0f;
            ptr[out_idx + 8] = (float)t.age_growth / 65536.0f;
            ptr[out_idx + 9] = (float)(t.seed & 0xFFFFFF);
            out_idx += 10;
        }
    }
    return arr;
}

void SimBridge::fast_forward_chunk_trees(int64_t cx, int64_t cy, int64_t target_tick) {
    _world.fast_forward_chunk_trees((int32_t)cx, (int32_t)cy, (uint32_t)target_tick);
}

godot::PackedInt32Array SimBridge::get_chunk_tree_counts() const {
    godot::PackedInt32Array arr;
    int32_t chunk_w = _world.get_chunk_grid_w();
    int32_t chunk_h = _world.get_chunk_grid_h();
    arr.resize(chunk_w * chunk_h);
    for (int32_t cy = 0; cy < chunk_h; ++cy) {
        for (int32_t cx = 0; cx < chunk_w; ++cx) {
            arr[cy * chunk_w + cx] = static_cast<int32_t>(_world.get_trees_in_chunk(cx, cy).size());
        }
    }
    return arr;
}

godot::Vector2i SimBridge::get_chunk_grid_size() const {
    return godot::Vector2i(_world.get_chunk_grid_w(), _world.get_chunk_grid_h());
}

void SimBridge::set_aridity_k(double k) {
    _world.set_aridity_k(static_cast<int64_t>(std::max(0.0, k) * 65536.0));
}

double SimBridge::get_aridity_k() const {
    return static_cast<double>(_world.get_aridity_k()) / 65536.0;
}

godot::Dictionary SimBridge::get_hydrology_dag_stats() const {
    const auto& net = _world.get_parametric_rivers();
    godot::Dictionary d;
    d["reach_count"] = static_cast<int64_t>(net.reaches.size());
    d["lake_count"] = static_cast<int64_t>(net.lakes.size());
    d["q_outlet_dag"] = static_cast<double>(net.last_q_outlet_dag) / 65536.0;
    d["q_sink_dag"] = static_cast<double>(net.last_q_sink_dag) / 65536.0;
    d["q_evap_dag"] = static_cast<double>(net.last_q_evap_dag) / 65536.0;
    d["dag_cycles"] = static_cast<int64_t>(net.last_dag_cycles);
    d["dag_stalls"] = static_cast<int64_t>(net.last_dag_stalls);
    return d;
}

bool SimBridge::harvest_prop(const godot::Vector2 &world_pos, int64_t damage, double max_reach) {
    int64_t fx = static_cast<int64_t>(world_pos.x * 65536.0f);
    int64_t fz = static_cast<int64_t>(world_pos.y * 65536.0f);
    int64_t reach_fixed = (max_reach > 0.0) ? static_cast<int64_t>(max_reach * 65536.0) : 0;
    return _world.harvest_prop(fx, fz, static_cast<int32_t>(damage), reach_fixed);
}

godot::PackedFloat32Array SimBridge::get_prop_render_data(int64_t cx, int64_t cy) const {
    godot::PackedFloat32Array arr;
    const auto& indices = _world.get_props_in_chunk(static_cast<int32_t>(cx), static_cast<int32_t>(cy));
    const auto& all_props = _world.get_terrain_props();
    arr.resize(indices.size() * 10);
    float* ptr = arr.ptrw();
    int64_t out_idx = 0;
    for (uint32_t idx : indices) {
        if (idx >= all_props.size()) continue;
        const auto& p = all_props[idx];
        if (!p.is_alive()) continue;
        ptr[out_idx + 0] = static_cast<float>(p.x) / 65536.0f;
        ptr[out_idx + 1] = static_cast<float>(p.elevation) / 65536.0f;
        ptr[out_idx + 2] = static_cast<float>(p.z) / 65536.0f;
        ptr[out_idx + 3] = static_cast<float>(p.normal_x) / 65536.0f;
        ptr[out_idx + 4] = static_cast<float>(p.normal_y) / 65536.0f;
        ptr[out_idx + 5] = static_cast<float>(p.normal_z) / 65536.0f;
        ptr[out_idx + 6] = static_cast<float>(p.prop_type);
        ptr[out_idx + 7] = static_cast<float>(p.variant);
        ptr[out_idx + 8] = static_cast<float>(p.scale) / 65536.0f;
        ptr[out_idx + 9] = static_cast<float>(p.yaw) / 65536.0f;
        out_idx += 10;
    }
    if (out_idx < static_cast<int64_t>(indices.size() * 10)) {
        arr.resize(out_idx);
    }
    return arr;
}
