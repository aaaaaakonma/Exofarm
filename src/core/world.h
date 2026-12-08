#pragma once
#include "entity.h"
#include "item.h"
#include "input.h"
#include "ecs.h"
#include "rng.h"
#include "tile_registry.h"
#include "hydrology_graph.h"
#include "tectonic_heightmap.h"
#include "river_network.h"
#include "dem_erosion.h"
#include "world_types.h"
#include <functional>
#include <vector>
#include <deque>
#include <map>
#include <unordered_set>
#include <cstdint>
#include <memory>
#include <cstring>

class SimWorld {
public:
    SimWorld();
    
    void load_tile_registry(const std::string& path) { _tile_registry.load_from_file(path); }
    const TileRegistry& get_tile_registry() const { return _tile_registry; }


    void set_seed(uint64_t seed);
    void tick(const InputFrame &input);

    BisectSnapshot snapshot() const;
    void restore(const BisectSnapshot &snap);

    EntityID spawn_entity(EntityType type, int64_t x, int64_t y, int64_t radius, int32_t health, uint32_t tags = 0);

    void kill_entity(EntityID id);

    void equip_item(EntityID entity_id, int slot, uint64_t item_id);
    void unequip_item(EntityID entity_id, int slot);

    void generate_player_map(uint64_t seed, int64_t width, int64_t height, int64_t cell_size_fixed);

    void clear_entities();

    uint32_t current_tick() const { return _tick; }

    const ChaosState& get_chaos() const { return _entities.get_chaos(); }
    ChaosState& get_chaos_mut() { return _entities.get_chaos(); }

    bool has_entity(EntityID id) const;
    uint32_t get_dense_idx(EntityID id) const;
    void sync_node_aabb(uint32_t idx) { _sync_node_aabb(idx); }
    void _sync_node_aabb(uint32_t idx);

    const EntityStats& get_stats(EntityID id) const;
    EntityStats& get_stats_mut(EntityID id);

    const Equipment& get_equipment(EntityID id) const;
    Equipment& get_equipment_mut(EntityID id);

    uint64_t get_state_hash() const;

    // --- Water Table & Aquifers ---
    void set_map_dimensions(int32_t width, int32_t height, int64_t cell_size_fixed = 64 * 65536) {
        _map_width = width;
        _map_height = height;
        _cell_size_fixed = cell_size_fixed;

        size_t total_cells = (size_t)width * height;
        _crop_type.assign(total_cells, 0);
        _crop_growth.assign(total_cells, 0);
        _crop_health.assign(total_cells, 0);
        _crop_prefix.assign(total_cells, 0);
        _crop_suffix.assign(total_cells, 0);
        _crop_implicit.assign(total_cells, 0);
        _soil_nitrogen.assign(total_cells, 0);
        _soil_phosphorus.assign(total_cells, 0);
        _soil_potassium.assign(total_cells, 0);
        _soil_calcium.assign(total_cells, 0);
        _soil_magnesium.assign(total_cells, 0);
        _soil_sulfur.assign(total_cells, 0);
        _soil_compactness.assign(total_cells, 0);
        _water_table.assign(total_cells, 0);
        _aquifers.assign(total_cells, 0);
        _rivers.assign(total_cells, 0);
        _flow_targets.assign(total_cells, -1);
        _water_depth.assign(total_cells, 0);
        _water_surface.assign(total_cells, 0);
        _water_sdf.assign(total_cells, 0);
        _water_flux.assign(total_cells, 0);
        _water_flow_x.assign(total_cells, 0);
        _water_flow_y.assign(total_cells, 0);
        _water_sediment.assign(total_cells, 0);
        _lakes.assign(total_cells, 0);
        _structure_type.assign(total_cells, 0);
        _water_pressure.assign(total_cells, 0);
        _water_stored.assign(total_cells, 0);
        _actuator_activated.assign(total_cells, 0);
        _power_grid_id.assign(total_cells, -1);
        _power_generated.assign(total_cells, 0);
        _power_consumed.assign(total_cells, 0);
        _power_stored.assign(total_cells, 0);
        _tile_powered.assign(total_cells, 0);
        _placed_structures.clear();
        _time_of_day = 22938; // ~0.35 * ONE (08:24 AM)
        _total_power_gen = 0;
        _total_power_demand = 0;
        _total_power_stored = 0;
        _total_power_capacity = 0;
        _solar_power_gen = 0;
        _hydro_power_gen = 0;
        _wind_power_gen = 0;
        _elevation.assign(total_cells, 0);
        _biome.assign(total_cells, 0);
        _surface_type.assign(total_cells, 0);
        _mineral_type.assign(total_cells, 0);
        int32_t chunk_w = (width + CHUNK_SIZE - 1) / CHUNK_SIZE;
        int32_t chunk_h = (height + CHUNK_SIZE - 1) / CHUNK_SIZE;
        if (chunk_w > 0 && chunk_h > 0) {
            _chunk_tiers.assign((size_t)chunk_w * chunk_h, TIER_FROZEN);
        } else {
            _chunk_tiers.clear();
        }
        _planted_tile_indices.clear();
        _terrain_trees.clear();
        _chunk_trees.clear();
        _terrain_props.clear();
        _chunk_props.clear();
        _voxel_water_level.assign(total_cells, 0);
        _voxel_water_y.assign(total_cells, 0);
        _voxel_water_source.assign(total_cells, 0);
        _voxel_water_vol.assign(total_cells, 0);
        _voxel_water_rest_vol.assign(total_cells, 0);
        _voxel_water_ground_y.assign(total_cells, 0);
        _voxel_water_queued.assign(total_cells, 0);
        _voxel_water_active.clear();
        int32_t w_chunks = (width + VOXEL_WATER_CHUNK_SIZE - 1) / VOXEL_WATER_CHUNK_SIZE;
        int32_t h_chunks = (height + VOXEL_WATER_CHUNK_SIZE - 1) / VOXEL_WATER_CHUNK_SIZE;
        _voxel_water_dirty_chunks.assign((w_chunks > 0 && h_chunks > 0) ? (size_t)w_chunks * h_chunks : 0, 0);
        _voxel_overrides.clear();
        _voxel_chunk_has_overrides.assign((w_chunks > 0 && h_chunks > 0) ? (size_t)w_chunks * h_chunks : 0, 0);
        _voxel_terrain_dirty_chunks.assign((w_chunks > 0 && h_chunks > 0) ? (size_t)w_chunks * h_chunks : 0, 0);
        _player_inventory = Inventory{};
    }
    void set_water_table(const std::vector<int32_t>& wt) { _water_table = wt; }
    void set_aquifers(const std::vector<uint8_t>& aq) { _aquifers = aq; }
    void set_rivers(const std::vector<uint8_t>& r) { _rivers = r; }
    void set_flow_targets(const std::vector<int32_t>& ft) { _flow_targets = ft; }
    void set_lakes(const std::vector<uint8_t>& l) { _lakes = l; }
    void set_structure_type(const std::vector<uint8_t>& st) {
        _structure_type = st;
        _placed_structures.clear();
        for (size_t i = 0; i < _structure_type.size(); ++i) {
            if (_structure_type[i] != 0) _placed_structures.push_back(static_cast<int32_t>(i));
        }
    }
    void set_water_pressure(const std::vector<int32_t>& wp) { _water_pressure = wp; }
    void set_actuator_activated(const std::vector<uint8_t>& aa) { _actuator_activated = aa; }
    void set_weather_state(uint8_t ws) { _weather_state = ws; }
    uint8_t get_weather_state() const { return _weather_state; }
    void set_weather_timer(int32_t t) { _weather_timer = t; }
    int32_t get_weather_timer() const { return _weather_timer; }
    void set_co2_level(int32_t co2) { _co2_level = co2; }
    int32_t get_co2_level() const { return _co2_level; }
    void set_elevation(const std::vector<int32_t>& el) { _elevation = el; }
    void set_biome(const std::vector<uint8_t>& b) { _biome = b; }
    void set_surface_type(const std::vector<uint8_t>& s) { _surface_type = s; }
    void set_mineral_type(const std::vector<uint8_t>& m) { _mineral_type = m; }
    void set_starter_spawn(int32_t x, int32_t y) { _starter_spawn_x = x; _starter_spawn_y = y; }
    void set_starter_pond(int64_t cur, int64_t max) { _starter_pond_volume = cur; _starter_pond_max = max; }
    void set_chunk_tiers(const std::vector<uint8_t>& t) { _chunk_tiers = t; }
    void set_soil_nitrogen(const std::vector<int32_t>& n) { _soil_nitrogen = n; }
    void set_soil_phosphorus(const std::vector<int32_t>& p) { _soil_phosphorus = p; }
    void set_soil_potassium(const std::vector<int32_t>& k) { _soil_potassium = k; }
    void set_soil_calcium(const std::vector<int32_t>& ca) { _soil_calcium = ca; }
    void set_soil_magnesium(const std::vector<int32_t>& mg) { _soil_magnesium = mg; }
    void set_soil_sulfur(const std::vector<int32_t>& s) { _soil_sulfur = s; }
    void set_soil_compactness(const std::vector<int32_t>& c) { _soil_compactness = c; }
    void set_crop_type(const std::vector<uint8_t>& v) { _crop_type = v; }
    void set_crop_growth(const std::vector<int32_t>& v) { _crop_growth = v; }
    void set_crop_health(const std::vector<int32_t>& v) { _crop_health = v; }
    void set_crop_prefix(const std::vector<uint8_t>& v) { _crop_prefix = v; }
    void set_crop_suffix(const std::vector<uint8_t>& v) { _crop_suffix = v; }
    void set_crop_implicit(const std::vector<uint8_t>& v) { _crop_implicit = v; }
    void set_planted_tile_indices(const std::vector<int32_t>& v) { _planted_tile_indices = v; }

    int32_t get_map_width() const { return _map_width; }
    int32_t get_map_height() const { return _map_height; }
    int64_t get_cell_size_fixed() const { return _cell_size_fixed; }
    const std::vector<int32_t>& get_water_table() const { return _water_table; }
    const std::vector<uint8_t>& get_aquifers() const { return _aquifers; }
    const std::vector<uint8_t>& get_rivers() const { return _rivers; }
    const std::vector<int32_t>& get_water_depth() const { return _water_depth; }
    std::vector<int32_t>& get_water_depth_mut() { return _water_depth; }
    void set_water_depth(const std::vector<int32_t>& wd) { _water_depth = wd; }
    const std::vector<int32_t>& get_water_surface() const { return _water_surface; }
    const std::vector<int32_t>& get_water_sdf() const { return _water_sdf; }
    const std::vector<int64_t>& get_water_flux() const { return _water_flux; }
    const std::vector<int32_t>& get_water_flow_x() const { return _water_flow_x; }
    const std::vector<int32_t>& get_water_flow_y() const { return _water_flow_y; }
    const std::vector<int32_t>& get_water_sediment() const { return _water_sediment; }
    const std::vector<int32_t>& get_flow_targets() const { return _flow_targets; }
    const std::vector<uint8_t>& get_lakes() const { return _lakes; }
    const std::vector<uint8_t>& get_structure_type() const { return _structure_type; }
    const std::vector<int32_t>& get_water_pressure() const { return _water_pressure; }
    const std::vector<uint8_t>& get_actuator_activated() const { return _actuator_activated; }
    const std::vector<int32_t>& get_elevation() const { return _elevation; }
    const std::vector<uint8_t>& get_biome() const { return _biome; }
    const std::vector<uint8_t>& get_surface_type() const { return _surface_type; }
    std::vector<uint8_t>& get_surface_type_mut() { return _surface_type; }
    const std::vector<uint8_t>& get_mineral_type() const { return _mineral_type; }
    int32_t get_starter_spawn_x() const { return _starter_spawn_x; }
    int32_t get_starter_spawn_y() const { return _starter_spawn_y; }
    int64_t get_starter_pond_volume() const { return _starter_pond_volume; }
    int64_t get_starter_pond_max() const { return _starter_pond_max; }
    void set_hydraulic_graph(const Hydrology::HydraulicGraph& hg) { _hydraulic_graph = hg; }
    const Hydrology::HydraulicGraph& get_hydraulic_graph() const { return _hydraulic_graph; }
    Hydrology::HydraulicGraph& get_hydraulic_graph_mut() { return _hydraulic_graph; }
    const std::vector<uint8_t>& get_chunk_tiers() const { return _chunk_tiers; }
    const std::vector<int32_t>& get_soil_nitrogen() const { return _soil_nitrogen; }
    const std::vector<int32_t>& get_soil_phosphorus() const { return _soil_phosphorus; }
    const std::vector<int32_t>& get_soil_potassium() const { return _soil_potassium; }
    const std::vector<int32_t>& get_soil_calcium() const { return _soil_calcium; }
    const std::vector<int32_t>& get_soil_magnesium() const { return _soil_magnesium; }
    const std::vector<int32_t>& get_soil_sulfur() const { return _soil_sulfur; }
    const std::vector<int32_t>& get_soil_compactness() const { return _soil_compactness; }
    const std::vector<uint8_t>& get_crop_type() const { return _crop_type; }
    const std::vector<int32_t>& get_crop_growth() const { return _crop_growth; }
    const std::vector<int32_t>& get_crop_health() const { return _crop_health; }
    const std::vector<uint8_t>& get_crop_prefix() const { return _crop_prefix; }
    const std::vector<uint8_t>& get_crop_suffix() const { return _crop_suffix; }
    const std::vector<uint8_t>& get_crop_implicit() const { return _crop_implicit; }
    const std::vector<int32_t>& get_planted_tile_indices() const { return _planted_tile_indices; }
    const Tectonics::ContinuousTectonicHeightmap& get_tectonic_heightmap() const { return _tectonic_heightmap; }
    Tectonics::ContinuousTectonicHeightmap& get_tectonic_heightmap_mut() { return _tectonic_heightmap; }
    const Tectonics::ContinuousTectonicHeightmap::Config& get_tectonic_config() const { return _tectonic_config; }
    Tectonics::ContinuousTectonicHeightmap::Config& get_tectonic_config_mut() { return _tectonic_config; }
    void set_tectonic_config(const Tectonics::ContinuousTectonicHeightmap::Config& cfg) { _tectonic_config = cfg; }

    void set_apply_erosion(bool enable) { _apply_erosion = enable; }
    bool get_apply_erosion() const { return _apply_erosion; }
    void set_apply_coastal_erosion(bool enable) { _apply_coastal_erosion = enable; }
    bool get_apply_coastal_erosion() const { return _apply_coastal_erosion; }
    void set_coastal_erosion_iterations(int32_t iters) { _coastal_erosion_iterations = iters; }
    int32_t get_coastal_erosion_iterations() const { return _coastal_erosion_iterations; }
    void set_coastal_erosion_strength(int64_t strength) { _coastal_erosion_strength = strength; }
    int64_t get_coastal_erosion_strength() const { return _coastal_erosion_strength; }

    void set_apply_droplet_erosion(bool enable) { _apply_droplet_erosion = enable; }
    bool get_apply_droplet_erosion() const { return _apply_droplet_erosion; }
    void set_droplet_config(const Erosion::DropletErosionConfig& cfg) { _droplet_config = cfg; }
    const Erosion::DropletErosionConfig& get_droplet_config() const { return _droplet_config; }
    Erosion::DropletErosionConfig& get_droplet_config_mut() { return _droplet_config; }

    void set_river_min_area(int32_t a) { _river_min_area = a; }
    int32_t get_river_min_area() const { return _river_min_area; }
    void set_river_carve_depth(int64_t d) { _river_carve_depth = d; }
    int64_t get_river_carve_depth() const { return _river_carve_depth; }
    void set_river_width_multiplier(int64_t m) { _river_width_multiplier = m; }
    int64_t get_river_width_multiplier() const { return _river_width_multiplier; }
    void set_aridity_k(int64_t k) { _aridity_k = std::max<int64_t>(0, k); }
    int64_t get_aridity_k() const { return _aridity_k; }

    using ErosionHookFn = std::function<bool(
        std::vector<int32_t>&, int32_t, int32_t, int64_t,
        const Erosion::StagedErosionConfig&, std::vector<int32_t>*
    )>;
    void set_erosion_hook(ErosionHookFn fn) { _erosion_hook = std::move(fn); }

    using OrogenyHookFn = std::function<bool(
        const Tectonics::ContinuousTectonicHeightmap&, int32_t, int32_t, int64_t,
        std::vector<int32_t>&, std::vector<Tectonics::TectonicSample>*
    )>;
    void set_orogeny_hook(OrogenyHookFn fn) { _orogeny_hook = std::move(fn); }

    const Hydrology::ParameterizedRiverNetwork& get_parametric_rivers() const { return _parametric_rivers; }
    Hydrology::ParameterizedRiverNetwork& get_parametric_rivers_mut() { return _parametric_rivers; }

    // --- Dynamic Volume-Conserving Voxel Water ---
    static constexpr int32_t VOXEL_WATER_CHUNK_SIZE = 64;
    static constexpr uint32_t VOXEL_WATER_TICK_INTERVAL = 4;
    void carve_voxel_hydro_channels(int64_t elevation_scale_fixed = 26214, int64_t voxel_height_fixed = 65536);
    void init_voxel_water(int64_t elevation_scale_fixed = 26214, int64_t voxel_height_fixed = 65536);
    bool tick_voxel_water(int32_t max_updates = 4096);
    void place_voxel_water(int32_t gx, int32_t gy, bool is_source = true);
    void remove_voxel_water(int32_t gx, int32_t gy);
    const std::vector<uint8_t>& get_voxel_water_level() const { return _voxel_water_level; }
    const std::vector<int32_t>& get_voxel_water_y() const { return _voxel_water_y; }
    const std::vector<uint8_t>& get_voxel_water_source() const { return _voxel_water_source; }
    const std::vector<int32_t>& get_voxel_water_vol() const { return _voxel_water_vol; }
    const std::vector<int32_t>& get_voxel_water_rest_vol() const { return _voxel_water_rest_vol; }
    const std::vector<uint8_t>& get_voxel_water_dirty_chunks() const { return _voxel_water_dirty_chunks; }
    void clear_voxel_water_dirty_chunks() { std::fill(_voxel_water_dirty_chunks.begin(), _voxel_water_dirty_chunks.end(), 0); }

    // --- 3D Non-Surface Voxels (Subsurface Strata, Caves, Overhangs & Edits) ---
    static constexpr int32_t VOXEL_MIN_Z = -64;
    uint8_t get_voxel(int32_t gx, int32_t gy, int32_t gz) const;
    void set_voxel(int32_t gx, int32_t gy, int32_t gz, uint8_t block_type);
    int32_t get_voxel_ground_y(int32_t gx, int32_t gy) const;
    bool has_voxel_overrides() const { return !_voxel_overrides.empty(); }
    const std::map<uint64_t, uint8_t>& get_voxel_overrides() const { return _voxel_overrides; }
    const std::vector<uint8_t>& get_voxel_chunk_has_overrides() const { return _voxel_chunk_has_overrides; }
    const std::vector<uint8_t>& get_voxel_terrain_dirty_chunks() const { return _voxel_terrain_dirty_chunks; }
    void clear_voxel_terrain_dirty_chunks() { std::fill(_voxel_terrain_dirty_chunks.begin(), _voxel_terrain_dirty_chunks.end(), 0); }
    bool is_voxel_column_passable(int32_t gx, int32_t gy, int64_t cur_elev_fixed, int64_t max_climb_fixed) const;
    bool dig_voxel(int32_t gx, int32_t gy, int32_t gz);
    bool place_voxel_from_inventory(int32_t gx, int32_t gy, int32_t gz, uint64_t item_id);

    // --- Deterministic Player Inventory & Item Pickup ---
    bool add_inventory_item(uint64_t item_id, uint32_t count = 1);
    bool remove_inventory_item(uint64_t item_id, uint32_t count = 1);
    uint32_t get_inventory_count(uint64_t item_id) const;
    bool move_inventory_slot(int32_t from_slot, int32_t to_slot);
    void pickup_nearby_items();
    const Inventory& get_player_inventory() const { return _player_inventory; }

    // --- Chunked Trees & Procedural Vegetation ---
    void generate_vegetation(uint64_t seed, int32_t w, int32_t h, int64_t cell_size_fixed);
    void fast_forward_chunk_trees(int32_t cx, int32_t cy, uint32_t target_tick);
    const std::vector<TerrainTree>& get_terrain_trees() const { return _terrain_trees; }
    void set_terrain_trees(const std::vector<TerrainTree>& trees);
    void add_terrain_tree(const TerrainTree& tree);
    const std::vector<uint32_t>& get_trees_in_chunk(int32_t cx, int32_t cy) const;
    size_t get_tree_count() const { return _terrain_trees.size(); }

    // --- Chunked Rocks & Bushes (TerrainProps) ---
    const std::vector<TerrainProp>& get_terrain_props() const { return _terrain_props; }
    const std::vector<uint32_t>& get_props_in_chunk(int32_t cx, int32_t cy) const;
    size_t get_prop_count() const { return _terrain_props.size(); }
    bool harvest_prop(int64_t world_x, int64_t world_z, int32_t damage = 25, int64_t max_reach = 0);
    int32_t get_chunk_grid_w() const { return (_map_width + CHUNK_SIZE - 1) / CHUNK_SIZE; }
    int32_t get_chunk_grid_h() const { return (_map_height + CHUNK_SIZE - 1) / CHUNK_SIZE; }


    static std::vector<uint8_t> serialize_snapshot(const BisectSnapshot &snap);
    static const uint8_t*       deserialize_snapshot(BisectSnapshot &snap, const uint8_t *ptr, size_t total_size = 0);

    static constexpr int64_t ACTIVATION_RADIUS = 500 * 65536; // 500 units (Aggro 400 + Buffer 100)

    SplitMix64 get_rng_shotgun() const { return _rng_shotgun; }
    SplitMix64 get_rng_tornado() const { return _rng_tornado; }
    SplitMix64 get_rng_crit() const { return _rng_crit; }

    std::vector<EntityStats>& get_stats_array() { return _entities.get_heavy_stats(); }
    const std::vector<EntityStats>& get_stats_array() const { return _entities.get_heavy_stats(); }

    public:
    static constexpr int32_t CHUNK_SIZE = 16;
    static constexpr uint8_t TIER_ACTIVE = 0;
    static constexpr uint8_t TIER_SLOW = 1;
    static constexpr uint8_t TIER_FROZEN = 2;
    static constexpr int32_t DAY_LENGTH_TICKS = 32768; // ~9.1 minutes per 24h cycle at 60Hz
    static constexpr int32_t BATTERY_CAPACITY = 3600 * ONE;
    static constexpr int32_t CISTERN_CAPACITY = 100 * ONE;
    void update_chunk_tiers();
    void tick_environment();
    void tick_power(bool advance_batteries = true);
    void tick_crops();

    // --- Solar & Power Queries ---
    int32_t get_time_of_day() const { return _time_of_day; }
    void set_time_of_day(int32_t t) { _time_of_day = ((t % ONE) + ONE) % ONE; }
    void advance_to_dawn();
    int32_t get_solar_irradiance() const;
    int64_t get_total_power_gen() const { return _total_power_gen; }
    int64_t get_total_power_demand() const { return _total_power_demand; }
    int64_t get_total_power_stored() const { return _total_power_stored; }
    int64_t get_total_power_capacity() const { return _total_power_capacity; }
    int64_t get_solar_power_gen() const { return _solar_power_gen; }
    int64_t get_hydro_power_gen() const { return _hydro_power_gen; }
    int64_t get_wind_power_gen() const { return _wind_power_gen; }
    const std::vector<int32_t>& get_water_stored() const { return _water_stored; }
    const std::vector<int32_t>& get_power_grid_id() const { return _power_grid_id; }
    const std::vector<int32_t>& get_power_generated() const { return _power_generated; }
    const std::vector<int32_t>& get_power_consumed() const { return _power_consumed; }
    const std::vector<int32_t>& get_power_stored() const { return _power_stored; }
    const std::vector<uint8_t>& get_tile_powered() const { return _tile_powered; }
    const std::vector<int32_t>& get_placed_structures() const { return _placed_structures; }

    // --- Wood Chopping & Tree Interactions ---
    bool chop_tree(int64_t world_x, int64_t world_z, int32_t damage = 25, int64_t max_reach = 0);
    int32_t get_tree_health(uint32_t tree_id) const;
    bool is_tree_alive(uint32_t tree_id) const;
    const TerrainTree* get_tree_by_id(uint32_t tree_id) const;
    const TerrainTree* get_nearest_tree(int64_t world_x, int64_t world_z, int64_t max_reach = 0) const;

    // --- Farming Pipeline ---
    bool till_soil(int32_t x, int32_t y);
    bool water_soil(int32_t x, int32_t y, int64_t amount = 30 * ONE);
    bool plant_crop(int32_t x, int32_t y, uint8_t crop_type, uint8_t prefix = 0, uint8_t suffix = 0, uint8_t implicit = 0);
    bool harvest_crop(int32_t x, int32_t y);
    bool is_crop_mature(int32_t x, int32_t y) const;
    int32_t get_soil_moisture(int32_t x, int32_t y) const;
    int32_t get_soil_compactness(int32_t x, int32_t y) const;

    // --- Drops & Item Queries ---
    EntityID get_last_dropped_item() const { return _last_dropped_item; }
    const ItemData& get_last_generated_item() const { return _last_generated_item; }
    void apply_fertilizer(int32_t x, int32_t y, int64_t n, int64_t p, int64_t k, int64_t ca, int64_t mg, int64_t s);
    void damage_crop(int32_t idx, int32_t amount);
    
    bool can_place_structure(int32_t x, int32_t y, uint8_t structure_type) const;
    bool try_place_structure(int32_t x, int32_t y, uint8_t structure_type);
    void place_structure(int32_t x, int32_t y, uint8_t structure_type);
    void remove_structure(int32_t x, int32_t y);
    bool has_alive_tree_at(int32_t x, int32_t y) const;

    EntityID spawn_bot(uint8_t bot_type, int64_t x, int64_t y);
    void set_bot_job(EntityID bot_id, uint8_t job, int32_t tx, int32_t ty, uint8_t seed_type);
    void upload_bot_program(EntityID bot_id, const std::vector<uint16_t>& opcodes);
    void wire_bot_ports(EntityID bot_id, int32_t sx, int32_t sy, int32_t ax, int32_t ay);
    const std::vector<BotState>& get_bot_states() const { return _bot_states; }
    void set_bot_states(const std::vector<BotState>& s) { _bot_states = s; }

    private:
    void tick_movement(const InputFrame &input, int64_t px, int64_t py, bool player_found);
    void tick_collision(int64_t px, int64_t py, bool player_found, int64_t act_sq);
    void tick_cleanup();
    void recalculate_stats(EntityID id);
    void _do_equip(EntityID entity_id, int slot, uint64_t item_id);
    void _do_place_structure(int32_t x, int32_t y, uint8_t structure_type);
    void _do_remove_structure(int32_t x, int32_t y);
    void _do_spawn_bot(EntityID bot_id, uint8_t bot_type, int64_t x, int64_t y);
    void _do_set_bot_job(EntityID bot_id, uint8_t job, int32_t tx, int32_t ty, uint8_t seed_type);
    void _do_upload_bot_program(EntityID bot_id, const uint16_t* opcodes, uint16_t size);
    void _do_wire_bot_ports(EntityID bot_id, int32_t sx, int32_t sy, int32_t ax, int32_t ay);
    void tick_bots();

    // ---- SYSTEMS ----
    EntityContainer _entities;

    int32_t _last_player_cx = -999;
    int32_t _last_player_cy = -999;

    // ---- DATA ----
    std::vector<EntityID> _entity_recycle_bin; // IDs available for reuse
    
    TileRegistry _tile_registry;

    uint64_t _shotgun_seed = 0;
    uint64_t _tornado_seed = 0;
    uint64_t _crit_seed = 0;

    SplitMix64 _rng_shotgun;
    SplitMix64 _rng_tornado;
    SplitMix64 _rng_crit;

    uint32_t             _tick          = 0;
    EntityID             _next_id       = 1;

    // Map properties for farming game
    int32_t              _map_width     = 0;
    int32_t              _map_height    = 0;
    int64_t              _cell_size_fixed = 0;
    std::vector<int32_t> _water_table;
    std::vector<uint8_t> _aquifers;
    std::vector<uint8_t> _rivers;
    std::vector<int32_t> _flow_targets;
    std::vector<uint8_t> _lakes;
    std::vector<uint8_t> _structure_type;
    std::vector<int32_t> _water_pressure;
    std::vector<int32_t> _water_stored;
    std::vector<uint8_t> _actuator_activated;
    std::vector<int32_t> _power_grid_id;
    std::vector<int32_t> _power_generated;
    std::vector<int32_t> _power_consumed;
    std::vector<int32_t> _power_stored;
    std::vector<uint8_t> _tile_powered;
    std::vector<int32_t> _placed_structures;
    int32_t              _time_of_day = 22938; // ~0.35 * ONE (08:24 AM)
    int64_t              _total_power_gen = 0;
    int64_t              _total_power_demand = 0;
    int64_t              _total_power_stored = 0;
    int64_t              _total_power_capacity = 0;
    int64_t              _solar_power_gen = 0;
    int64_t              _hydro_power_gen = 0;
    int64_t              _wind_power_gen = 0;
    std::vector<BotState> _bot_states;
    std::vector<uint8_t> _chunk_tiers;
    std::vector<int32_t> _soil_nitrogen;
    std::vector<int32_t> _soil_phosphorus;
    std::vector<int32_t> _soil_potassium;
    std::vector<int32_t> _soil_calcium;
    std::vector<int32_t> _soil_magnesium;
    std::vector<int32_t> _soil_sulfur;
    std::vector<int32_t> _soil_compactness;
    std::vector<uint8_t> _crop_type;
    std::vector<int32_t> _crop_growth;
    std::vector<int32_t> _crop_health;
    std::vector<uint8_t> _crop_prefix;
    std::vector<uint8_t> _crop_suffix;
    std::vector<uint8_t> _crop_implicit;
    std::vector<int32_t> _planted_tile_indices;
    
    uint8_t              _weather_state = 0;
    int32_t              _weather_timer = 0;
    int32_t              _co2_level     = 300 * 65536; // 300 ppm

    std::vector<int32_t> _elevation;
    std::vector<uint8_t> _biome;
    std::vector<uint8_t> _surface_type;
    std::vector<uint8_t> _mineral_type;
    int32_t              _starter_spawn_x = 0;
    int32_t              _starter_spawn_y = 0;
    int64_t              _starter_pond_volume = 0;
    int64_t              _starter_pond_max = 0;
    Hydrology::HydraulicGraph _hydraulic_graph;
    Tectonics::ContinuousTectonicHeightmap _tectonic_heightmap;
    Tectonics::ContinuousTectonicHeightmap::Config _tectonic_config;

    Hydrology::ParameterizedRiverNetwork _parametric_rivers;
    bool _apply_erosion = true;
    bool _apply_coastal_erosion = true;
    int32_t _coastal_erosion_iterations = 3;
    int64_t _coastal_erosion_strength = 98304; // 1.5 * ONE

    bool _apply_droplet_erosion = true;
    Erosion::DropletErosionConfig _droplet_config;
    int32_t _river_min_area = 40;
    int64_t _river_carve_depth = (9 * ONE) / 2; // 4.5m
    int64_t _river_width_multiplier = ONE; // 1.0
    int64_t _aridity_k = ONE / 6;          // ~0.167 E/P aridity factor so rivers retain discharge to the sea

    std::vector<int32_t> _water_depth;
    std::vector<int32_t> _water_surface;
    std::vector<int32_t> _water_sdf;
    std::vector<int32_t> _water_sediment;
    std::vector<int32_t> _water_flow_x;
    std::vector<int32_t> _water_flow_y;
    std::vector<int64_t> _water_flux;
    ErosionHookFn _erosion_hook;
    OrogenyHookFn _orogeny_hook;

    std::vector<TerrainTree> _terrain_trees;
    std::vector<std::vector<uint32_t>> _chunk_trees;
    static const std::vector<uint32_t> _empty_chunk_trees;

    std::vector<TerrainProp> _terrain_props;
    std::vector<std::vector<uint32_t>> _chunk_props;

    // Dynamic volume-conserving voxel water state
    std::vector<uint8_t> _voxel_water_level;
    std::vector<int32_t> _voxel_water_y;
    std::vector<uint8_t> _voxel_water_source;
    std::vector<int32_t> _voxel_water_vol;
    std::vector<int32_t> _voxel_water_rest_vol;
    std::vector<int32_t> _voxel_water_ground_y;
    std::vector<uint8_t> _voxel_water_queued;
    std::deque<size_t>   _voxel_water_active;
    std::vector<uint8_t> _voxel_water_dirty_chunks;
    std::map<uint64_t, uint8_t> _voxel_overrides;
    std::vector<uint8_t> _voxel_chunk_has_overrides;
    std::vector<uint8_t> _voxel_terrain_dirty_chunks;
    Inventory _player_inventory{};
    int64_t              _voxel_elev_scale_fixed = 26214;
    int64_t              _voxel_height_fixed     = 65536;

    EntityID _last_dropped_item = 0;
    ItemData _last_generated_item{};
};
