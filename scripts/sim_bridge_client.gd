extends Node
class_name SimBridgeClient

## Typed Godot-side facade over the C++ GDExtension `SimBridge` node.
## Provides 16.16 fixed-point conversion helpers, 1:1 C++ enum mirrors,
## and typed GDScript wrappers for all SimBridge subsystems.

const FIXED_ONE: int = 65536
const FIXED_HALF: int = 32768

enum PlayerTool {
	NONE = 0,
	AXE = 1,
	HOE = 2,
	WATERING_CAN = 3,
	SEED_BAG = 4,
	SICKLE = 5,
}

enum StructureType {
	NONE = 0,
	WELL = 1,
	PUMP = 2,
	CHANNEL = 3,
	SPRINKLER_SMALL = 4,
	SPRINKLER_PIVOT = 5,
	BRIDGE = 6,
	SOLAR_PANEL = 7,
	HYDRO_TURBINE = 8,
	BATTERY = 9,
	POWER_POLE = 10,
	FARMHOUSE = 11,
	FENCE = 12,
	CHEST = 13,
	WATER_CISTERN = 14,
	WIND_TURBINE = 15,
}

enum BotType {
	HUMANOID = 0,
	DRONE = 1,
	COMBINE = 2,
	IOT_NODE = 3,
}

enum BotJob {
	IDLE = 0,
	PLANT = 1,
	HARVEST = 2,
	WATER = 3,
}

enum WeatherState {
	CLEAR = 0,
	RAIN = 1,
	ACID_RAIN = 2,
	STORM = 3,
	FLOOD = 4,
}

enum VoxelBlock {
	AIR = 0,
	SEABED = 1,
	SAND = 2,
	GRASS = 3,
	FOREST = 4,
	DIRT = 5,
	ROCK = 6,
	SNOW = 7,
	RIVERBED = 8,
	ORE = 9,
	BEDROCK = 10,
	WOOD = 11,
	RAMP_NX = 12,
	RAMP_PX = 13,
	RAMP_NZ = 14,
	RAMP_PZ = 15,
}

var raw: SimBridge


func _init(existing_bridge: SimBridge = null) -> void:
	if existing_bridge != null:
		raw = existing_bridge
	else:
		raw = SimBridge.new()


func _ready() -> void:
	if raw != null and raw.get_parent() == null:
		add_child(raw)


# --- Fixed-Point Helpers ---

static func to_fixed(value: float) -> int:
	return int(round(value * float(FIXED_ONE)))


static func from_fixed(fixed_val: int) -> float:
	return float(fixed_val) / float(FIXED_ONE)


static func vec2_to_fixed(v: Vector2) -> Vector2i:
	return Vector2i(to_fixed(v.x), to_fixed(v.y))


static func fixed_to_vec2(v: Vector2i) -> Vector2:
	return Vector2(from_fixed(v.x), from_fixed(v.y))


# --- World Lifecycle & Determinism ---

func set_seed(seed_val: int) -> void:
	raw.set_seed(seed_val)


func set_config(params: Dictionary) -> void:
	raw.set_config(params)


func set_params(params: Dictionary) -> void:
	raw.set_params(params)


func get_config() -> Dictionary:
	return raw.get_config()


func set_tectonic_config(
	plates_min: int,
	plates_max: int,
	center_bias: int,
	continent_chance: int,
	vel_min: int = 50,
	vel_max: int = 300
) -> void:
	raw.set_tectonic_config(plates_min, plates_max, center_bias, continent_chance, vel_min, vel_max)


func generate_player_map(seed_val: int, width: int, height: int, cell_size_world: float = 2.0) -> void:
	raw.generate_player_map(seed_val, width, height, to_fixed(cell_size_world))


func generate_player_map_fixed(seed_val: int, width: int, height: int, cell_size_fixed: int) -> void:
	raw.generate_player_map(seed_val, width, height, cell_size_fixed)


func step(move: Vector2, aim: Vector2, actions: int = 0) -> void:
	raw.step(to_fixed(move.x), to_fixed(move.y), to_fixed(aim.x), to_fixed(aim.y), actions)


func step_fixed(move_x: int, move_y: int, aim_x: int, aim_y: int, actions: int = 0) -> void:
	raw.step(move_x, move_y, aim_x, aim_y, actions)


func current_tick() -> int:
	return raw.current_tick()


func get_state_hash() -> int:
	return raw.get_state_hash()


func take_snapshot() -> PackedByteArray:
	return raw.take_snapshot()


func restore_snapshot(data: PackedByteArray) -> void:
	raw.restore_snapshot(data)


# --- Entities & Items ---

func spawn_entity(type_id: int, pos: Vector2, radius: float = 0.5, health: int = 100, tags: int = 0) -> int:
	return raw.spawn_entity(type_id, to_fixed(pos.x), to_fixed(pos.y), to_fixed(radius), health, tags)


func spawn_entity_fixed(type_id: int, x: int, y: int, radius: int, health: int, tags: int = 0) -> int:
	return raw.spawn_entity(type_id, x, y, radius, health, tags)


func kill_entity(id: int) -> void:
	raw.kill_entity(id)


func clear_entities() -> void:
	raw.clear_entities()


func get_entity_state(id: int) -> Array[int]:
	return raw.get_entity_state(id)


func get_active_entities() -> Dictionary:
	return raw.get_active_entities()


func get_render_states() -> PackedFloat64Array:
	return raw.get_render_states()


func get_player_render_state(player_id: int = 0) -> PackedFloat64Array:
	return raw.get_player_render_state(player_id)


func equip_item(entity_id: int, slot: int, item_id: int) -> void:
	raw.equip_item(entity_id, slot, item_id)


func unequip_item(entity_id: int, slot: int) -> void:
	raw.unequip_item(entity_id, slot)


func generate_item(id: int) -> Dictionary:
	return raw.generate_item(id)


func get_last_dropped_item() -> int:
	return raw.get_last_dropped_item()


func get_last_generated_item() -> Dictionary:
	return raw.get_last_generated_item()


# --- Map, Terrain & Soil ---

func get_map_width() -> int:
	return raw.get_map_width()


func get_map_height() -> int:
	return raw.get_map_height()


func get_starter_spawn() -> Vector2i:
	return raw.get_starter_spawn()


func get_tile_info(x: int, y: int) -> Dictionary:
	return raw.get_tile_info(x, y)


func get_elevation() -> PackedInt32Array:
	return raw.get_elevation()


func get_biome() -> PackedByteArray:
	return raw.get_biome()


func get_surface_types() -> PackedByteArray:
	return raw.get_surface_types()


func get_surface_type_at(x: int, y: int) -> int:
	return raw.get_surface_type_at(x, y)


func get_mineral_types() -> PackedByteArray:
	return raw.get_mineral_types()


func get_chunk_tiers() -> PackedByteArray:
	return raw.get_chunk_tiers()


func get_soil_nitrogen() -> PackedInt64Array:
	return raw.get_soil_nitrogen()


func get_soil_phosphorus() -> PackedInt64Array:
	return raw.get_soil_phosphorus()


func get_soil_potassium() -> PackedInt64Array:
	return raw.get_soil_potassium()


func get_soil_calcium() -> PackedInt64Array:
	return raw.get_soil_calcium()


func get_soil_magnesium() -> PackedInt64Array:
	return raw.get_soil_magnesium()


func get_soil_sulfur() -> PackedInt64Array:
	return raw.get_soil_sulfur()


func get_soil_compactness() -> PackedInt64Array:
	return raw.get_soil_compactness()


func get_soil_moisture(x: int, y: int) -> float:
	return raw.get_soil_moisture(x, y)


func get_soil_moisture_fixed(x: int, y: int) -> int:
	return raw.get_soil_moisture_fixed(x, y)


func get_soil_compactness_at(x: int, y: int) -> float:
	return raw.get_soil_compactness_at(x, y)


func get_soil_compactness_fixed_at(x: int, y: int) -> int:
	return raw.get_soil_compactness_fixed_at(x, y)


# --- Farming ---

func till_soil(x: int, y: int) -> bool:
	return raw.till_soil(x, y)


func water_soil(x: int, y: int, amount: float = 30.0) -> bool:
	return raw.water_soil(x, y, amount)


func plant_crop(x: int, y: int, crop_type: int, prefix: int = 0, suffix: int = 0, implicit: int = 0) -> bool:
	return raw.plant_crop(x, y, crop_type, prefix, suffix, implicit)


func harvest_crop(x: int, y: int) -> bool:
	return raw.harvest_crop(x, y)


func is_crop_mature(x: int, y: int) -> bool:
	return raw.is_crop_mature(x, y)


func apply_fertilizer(x: int, y: int, n: int, p: int, k: int, ca: int, mg: int, s: int) -> void:
	raw.apply_fertilizer(x, y, n, p, k, ca, mg, s)


func get_tilled_tiles() -> PackedInt32Array:
	return raw.get_tilled_tiles()


func get_tilled_tiles_with_moisture() -> Array[Dictionary]:
	return raw.get_tilled_tiles_with_moisture()


func get_planted_crops() -> Array[Dictionary]:
	return raw.get_planted_crops()


func get_crop_types() -> PackedByteArray:
	return raw.get_crop_types()


func get_crop_prefixes() -> PackedByteArray:
	return raw.get_crop_prefixes()


func get_crop_suffixes() -> PackedByteArray:
	return raw.get_crop_suffixes()


func get_crop_implicits() -> PackedByteArray:
	return raw.get_crop_implicits()


func get_crop_growth() -> PackedInt64Array:
	return raw.get_crop_growth()


func get_crop_health() -> PackedInt64Array:
	return raw.get_crop_health()


# --- Structures & Power ---

func can_place_structure(x: int, y: int, structure_type: int) -> bool:
	return raw.can_place_structure(x, y, structure_type)


func try_place_structure(x: int, y: int, structure_type: int) -> bool:
	return raw.try_place_structure(x, y, structure_type)


func place_structure(x: int, y: int, structure_type: int) -> void:
	raw.place_structure(x, y, structure_type)


func remove_structure(x: int, y: int) -> bool:
	return raw.remove_structure(x, y)


func get_placed_structures() -> Array[Dictionary]:
	return raw.get_placed_structures()


func get_structure_types() -> PackedByteArray:
	return raw.get_structure_types()


func get_time_of_day() -> float:
	return raw.get_time_of_day()


func get_solar_irradiance() -> float:
	return raw.get_solar_irradiance()


func get_power_summary() -> Dictionary:
	return raw.get_power_summary()


# --- Hydrology, Rivers & Erosion ---

func get_water_table() -> PackedInt64Array:
	return raw.get_water_table()


func get_aquifers() -> PackedByteArray:
	return raw.get_aquifers()


func get_rivers() -> PackedByteArray:
	return raw.get_rivers()


func get_lakes() -> PackedByteArray:
	return raw.get_lakes()


func get_flow_targets() -> PackedInt32Array:
	return raw.get_flow_targets()


func get_water_pressures() -> PackedInt64Array:
	return raw.get_water_pressures()


func get_starter_pond_volume() -> int:
	return raw.get_starter_pond_volume()


func get_starter_pond_max() -> int:
	return raw.get_starter_pond_max()


func get_starter_pond_percent() -> float:
	return raw.get_starter_pond_percent()


func get_reservoir_volumes() -> PackedInt64Array:
	return raw.get_reservoir_volumes()


func get_river_count() -> int:
	return raw.get_river_count()


func get_river_water_levels() -> PackedInt64Array:
	return raw.get_river_water_levels()


func get_river_flow_rates() -> PackedInt64Array:
	return raw.get_river_flow_rates()


func get_river_max_rates() -> PackedInt64Array:
	return raw.get_river_max_rates()


func get_river_pump_rates() -> PackedInt64Array:
	return raw.get_river_pump_rates()


func get_river_pipe_info(index: int) -> Dictionary:
	return raw.get_river_pipe_info(index)


func get_hydrology_dag_stats() -> Dictionary:
	return raw.get_hydrology_dag_stats()


func get_nearest_river_sample(x: float, y: float) -> Dictionary:
	return raw.get_nearest_river_sample(x, y)


func get_parametric_river_reaches() -> Array[Dictionary]:
	return raw.get_parametric_river_reaches()


func get_estuary_mouths() -> Array[Dictionary]:
	return raw.get_estuary_mouths()


func get_river_flow_vector_at(x: float, y: float) -> Vector2:
	return raw.get_river_flow_vector_at(x, y)


func get_water_depth() -> PackedFloat32Array:
	return raw.get_water_depth()


func build_voxel_water_array_mesh(cell_size: float, elevation_scale: float, voxel_height: float = 1.0, chunk_size: int = 64) -> ArrayMesh:
	return raw.build_voxel_water_array_mesh(cell_size, elevation_scale, voxel_height, chunk_size)


func build_voxel_water_chunk_mesh(cx: int, cy: int, cell_size: float, elevation_scale: float, voxel_height: float = 1.0, chunk_size: int = 64) -> ArrayMesh:
	return raw.build_voxel_water_chunk_mesh(cx, cy, cell_size, elevation_scale, voxel_height, chunk_size)


func get_dirty_water_chunks() -> PackedInt32Array:
	return raw.get_dirty_water_chunks()


func clear_dirty_water_chunks() -> void:
	raw.clear_dirty_water_chunks()


func step_voxel_water(max_updates: int = 4096) -> bool:
	return raw.step_voxel_water(max_updates)


func place_voxel_water(gx: int, gy: int, is_source: bool = true) -> void:
	raw.place_voxel_water(gx, gy, is_source)


func remove_voxel_water(gx: int, gy: int) -> void:
	raw.remove_voxel_water(gx, gy)


func get_wave_cage_data(sea_level: float = 0.0) -> PackedFloat32Array:
	return raw.get_wave_cage_data(sea_level)


func set_apply_coastal_erosion(enable: bool) -> void:
	raw.set_apply_coastal_erosion(enable)


func get_apply_coastal_erosion() -> bool:
	return raw.get_apply_coastal_erosion()


func set_coastal_erosion_iterations(iterations: int) -> void:
	raw.set_coastal_erosion_iterations(iterations)


func get_coastal_erosion_iterations() -> int:
	return raw.get_coastal_erosion_iterations()


func set_coastal_erosion_strength(strength: float) -> void:
	raw.set_coastal_erosion_strength(strength)


func get_coastal_erosion_strength() -> float:
	return raw.get_coastal_erosion_strength()


func set_apply_droplet_erosion(enable: bool) -> void:
	raw.set_apply_droplet_erosion(enable)


func get_apply_droplet_erosion() -> bool:
	return raw.get_apply_droplet_erosion()


func set_droplet_count(count: int) -> void:
	raw.set_droplet_count(count)


func get_droplet_count() -> int:
	return raw.get_droplet_count()


func set_droplet_erosion_rate(rate: float) -> void:
	raw.set_droplet_erosion_rate(rate)


func get_droplet_erosion_rate() -> float:
	return raw.get_droplet_erosion_rate()


func set_droplet_deposition_rate(rate: float) -> void:
	raw.set_droplet_deposition_rate(rate)


func get_droplet_deposition_rate() -> float:
	return raw.get_droplet_deposition_rate()


func set_river_min_area(area: int) -> void:
	raw.set_river_min_area(area)


func get_river_min_area() -> int:
	return raw.get_river_min_area()


func set_river_width_multiplier(mult: float) -> void:
	raw.set_river_width_multiplier(mult)


func get_river_width_multiplier() -> float:
	return raw.get_river_width_multiplier()


func set_river_carve_depth(depth: float) -> void:
	raw.set_river_carve_depth(depth)


func get_river_carve_depth() -> float:
	return raw.get_river_carve_depth()


func set_aridity_k(k: float) -> void:
	raw.set_aridity_k(k)


func get_aridity_k() -> float:
	return raw.get_aridity_k()


# --- Tectonics & Terrain Mesh ---

func get_tectonic_sample(x: float, y: float) -> Dictionary:
	return raw.get_tectonic_sample(x, y)


func get_tectonic_nodes() -> Array[Dictionary]:
	return raw.get_tectonic_nodes()


func get_macro_edges() -> Array[Dictionary]:
	return raw.get_macro_edges()


func get_macro_plates() -> Array[Dictionary]:
	return raw.get_macro_plates()


func build_voxel_terrain_array_mesh(cell_size: float, elevation_scale: float, voxel_height: float = 1.0, chunk_size: int = 64) -> ArrayMesh:
	return raw.build_voxel_terrain_array_mesh(cell_size, elevation_scale, voxel_height, chunk_size)


func build_voxel_terrain_chunk_mesh(cx: int, cy: int, cell_size: float, elevation_scale: float, voxel_height: float = 1.0, chunk_size: int = 64) -> ArrayMesh:
	return raw.build_voxel_terrain_chunk_mesh(cx, cy, cell_size, elevation_scale, voxel_height, chunk_size)


func advance_to_dawn() -> void:
	raw.advance_to_dawn()


func get_voxel(gx: int, gy: int, gz: int) -> int:
	return raw.get_voxel(gx, gy, gz)


func set_voxel(gx: int, gy: int, gz: int, block_type: int) -> void:
	raw.set_voxel(gx, gy, gz, block_type)


func get_dirty_terrain_chunks() -> PackedInt32Array:
	return raw.get_dirty_terrain_chunks()


func clear_dirty_terrain_chunks() -> void:
	raw.clear_dirty_terrain_chunks()


func dig_voxel(gx: int, gy: int, gz: int) -> bool:
	return raw.dig_voxel(gx, gy, gz)


func place_voxel_from_inventory(gx: int, gy: int, gz: int, item_id: int) -> bool:
	return raw.place_voxel_from_inventory(gx, gy, gz, item_id)


func get_inventory() -> Array[Dictionary]:
	return raw.get_inventory()


func add_inventory_item(item_id: int, count: int = 1) -> bool:
	return raw.add_inventory_item(item_id, count)


func remove_inventory_item(item_id: int, count: int = 1) -> bool:
	return raw.remove_inventory_item(item_id, count)


func get_inventory_count(item_id: int) -> int:
	return raw.get_inventory_count(item_id)


func move_inventory_slot(from_slot: int, to_slot: int) -> bool:
	return raw.move_inventory_slot(from_slot, to_slot)


# --- Bots & IoT VM ---

func spawn_bot(bot_type: int, pos: Vector2) -> int:
	return raw.spawn_bot(bot_type, to_fixed(pos.x), to_fixed(pos.y))


func spawn_bot_fixed(bot_type: int, x: int, y: int) -> int:
	return raw.spawn_bot(bot_type, x, y)


func set_bot_job(bot_id: int, job: int, tx: int, ty: int, seed_type: int = 1) -> void:
	raw.set_bot_job(bot_id, job, tx, ty, seed_type)


func upload_bot_program(bot_id: int, opcodes: PackedInt64Array) -> void:
	raw.upload_bot_program(bot_id, opcodes)


func wire_bot_ports(bot_id: int, sx: int, sy: int, ax: int, ay: int) -> void:
	raw.wire_bot_ports(bot_id, sx, sy, ax, ay)


func get_bot_state(bot_id: int) -> Dictionary:
	return raw.get_bot_state(bot_id)


func get_all_bots() -> Array:
	return raw.get_all_bots()


func get_actuator_activated() -> PackedByteArray:
	return raw.get_actuator_activated()


# --- Weather & Environment ---

func get_weather_state() -> int:
	return raw.get_weather_state()


func get_weather_timer() -> int:
	return raw.get_weather_timer()


func get_co2_level() -> int:
	return raw.get_co2_level()


# --- Terrain Trees ---

func chop_tree(world_pos: Vector2, damage: int = 25, max_reach: float = 0.0) -> bool:
	return raw.chop_tree(world_pos, damage, max_reach)


func chop_tree_fixed(world_x: int, world_z: int, damage: int = 25, max_reach: int = 0) -> bool:
	return raw.chop_tree_fixed(world_x, world_z, damage, max_reach)


func get_tree_health(tree_id: int) -> int:
	return raw.get_tree_health(tree_id)


func is_tree_alive(tree_id: int) -> bool:
	return raw.is_tree_alive(tree_id)


func get_nearest_tree(world_pos: Vector2, max_reach: float = 0.0) -> Dictionary:
	return raw.get_nearest_tree(world_pos, max_reach)


func get_tree_count() -> int:
	return raw.get_tree_count()


func get_trees_in_chunk(cx: int, cy: int) -> Array[Dictionary]:
	return raw.get_trees_in_chunk(cx, cy)


func get_all_trees() -> Array[Dictionary]:
	return raw.get_all_trees()


func get_tree_render_data(cx: int = -1, cy: int = -1) -> PackedFloat32Array:
	return raw.get_tree_render_data(cx, cy)

func harvest_prop(world_pos: Vector2, damage: int = 25, max_reach: float = 0.0) -> bool:
	return raw.harvest_prop(world_pos, damage, max_reach)

func get_prop_render_data(cx: int, cy: int) -> PackedFloat32Array:
	return raw.get_prop_render_data(cx, cy)


func fast_forward_chunk_trees(cx: int, cy: int, target_tick: int) -> void:
	raw.fast_forward_chunk_trees(cx, cy, target_tick)


func get_chunk_tree_counts() -> PackedInt32Array:
	return raw.get_chunk_tree_counts()


func get_chunk_grid_size() -> Vector2i:
	return raw.get_chunk_grid_size()
