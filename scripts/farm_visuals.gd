extends Node3D
class_name FarmVisuals

# ----------------------------------------------------------------------
# ExoFarm: 3D Procedural Visuals for Tilled Soil, Crops, Structures,
# Animated Sprinklers, Hydro Turbines, Solar Panels, Batteries & Power Grid
# ----------------------------------------------------------------------

const VoxelBlockMaterialsScript = preload("res://scripts/voxel_block_materials.gd")

const SOLAR_LEVEL_COUNT: int = 5
const BATTERY_LEVEL_COUNT: int = 9

var cell_size: float = 2.0
var map_width: int = 512
var map_height: int = 512
var elevation_scale: float = 0.4

## Optional custom mesh for tilled soil / furrows. When assigned, replaces the
## procedural furrow geometry while automatically conforming to the tile slope.
@export var tilled_custom_mesh: Mesh
@export var apply_wet_material_to_custom_mesh: bool = true

var tilled_root: Node3D
var crops_root: Node3D
var structures_root: Node3D
var power_lines_inst: MeshInstance3D
var power_lines_mesh: ImmediateMesh
var power_lines_mat: StandardMaterial3D
var preview_inst: MeshInstance3D
var preview_mesh: ImmediateMesh
var utility_overlay_inst: MeshInstance3D
var utility_overlay_mesh: ImmediateMesh
var utility_overlay_enabled: bool = false
var _last_height_sampler: Callable

var tilled_nodes: Dictionary = {}    # int(idx) -> Dictionary {node, base_mesh, is_wet, gen}
var crop_nodes: Dictionary = {}      # int(idx) -> Dictionary {node, type, ...}
var structure_nodes: Dictionary = {} # int(idx) -> Dictionary {node, type, ...}
var _anim_structures: Array[Dictionary] = []

var _tilled_sync_gen: int = 0
var _crop_sync_gen: int = 0
var _struct_sync_gen: int = 0

# Shared Materials
var mat_tilled_dry: StandardMaterial3D
var mat_tilled_wet: StandardMaterial3D
var mat_furrow_ridge: StandardMaterial3D
var mat_wood: StandardMaterial3D
var mat_stone: StandardMaterial3D
var mat_metal: StandardMaterial3D
var mat_copper: StandardMaterial3D
var mat_water_active: StandardMaterial3D
var mat_spray: StandardMaterial3D
var mat_solar_panel: StandardMaterial3D
var mat_crop_green: StandardMaterial3D
var mat_crop_wheat_mature: StandardMaterial3D
var mat_crop_corn_cob: StandardMaterial3D
var mat_crop_soy_pod: StandardMaterial3D
var mat_crop_wilted: StandardMaterial3D

var mat_status_cyan: StandardMaterial3D
var mat_status_green: StandardMaterial3D
var mat_status_amber: StandardMaterial3D
var mat_status_red: StandardMaterial3D
var mat_status_sprinkler_off: StandardMaterial3D
var mat_solar_levels: Array[StandardMaterial3D] = []
var mat_battery_levels: Array[StandardMaterial3D] = []

# Shared Crop Meshes
var mesh_wheat_stalk: CylinderMesh
var mesh_corn_stalk_fallback: CylinderMesh
var mesh_soy_bush: SphereMesh

# Shared Structure Meshes (Fixed-Size)
var mesh_well_rim: CylinderMesh
var mesh_well_water: CylinderMesh
var mesh_well_post: BoxMesh
var mesh_well_roof: BoxMesh
var mesh_pump_body: BoxMesh
var mesh_pump_wheel: CylinderMesh
var mesh_led_large: SphereMesh
var mesh_led_small: SphereMesh
var mesh_sprinkler_sm_stand: CylinderMesh
var mesh_sprinkler_sm_arm: BoxMesh
var mesh_pivot_tower: CylinderMesh
var mesh_pivot_drop: CylinderMesh
var mesh_solar_ped: CylinderMesh
var mesh_hydro_frame: BoxMesh
var mesh_hydro_hub: CylinderMesh
var mesh_hydro_blade: BoxMesh
var mesh_battery_cabinet: BoxMesh
var mesh_battery_bar: BoxMesh
var mesh_pole_shaft: CylinderMesh
var mesh_pole_crossarm: BoxMesh
var mesh_pole_orb: SphereMesh

# Shared Structure Meshes (Cell-Size Dependent)
var mesh_channel_trough: BoxMesh
var mesh_channel_water: BoxMesh
var mesh_sprinkler_sm_spray: CylinderMesh
var mesh_pivot_boom: BoxMesh
var mesh_bridge_deck: BoxMesh
var mesh_bridge_rail: BoxMesh
var mesh_solar_panel: BoxMesh

var anim_time: float = 0.0

const MODEL_PATHS: Dictionary = {
	"power_pole": "res://assets/models/power_pole.glb",
	"water_pump": "res://assets/models/water_pump.glb",
	"sprinkler": "res://assets/models/sprinkler.glb",
	"fence": "res://assets/models/fence.glb",
	"chest": "res://assets/models/chest.glb",
	"farmhouse": "res://assets/models/farmhouse.glb",
	"corn_plant": "res://assets/models/corn_plant.glb",
	"corn_stalk_young": "res://assets/models/corn_stalk_young.glb",
	"corn_cob": "res://assets/models/corn_cob.glb",
	"carrot_plant": "res://assets/models/carrot_plant.glb",
	"carrot_prop": "res://assets/models/carrot_prop.glb",
	"potato_plant": "res://assets/models/potato_plant.glb",
	"potato_prop": "res://assets/models/potato_prop.glb",
}
var model_scenes: Dictionary = {} # String -> PackedScene

func _ready() -> void:
	tilled_root = Node3D.new()
	tilled_root.name = "TilledSoil"
	add_child(tilled_root)

	crops_root = Node3D.new()
	crops_root.name = "Crops"
	add_child(crops_root)

	structures_root = Node3D.new()
	structures_root.name = "Structures"
	add_child(structures_root)

	power_lines_mesh = ImmediateMesh.new()
	power_lines_inst = MeshInstance3D.new()
	power_lines_inst.mesh = power_lines_mesh
	power_lines_mat = StandardMaterial3D.new()
	power_lines_mat.shading_mode = BaseMaterial3D.SHADING_MODE_UNSHADED
	power_lines_mat.vertex_color_use_as_albedo = true
	power_lines_mat.transparency = BaseMaterial3D.TRANSPARENCY_ALPHA
	power_lines_inst.material_override = power_lines_mat
	add_child(power_lines_inst)

	preview_mesh = ImmediateMesh.new()
	preview_inst = MeshInstance3D.new()
	preview_inst.mesh = preview_mesh
	preview_inst.material_override = power_lines_mat
	add_child(preview_inst)

	utility_overlay_mesh = ImmediateMesh.new()
	utility_overlay_inst = MeshInstance3D.new()
	utility_overlay_inst.mesh = utility_overlay_mesh
	utility_overlay_inst.material_override = power_lines_mat
	utility_overlay_inst.visible = false
	add_child(utility_overlay_inst)

	_init_materials()
	_init_shared_meshes()
	_rebuild_cell_sized_meshes()
	_preload_models()

func _preload_models() -> void:
	for key in MODEL_PATHS.keys():
		var path: String = MODEL_PATHS[key]
		if ResourceLoader.exists(path):
			var ps := ResourceLoader.load(path) as PackedScene
			if ps:
				model_scenes[key] = ps

func _spawn_model(key: String) -> Node3D:
	var ps: PackedScene = model_scenes.get(key, null)
	if ps:
		return ps.instantiate() as Node3D
	return null

func _collect_meshes(node: Node, out: Array) -> void:
	if node is MeshInstance3D:
		out.append(node)
	for child in node.get_children():
		_collect_meshes(child, out)

func _init_materials() -> void:
	var furrow_tex := VoxelBlockMaterialsScript.load_texture(VoxelBlockMaterialsScript.FURROW_TEXTURE_PATH)

	mat_tilled_dry = StandardMaterial3D.new()
	mat_tilled_dry.albedo_texture = furrow_tex
	mat_tilled_dry.albedo_color = Color(1.0, 1.0, 1.0) if furrow_tex else Color(0.38, 0.24, 0.14)
	mat_tilled_dry.roughness = 0.92

	mat_tilled_wet = StandardMaterial3D.new()
	mat_tilled_wet.albedo_texture = furrow_tex
	mat_tilled_wet.albedo_color = Color(0.55, 0.48, 0.42) if furrow_tex else Color(0.18, 0.11, 0.06)
	mat_tilled_wet.roughness = 0.45

	mat_furrow_ridge = StandardMaterial3D.new()
	mat_furrow_ridge.albedo_texture = furrow_tex
	mat_furrow_ridge.albedo_color = Color(0.86, 0.80, 0.75) if furrow_tex else Color(0.28, 0.17, 0.09)
	mat_furrow_ridge.roughness = 0.85

	mat_wood = StandardMaterial3D.new()
	mat_wood.albedo_color = Color(0.45, 0.29, 0.16)
	mat_wood.roughness = 0.8

	mat_stone = StandardMaterial3D.new()
	mat_stone.albedo_color = Color(0.52, 0.54, 0.56)
	mat_stone.roughness = 0.85

	mat_metal = StandardMaterial3D.new()
	mat_metal.albedo_color = Color(0.32, 0.36, 0.42)
	mat_metal.metallic = 0.65
	mat_metal.roughness = 0.38

	mat_copper = StandardMaterial3D.new()
	mat_copper.albedo_color = Color(0.78, 0.52, 0.25)
	mat_copper.metallic = 0.75
	mat_copper.roughness = 0.3

	mat_water_active = StandardMaterial3D.new()
	mat_water_active.albedo_color = Color(0.15, 0.68, 0.95, 0.82)
	mat_water_active.transparency = BaseMaterial3D.TRANSPARENCY_ALPHA
	mat_water_active.roughness = 0.12

	mat_spray = StandardMaterial3D.new()
	mat_spray.albedo_color = Color(0.65, 0.90, 1.0, 0.55)
	mat_spray.transparency = BaseMaterial3D.TRANSPARENCY_ALPHA
	mat_spray.shading_mode = BaseMaterial3D.SHADING_MODE_UNSHADED

	mat_solar_panel = StandardMaterial3D.new()
	mat_solar_panel.albedo_color = Color(0.08, 0.18, 0.42)
	mat_solar_panel.metallic = 0.4
	mat_solar_panel.roughness = 0.15
	mat_solar_panel.emission_enabled = true
	mat_solar_panel.emission = Color(0.15, 0.45, 0.95)
	mat_solar_panel.emission_energy_multiplier = 0.35

	mat_crop_green = StandardMaterial3D.new()
	mat_crop_green.albedo_color = Color(0.24, 0.68, 0.22)
	mat_crop_green.roughness = 0.75

	mat_crop_wheat_mature = StandardMaterial3D.new()
	mat_crop_wheat_mature.albedo_color = Color(0.92, 0.76, 0.24)
	mat_crop_wheat_mature.roughness = 0.65
	mat_crop_wheat_mature.emission_enabled = true
	mat_crop_wheat_mature.emission = Color(0.35, 0.25, 0.04)
	mat_crop_wheat_mature.emission_energy_multiplier = 0.4

	mat_crop_corn_cob = StandardMaterial3D.new()
	mat_crop_corn_cob.albedo_color = Color(0.95, 0.82, 0.18)
	mat_crop_corn_cob.roughness = 0.55

	mat_crop_soy_pod = StandardMaterial3D.new()
	mat_crop_soy_pod.albedo_color = Color(0.62, 0.84, 0.26)
	mat_crop_soy_pod.roughness = 0.6

	mat_crop_wilted = StandardMaterial3D.new()
	mat_crop_wilted.albedo_color = Color(0.55, 0.45, 0.22)
	mat_crop_wilted.roughness = 0.9

	mat_status_cyan = _make_status_mat(Color(0.2, 0.9, 1.0))
	mat_status_green = _make_status_mat(Color(0.1, 1.0, 0.35))
	mat_status_amber = _make_status_mat(Color(1.0, 0.8, 0.15))
	mat_status_red = _make_status_mat(Color(1.0, 0.25, 0.2))
	mat_status_sprinkler_off = _make_status_mat(Color(1.0, 0.3, 0.2))

	mat_solar_levels.clear()
	for i in range(SOLAR_LEVEL_COUNT):
		var e: float = float(i) / float(SOLAR_LEVEL_COUNT - 1)
		var sm := mat_solar_panel.duplicate() as StandardMaterial3D
		sm.emission_energy_multiplier = 0.15 + e * 0.9
		mat_solar_levels.append(sm)

	mat_battery_levels.clear()
	for i in range(BATTERY_LEVEL_COUNT):
		var pct: float = float(i) / float(BATTERY_LEVEL_COUNT - 1)
		var col: Color = Color(0.95, 0.25, 0.2).lerp(Color(0.2, 0.95, 0.45), pct)
		mat_battery_levels.append(_make_status_mat(col))

func _init_shared_meshes() -> void:
	mesh_wheat_stalk = _make_cyl(0.03, 0.045, 0.85)
	mesh_corn_stalk_fallback = _make_cyl(0.045, 0.07, 1.45)
	mesh_soy_bush = SphereMesh.new()
	mesh_soy_bush.radius = 0.24
	mesh_soy_bush.height = 0.42

	mesh_well_rim = _make_cyl(0.65, 0.72, 0.65)
	mesh_well_water = _make_cyl(0.52, 0.52, 0.08)
	mesh_well_post = _make_box(Vector3(0.12, 1.3, 0.12))
	mesh_well_roof = _make_box(Vector3(1.4, 0.14, 0.95))

	mesh_pump_body = _make_box(Vector3(0.95, 0.75, 0.95))
	mesh_pump_wheel = _make_cyl(0.24, 0.24, 0.10)

	mesh_led_large = _make_sphere(0.10)
	mesh_led_small = _make_sphere(0.08)

	mesh_sprinkler_sm_stand = _make_cyl(0.08, 0.18, 0.7)
	mesh_sprinkler_sm_arm = _make_box(Vector3(0.56, 0.08, 0.08))

	mesh_pivot_tower = _make_cyl(0.14, 0.32, 0.75)
	mesh_pivot_drop = _make_cyl(0.06, 0.45, 1.25)

	mesh_solar_ped = _make_cyl(0.12, 0.22, 0.75)

	mesh_hydro_frame = _make_box(Vector3(0.45, 1.0, 1.35))
	mesh_hydro_hub = _make_cyl(0.18, 0.18, 0.7)
	mesh_hydro_blade = _make_box(Vector3(0.6, 0.95, 0.08))

	mesh_battery_cabinet = _make_box(Vector3(0.95, 1.25, 0.85))
	mesh_battery_bar = _make_box(Vector3(0.25, 0.9, 0.12))

	mesh_pole_shaft = _make_cyl(0.10, 0.16, 2.0)
	mesh_pole_crossarm = _make_box(Vector3(0.85, 0.10, 0.10))
	mesh_pole_orb = _make_sphere(0.12)

func _rebuild_cell_sized_meshes() -> void:
	if mesh_channel_trough == null:
		mesh_channel_trough = BoxMesh.new()
	mesh_channel_trough.size = Vector3(cell_size * 0.96, 0.22, 0.72)

	if mesh_channel_water == null:
		mesh_channel_water = BoxMesh.new()
	mesh_channel_water.size = Vector3(cell_size * 0.96, 0.12, 0.46)

	if mesh_sprinkler_sm_spray == null:
		mesh_sprinkler_sm_spray = CylinderMesh.new()
	mesh_sprinkler_sm_spray.top_radius = 0.15
	mesh_sprinkler_sm_spray.bottom_radius = cell_size * 1.4
	mesh_sprinkler_sm_spray.height = 0.55

	if mesh_pivot_boom == null:
		mesh_pivot_boom = BoxMesh.new()
	mesh_pivot_boom.size = Vector3(cell_size * 5.6, 0.10, 0.12)

	if mesh_bridge_deck == null:
		mesh_bridge_deck = BoxMesh.new()
	mesh_bridge_deck.size = Vector3(cell_size * 1.02, 0.18, cell_size * 1.02)

	if mesh_bridge_rail == null:
		mesh_bridge_rail = BoxMesh.new()
	mesh_bridge_rail.size = Vector3(cell_size * 1.02, 0.12, 0.10)

	if mesh_solar_panel == null:
		mesh_solar_panel = BoxMesh.new()
	mesh_solar_panel.size = Vector3(cell_size * 0.85, 0.08, cell_size * 0.75)

static func _make_cyl(top_r: float, bot_r: float, h: float) -> CylinderMesh:
	var c := CylinderMesh.new()
	c.top_radius = top_r
	c.bottom_radius = bot_r
	c.height = h
	return c

static func _make_box(sz: Vector3) -> BoxMesh:
	var b := BoxMesh.new()
	b.size = sz
	return b

static func _make_sphere(r: float) -> SphereMesh:
	var s := SphereMesh.new()
	s.radius = r
	s.height = r * 2.0
	return s

func configure(w: int, h: int, c_size: float, elev_scale: float) -> void:
	map_width = w
	map_height = h
	cell_size = c_size
	elevation_scale = elev_scale
	_rebuild_cell_sized_meshes()
	clear_all()

func clear_all() -> void:
	for entry in tilled_nodes.values():
		var n: Node3D = entry["node"]
		if is_instance_valid(n): n.queue_free()
	tilled_nodes.clear()

	for c in crop_nodes.values():
		if is_instance_valid(c["node"]): c["node"].queue_free()
	crop_nodes.clear()

	for s in structure_nodes.values():
		if is_instance_valid(s["node"]): s["node"].queue_free()
	structure_nodes.clear()
	_anim_structures.clear()

	_tilled_sync_gen = 0
	_crop_sync_gen = 0
	_struct_sync_gen = 0

	if power_lines_mesh:
		power_lines_mesh.clear_surfaces()

func sync_from_bridge(bridge: Node, height_sampler: Callable) -> void:
	if not bridge or map_width <= 0:
		return
	_last_height_sampler = height_sampler
	_sync_tilled_soil(bridge, height_sampler)
	_sync_crops(bridge, height_sampler)
	_sync_structures(bridge, height_sampler)
	if utility_overlay_enabled:
		_rebuild_utility_overlay()

func _sync_tilled_soil(bridge: Node, height_sampler: Callable) -> void:
	_tilled_sync_gen += 1
	var seen_count: int = 0

	if bridge.has_method("get_tilled_tiles_with_moisture"):
		var tilled_entries: Array = bridge.get_tilled_tiles_with_moisture()
		for item in tilled_entries:
			var d: Dictionary = item
			var tx: int = int(d["x"])
			var ty: int = int(d["y"])
			var idx: int = ty * map_width + tx
			var is_wet: bool = float(d["moisture"]) >= 40.0
			if _apply_tilled_tile(tx, ty, idx, is_wet, height_sampler):
				seen_count += 1
	else:
		var tilled_indices: PackedInt32Array = bridge.get_tilled_tiles()
		for idx in tilled_indices:
			var tx: int = idx % map_width
			var ty: int = idx / map_width
			var is_wet: bool = float(bridge.get_soil_moisture(tx, ty)) >= 40.0
			if _apply_tilled_tile(tx, ty, idx, is_wet, height_sampler):
				seen_count += 1

	if tilled_nodes.size() > seen_count:
		var to_remove: Array[int] = []
		for idx in tilled_nodes.keys():
			if int(tilled_nodes[idx]["gen"]) != _tilled_sync_gen:
				to_remove.append(int(idx))
		for idx in to_remove:
			var node: Node3D = tilled_nodes[idx]["node"]
			if is_instance_valid(node): node.queue_free()
			tilled_nodes.erase(idx)

func _apply_tilled_tile(tx: int, ty: int, idx: int, is_wet: bool, height_sampler: Callable) -> bool:
	if not tilled_nodes.has(idx):
		var entry := _create_tilled_mesh(tx, ty, height_sampler, is_wet)
		tilled_root.add_child(entry["node"])
		tilled_nodes[idx] = entry
		return true

	var entry: Dictionary = tilled_nodes[idx]
	var first_in_pass: bool = int(entry["gen"]) != _tilled_sync_gen
	entry["gen"] = _tilled_sync_gen
	if bool(entry["is_wet"]) != is_wet:
		entry["is_wet"] = is_wet
		var base_mesh := entry["base_mesh"] as MeshInstance3D
		if base_mesh:
			base_mesh.material_override = mat_tilled_wet if is_wet else mat_tilled_dry
	return first_in_pass

func _get_tile_surface(tx: int, ty: int, height_sampler: Callable) -> Dictionary:
	var h00 := float(height_sampler.call((tx + 0.05) * cell_size, (ty + 0.05) * cell_size))
	var h10 := float(height_sampler.call((tx + 0.95) * cell_size, (ty + 0.05) * cell_size))
	var h01 := float(height_sampler.call((tx + 0.05) * cell_size, (ty + 0.95) * cell_size))
	var h11 := float(height_sampler.call((tx + 0.95) * cell_size, (ty + 0.95) * cell_size))

	var v00 := Vector3(0.0, h00, 0.0)
	var v10 := Vector3(cell_size, h10, 0.0)
	var v01 := Vector3(0.0, h01, cell_size)
	var v11 := Vector3(cell_size, h11, cell_size)

	var n1 := (v01 - v00).cross(v10 - v00).normalized()
	var n2 := (v01 - v10).cross(v11 - v10).normalized()
	var n_diag := (n1 + n2).normalized()

	var x_axis := (Vector3.RIGHT - n_diag * Vector3.RIGHT.dot(n_diag)).normalized()
	var z_axis := x_axis.cross(n_diag).normalized()

	return {
		"h00": h00, "h10": h10, "h01": h01, "h11": h11,
		"n1": n1, "n2": n2, "n_diag": n_diag,
		"center_y": 0.5 * (h10 + h01),
		"basis": Basis(x_axis, n_diag, z_axis),
	}

func _sample_tile_point_and_normal(surf: Dictionary, u: float, v: float) -> Dictionary:
	var h00: float = surf["h00"]
	var h10: float = surf["h10"]
	var h01: float = surf["h01"]
	var h11: float = surf["h11"]
	var y: float
	var n: Vector3
	if u + v <= 1.0:
		y = h00 + u * (h10 - h00) + v * (h01 - h00)
		n = surf["n1"]
	else:
		y = h11 + (1.0 - u) * (h01 - h11) + (1.0 - v) * (h10 - h11)
		n = surf["n2"]
	if absf((u + v) - 1.0) < 0.001:
		n = surf["n_diag"]
	return {"pos": Vector3(u * cell_size, y, v * cell_size), "normal": n}

func _append_conformed_slab(
	verts: PackedVector3Array,
	norms: PackedVector3Array,
	uvs: PackedVector2Array,
	indices: PackedInt32Array,
	surf: Dictionary,
	u0: float, v0: float, u1: float, v1: float,
	bot_off: float, top_off: float,
	segs_u: int = 4, segs_v: int = 2
) -> void:
	var base_v := verts.size()
	var cols := segs_u + 1
	var rows := segs_v + 1
	var grid_count := cols * rows

	verts.resize(base_v + grid_count * 2)
	norms.resize(base_v + grid_count * 2)
	uvs.resize(base_v + grid_count * 2)

	for iv in range(rows):
		var v := lerpf(v0, v1, float(iv) / float(segs_v))
		for iu in range(cols):
			var u := lerpf(u0, u1, float(iu) / float(segs_u))
			var sample := _sample_tile_point_and_normal(surf, u, v)
			var p: Vector3 = sample["pos"]
			var n: Vector3 = sample["normal"]
			var idx_top := base_v + iv * cols + iu
			var idx_bot := idx_top + grid_count
			verts[idx_top] = p + n * top_off
			verts[idx_bot] = p + n * bot_off
			norms[idx_top] = n
			norms[idx_bot] = n
			uvs[idx_top] = Vector2(u, v)
			uvs[idx_bot] = Vector2(u, v)

	var new_indices: Array[int] = []
	for iv in range(segs_v):
		for iu in range(segs_u):
			var i0 := base_v + iv * cols + iu
			var i1 := i0 + 1
			var i2 := i0 + cols
			var i3 := i2 + 1
			new_indices.append_array([i0, i1, i2, i1, i3, i2])

	# Perimeter side walls
	for iu in range(segs_u):
		var nt0 := base_v + iu
		var nt1 := nt0 + 1
		var nb0 := nt0 + grid_count
		var nb1 := nt1 + grid_count
		new_indices.append_array([nt1, nt0, nb0, nt1, nb0, nb1]) # North

		var st0 := base_v + segs_v * cols + iu
		var st1 := st0 + 1
		var sb0 := st0 + grid_count
		var sb1 := st1 + grid_count
		new_indices.append_array([st0, st1, sb1, st0, sb1, sb0]) # South

	for iv in range(segs_v):
		var wt0 := base_v + iv * cols
		var wt1 := wt0 + cols
		var wb0 := wt0 + grid_count
		var wb1 := wt1 + grid_count
		new_indices.append_array([wt0, wt1, wb1, wt0, wb1, wb0]) # West

		var et0 := base_v + iv * cols + segs_u
		var et1 := et0 + cols
		var eb0 := et0 + grid_count
		var eb1 := et1 + grid_count
		new_indices.append_array([et1, et0, eb0, et1, eb0, eb1]) # East

	var old_idx_sz := indices.size()
	indices.resize(old_idx_sz + new_indices.size())
	for k in range(new_indices.size()):
		indices[old_idx_sz + k] = new_indices[k]

func _create_tilled_mesh(tx: int, ty: int, height_sampler: Callable, is_wet: bool) -> Dictionary:
	var root = Node3D.new()
	var surf := _get_tile_surface(tx, ty, height_sampler)

	if tilled_custom_mesh:
		root.position = Vector3((tx + 0.5) * cell_size, float(surf["center_y"]) + 0.02, (ty + 0.5) * cell_size)
		root.basis = surf["basis"]
		var custom_inst := MeshInstance3D.new()
		custom_inst.mesh = tilled_custom_mesh
		var target_mat_mesh: MeshInstance3D = null
		if apply_wet_material_to_custom_mesh:
			custom_inst.material_override = mat_tilled_wet if is_wet else mat_tilled_dry
			target_mat_mesh = custom_inst
		root.add_child(custom_inst)
		return {"node": root, "base_mesh": target_mat_mesh, "is_wet": is_wet, "gen": _tilled_sync_gen}

	root.position = Vector3(tx * cell_size, 0.0, ty * cell_size)

	var base = MeshInstance3D.new()
	var base_mesh := ArrayMesh.new()
	var b_verts := PackedVector3Array()
	var b_norms := PackedVector3Array()
	var b_uvs := PackedVector2Array()
	var b_indices := PackedInt32Array()
	_append_conformed_slab(b_verts, b_norms, b_uvs, b_indices, surf, 0.05, 0.05, 0.95, 0.95, -0.01, 0.045, 2, 2)
	var b_arrays := []
	b_arrays.resize(Mesh.ARRAY_MAX)
	b_arrays[Mesh.ARRAY_VERTEX] = b_verts
	b_arrays[Mesh.ARRAY_NORMAL] = b_norms
	b_arrays[Mesh.ARRAY_TEX_UV] = b_uvs
	b_arrays[Mesh.ARRAY_INDEX] = b_indices
	base_mesh.add_surface_from_arrays(Mesh.PRIMITIVE_TRIANGLES, b_arrays)
	base.mesh = base_mesh
	base.material_override = mat_tilled_wet if is_wet else mat_tilled_dry
	root.add_child(base)

	# 3 terrain-conforming furrow ridges combined into one mesh
	var ridges_inst := MeshInstance3D.new()
	var ridges_mesh := ArrayMesh.new()
	var r_verts := PackedVector3Array()
	var r_norms := PackedVector3Array()
	var r_uvs := PackedVector2Array()
	var r_indices := PackedInt32Array()
	for r in [-1, 0, 1]:
		var vc := 0.5 + float(r) * 0.25
		_append_conformed_slab(r_verts, r_norms, r_uvs, r_indices, surf, 0.09, vc - 0.08, 0.91, vc + 0.08, 0.04, 0.09, 4, 2)
	var r_arrays := []
	r_arrays.resize(Mesh.ARRAY_MAX)
	r_arrays[Mesh.ARRAY_VERTEX] = r_verts
	r_arrays[Mesh.ARRAY_NORMAL] = r_norms
	r_arrays[Mesh.ARRAY_TEX_UV] = r_uvs
	r_arrays[Mesh.ARRAY_INDEX] = r_indices
	ridges_mesh.add_surface_from_arrays(Mesh.PRIMITIVE_TRIANGLES, r_arrays)
	ridges_inst.mesh = ridges_mesh
	ridges_inst.material_override = mat_furrow_ridge
	root.add_child(ridges_inst)

	return {"node": root, "base_mesh": base, "is_wet": is_wet, "gen": _tilled_sync_gen}

func _sync_crops(bridge: Node, height_sampler: Callable) -> void:
	var crops: Array = bridge.get_planted_crops()
	_crop_sync_gen += 1
	var seen_count: int = 0

	for c in crops:
		var tx: int = int(c["x"])
		var ty: int = int(c["y"])
		var idx: int = ty * map_width + tx
		var ctype: int = int(c["type"])
		var growth: float = float(c["growth"])
		var health: float = float(c["health"])
		var prefix: int = int(c.get("prefix", 0))
		var suffix: int = int(c.get("suffix", 0))
		var implicit: int = int(c.get("implicit", 0))

		if not crop_nodes.has(idx) or int(crop_nodes[idx]["type"]) != ctype:
			if crop_nodes.has(idx) and is_instance_valid(crop_nodes[idx]["node"]):
				crop_nodes[idx]["node"].queue_free()
			var new_entry := _create_crop_node(tx, ty, ctype, height_sampler)
			crops_root.add_child(new_entry["node"])
			crop_nodes[idx] = new_entry

		var info: Dictionary = crop_nodes[idx]
		if int(info["gen"]) != _crop_sync_gen:
			seen_count += 1
		info["gen"] = _crop_sync_gen

		var force_init: bool = bool(info["needs_init"])
		var growth_step: int = int(round(clampf(growth, 0.0, 100.0) * 2.0))
		var mature: bool = growth >= 100.0
		var wilted: bool = health < 50.0
		var show_mature_plant: bool = growth >= 75.0
		var hybrid_changed: bool = (
			int(info["last_prefix"]) != prefix
			or int(info["last_suffix"]) != suffix
			or int(info["last_implicit"]) != implicit
		)

		if force_init or growth_step != int(info["last_growth_step"]):
			info["last_growth_step"] = growth_step
			var g_norm: float = clampf(growth / 100.0, 0.0, 1.0)
			var scale_y: float = lerpf(0.22, 1.0, g_norm)
			var scale_xz: float = lerpf(0.45, 1.0, g_norm)
			var new_scale := Vector3(scale_xz, scale_y, scale_xz)
			var pivots: Array = info["pivots"]
			if not pivots.is_empty():
				for p in pivots:
					(p as Node3D).scale = new_scale
			else:
				(info["node"] as Node3D).scale = new_scale

		var mature_changed: bool = mature != bool(info["last_mature"])
		var wilted_changed: bool = wilted != bool(info["last_wilted"])

		if force_init or wilted_changed or mature_changed or hybrid_changed:
			var is_glb: bool = bool(info["is_glb"])
			var body_meshes: Array = info["meshes"]
			var target_mat: StandardMaterial3D
			if is_glb:
				target_mat = mat_crop_wilted if wilted else null
			elif wilted:
				target_mat = mat_crop_wilted
			elif mature:
				target_mat = info["mature_mat"]
			else:
				target_mat = mat_crop_green

			for m in body_meshes:
				var mi := m as MeshInstance3D
				if mi:
					mi.material_override = target_mat

			info["last_wilted"] = wilted
			info["last_prefix"] = prefix
			info["last_suffix"] = suffix
			info["last_implicit"] = implicit

		if info.has("young_node") and info.has("mature_node"):
			if force_init or show_mature_plant != bool(info["last_show_mature"]):
				info["last_show_mature"] = show_mature_plant
				(info["young_node"] as Node3D).visible = not show_mature_plant
				(info["mature_node"] as Node3D).visible = show_mature_plant

		var fruit_meshes: Array = info["fruit_meshes"]
		if not fruit_meshes.is_empty() and (force_init or mature_changed):
			for fm in fruit_meshes:
				(fm as Node3D).visible = mature

		info["last_mature"] = mature
		info["needs_init"] = false

	if crop_nodes.size() > seen_count:
		var to_remove: Array[int] = []
		for idx in crop_nodes.keys():
			if int(crop_nodes[idx]["gen"]) != _crop_sync_gen:
				to_remove.append(int(idx))
		for idx in to_remove:
			if is_instance_valid(crop_nodes[idx]["node"]):
				crop_nodes[idx]["node"].queue_free()
			crop_nodes.erase(idx)

func _create_crop_node(tx: int, ty: int, ctype: int, height_sampler: Callable) -> Dictionary:
	var root = Node3D.new()
	var surf := _get_tile_surface(tx, ty, height_sampler)
	var wx := (tx + 0.5) * cell_size
	var wz := (ty + 0.5) * cell_size
	var center_y: float = surf["center_y"]
	root.position = Vector3(wx, center_y, wz)

	var meshes: Array = []
	var fruit_meshes: Array = []
	var pivots: Array = []
	var mature_mat = mat_crop_wheat_mature
	var is_glb: bool = false
	var extra: Dictionary = {}

	var make_plant_pivot := func(off: Vector2) -> Node3D:
		var u := clampf(0.5 + off.x / cell_size, 0.0, 1.0)
		var v := clampf(0.5 + off.y / cell_size, 0.0, 1.0)
		var sample := _sample_tile_point_and_normal(surf, u, v)
		var dy: float = sample["pos"].y - center_y
		var pivot := Node3D.new()
		pivot.position = Vector3(off.x, dy + 0.04, off.y)
		root.add_child(pivot)
		pivots.append(pivot)
		return pivot

	if ctype == 1:
		# Wheat: dense tuft of slender stalks
		mature_mat = mat_crop_wheat_mature
		var offsets = [
			Vector2(-0.35, -0.35), Vector2(0.0, -0.38), Vector2(0.35, -0.32),
			Vector2(-0.32, 0.05), Vector2(0.05, 0.0), Vector2(0.38, 0.08),
			Vector2(-0.28, 0.35), Vector2(0.12, 0.36)
		]
		for off in offsets:
			var pivot: Node3D = make_plant_pivot.call(off)
			var stalk := MeshInstance3D.new()
			stalk.mesh = mesh_wheat_stalk
			stalk.position = Vector3(0.0, 0.42, 0.0)
			stalk.material_override = mat_crop_green
			pivot.add_child(stalk)
			meshes.append(stalk)
	elif ctype == 2:
		# Corn: young stalk -> mature corn plant + golden corn cobs at maturity
		var corn_young := _spawn_model("corn_stalk_young")
		var corn_mature := _spawn_model("corn_plant")
		if corn_young and corn_mature:
			is_glb = true
			var pivot: Node3D = make_plant_pivot.call(Vector2.ZERO)
			pivot.add_child(corn_young)
			pivot.add_child(corn_mature)
			corn_mature.visible = false
			_collect_meshes(corn_young, meshes)
			_collect_meshes(corn_mature, meshes)
			extra["young_node"] = corn_young
			extra["mature_node"] = corn_mature
			for cob_idx in range(3):
				var cob := _spawn_model("corn_cob")
				if cob:
					var angle := float(cob_idx) * (TAU / 3.0)
					cob.position = Vector3(cos(angle) * 0.22, 0.68 + 0.06 * float(cob_idx % 2), sin(angle) * 0.22)
					cob.rotation = Vector3(0.35, angle, 0.0)
					cob.visible = false
					pivot.add_child(cob)
					fruit_meshes.append(cob)
		else:
			mature_mat = mat_crop_green
			var offsets = [Vector2(-0.28, -0.2), Vector2(0.28, -0.15), Vector2(0.0, 0.28)]
			for off in offsets:
				var pivot: Node3D = make_plant_pivot.call(off)
				var stalk := MeshInstance3D.new()
				stalk.mesh = mesh_corn_stalk_fallback
				stalk.position = Vector3(0.0, 0.72, 0.0)
				stalk.material_override = mat_crop_green
				pivot.add_child(stalk)
				meshes.append(stalk)
	elif ctype == 4:
		# Carrot: leafy carrot plants + protruding harvestable carrot props when mature
		is_glb = true
		var offsets = [Vector2(-0.32, -0.24), Vector2(0.30, -0.18), Vector2(-0.02, 0.30)]
		for i in range(offsets.size()):
			var pivot: Node3D = make_plant_pivot.call(offsets[i])
			var c_plant := _spawn_model("carrot_plant")
			if c_plant:
				c_plant.rotation.y = float(i) * 2.1
				pivot.add_child(c_plant)
				_collect_meshes(c_plant, meshes)
		for j in range(2):
			var c_prop := _spawn_model("carrot_prop")
			if c_prop:
				c_prop.position = Vector3(-0.22 + 0.44 * float(j), 0.05, 0.12 - 0.24 * float(j))
				c_prop.rotation = Vector3(0.25, float(j) * 1.6, 0.18)
				c_prop.visible = false
				root.add_child(c_prop)
				fruit_meshes.append(c_prop)
	elif ctype == 5:
		# Potato: leafy potato bushes + potato tubers on soil when mature
		# potato_plant.glb has untextured white materials, so apply crop foliage materials.
		is_glb = false
		mature_mat = mat_crop_green
		var offsets = [Vector2(-0.28, -0.22), Vector2(0.28, -0.20), Vector2(0.0, 0.26)]
		for i in range(offsets.size()):
			var pivot: Node3D = make_plant_pivot.call(offsets[i])
			var p_plant := _spawn_model("potato_plant")
			if p_plant:
				p_plant.rotation.y = float(i) * 1.9
				pivot.add_child(p_plant)
				_collect_meshes(p_plant, meshes)
		for j in range(4):
			var p_prop := _spawn_model("potato_prop")
			if p_prop:
				var ang := float(j) * (TAU / 4.0) + 0.4
				p_prop.position = Vector3(cos(ang) * 0.34, 0.03, sin(ang) * 0.34)
				p_prop.rotation = Vector3(0.1 * float(j), ang, 0.15)
				p_prop.visible = false
				root.add_child(p_prop)
				fruit_meshes.append(p_prop)
	else:
		# Soy: bushy spherical clusters + pods
		mature_mat = mat_crop_soy_pod
		var offsets = [Vector2(-0.26, -0.22), Vector2(0.26, -0.22), Vector2(-0.22, 0.24), Vector2(0.24, 0.24)]
		for off in offsets:
			var pivot: Node3D = make_plant_pivot.call(off)
			var bush := MeshInstance3D.new()
			bush.mesh = mesh_soy_bush
			bush.position = Vector3(0.0, 0.22, 0.0)
			bush.material_override = mat_crop_green
			pivot.add_child(bush)
			meshes.append(bush)

	var out := {
		"node": root,
		"type": ctype,
		"meshes": meshes,
		"fruit_meshes": fruit_meshes,
		"pivots": pivots,
		"mature_mat": mature_mat,
		"is_glb": is_glb,
		"gen": _crop_sync_gen,
		"needs_init": true,
		"last_growth_step": -1,
		"last_mature": false,
		"last_wilted": false,
		"last_show_mature": false,
		"last_prefix": -1,
		"last_suffix": -1,
		"last_implicit": -1,
	}
	for k in extra.keys():
		out[k] = extra[k]
	return out

static func _is_power_structure(stype: int) -> bool:
	return stype == 2 or stype == 4 or stype == 5 or stype == 7 or stype == 8 or stype == 9 or stype == 10 or stype == 15

func _sync_structures(bridge: Node, height_sampler: Callable) -> void:
	var structs: Array = bridge.get_placed_structures()
	_struct_sync_gen += 1
	var seen_count: int = 0
	var topology_dirty: bool = false
	var power_dirty: bool = false

	for s in structs:
		var tx: int = int(s["x"])
		var ty: int = int(s["y"])
		var stype: int = int(s["type"])
		var idx: int = ty * map_width + tx
		var pressure: float = float(s["water_pressure"])
		var w_stored: float = float(s.get("water_stored", 0.0))
		var powered: int = int(s["powered"])
		var p_gen: float = float(s["power_gen"])
		var p_stored: float = float(s["power_stored"])
		var grid_id: int = int(s["grid_id"])

		if not structure_nodes.has(idx) or int(structure_nodes[idx]["type"]) != stype:
			if structure_nodes.has(idx):
				if _is_power_structure(int(structure_nodes[idx]["type"])):
					power_dirty = true
				if is_instance_valid(structure_nodes[idx]["node"]):
					structure_nodes[idx]["node"].queue_free()
			var new_entry := _create_structure_node(tx, ty, stype, height_sampler)
			structures_root.add_child(new_entry["node"])
			structure_nodes[idx] = new_entry
			topology_dirty = true
			if _is_power_structure(stype):
				power_dirty = true

		var info: Dictionary = structure_nodes[idx]
		if int(info["gen"]) != _struct_sync_gen:
			seen_count += 1
		info["gen"] = _struct_sync_gen
		info["water_pressure"] = pressure
		info["water_stored"] = w_stored
		info["powered"] = powered

		var force_init: bool = bool(info["needs_init"])
		var is_powered: bool = powered >= 50
		var wire_lit: bool = is_powered or p_gen > 0.0

		if _is_power_structure(stype):
			if force_init or int(info["last_grid_id"]) != grid_id or bool(info["last_wire_lit"]) != wire_lit:
				info["last_grid_id"] = grid_id
				info["last_wire_lit"] = wire_lit
				power_dirty = true

		if stype == 2: # PUMP
			var pump_state: int = 2 if (pressure > 0.0 and is_powered) else (1 if not is_powered else 0)
			if force_init or pump_state != int(info["last_vis_state"]):
				info["last_vis_state"] = pump_state
				info["active"] = (pump_state == 2)
				var led := info.get("led_mesh", null) as MeshInstance3D
				if led:
					led.material_override = mat_status_green if pump_state == 2 else (mat_status_amber if pump_state == 1 else mat_status_red)
		elif stype == 3: # CHANNEL
			var has_water: bool = pressure > 0.0
			if force_init or (1 if has_water else 0) != int(info["last_vis_state"]):
				info["last_vis_state"] = 1 if has_water else 0
				var aux := info.get("aux_part", null) as Node3D
				if aux:
					aux.visible = has_water
		elif stype == 4: # SPRINKLER_SMALL
			var active: bool = (pressure > 0.0 and is_powered)
			if force_init or (1 if active else 0) != int(info["last_vis_state"]):
				info["last_vis_state"] = 1 if active else 0
				info["active"] = active
				var spray := info.get("spray_part", null) as Node3D
				if spray:
					spray.visible = active
				var led := info.get("led_mesh", null) as MeshInstance3D
				if led:
					led.material_override = mat_status_cyan if active else mat_status_sprinkler_off
		elif stype == 5: # SPRINKLER_PIVOT
			var active: bool = (pressure >= 50.0 and is_powered)
			if force_init or (1 if active else 0) != int(info["last_vis_state"]):
				info["last_vis_state"] = 1 if active else 0
				info["active"] = active
				var spray := info.get("spray_part", null) as Node3D
				if spray:
					spray.visible = active
				var led := info.get("led_mesh", null) as MeshInstance3D
				if led:
					led.material_override = mat_status_cyan if active else mat_status_sprinkler_off
		elif stype == 7: # SOLAR_PANEL
			info["active"] = p_gen > 0.1
			var e: float = clampf(p_gen / 40.0, 0.0, 1.0)
			var lvl: int = int(round(e * float(SOLAR_LEVEL_COUNT - 1)))
			if force_init or lvl != int(info["last_vis_state"]):
				info["last_vis_state"] = lvl
				var panel := info.get("panel_mesh", null) as MeshInstance3D
				if panel and lvl >= 0 and lvl < mat_solar_levels.size():
					panel.material_override = mat_solar_levels[lvl]
		elif stype == 8: # HYDRO_TURBINE
			info["active"] = p_gen > 0.1
			info["power_gen"] = p_gen
		elif stype == 9: # BATTERY
			var pct: float = clampf(p_stored / 3600.0, 0.0, 1.0)
			var bar := info.get("aux_part", null) as MeshInstance3D
			var fill_step: int = int(round(pct * 50.0))
			if force_init or fill_step != int(info["last_fill_step"]):
				info["last_fill_step"] = fill_step
				if bar:
					var bar_scale: float = maxf(0.05, pct)
					bar.scale.y = bar_scale
					bar.position.y = 0.25 + (0.9 * bar_scale) * 0.5
			var col_lvl: int = int(round(pct * float(BATTERY_LEVEL_COUNT - 1)))
			if force_init or col_lvl != int(info["last_vis_state"]):
				info["last_vis_state"] = col_lvl
				if bar and col_lvl >= 0 and col_lvl < mat_battery_levels.size():
					bar.material_override = mat_battery_levels[col_lvl]
		elif stype == 14: # WATER_CISTERN
			var wpct: float = clampf(w_stored / 100.0, 0.0, 1.0)
			var wbar := info.get("aux_part", null) as MeshInstance3D
			var wstep: int = int(round(wpct * 25.0))
			if force_init or wstep != int(info["last_fill_step"]):
				info["last_fill_step"] = wstep
				if wbar:
					var ws_y: float = maxf(0.05, wpct)
					wbar.scale.y = ws_y
					wbar.position.y = 0.28 + (1.0 * ws_y) * 0.5
		elif stype == 15: # WIND_TURBINE
			info["active"] = p_gen > 0.1
			info["power_gen"] = p_gen

		info["needs_init"] = false

	if structure_nodes.size() > seen_count:
		var to_remove: Array[int] = []
		for idx in structure_nodes.keys():
			if int(structure_nodes[idx]["gen"]) != _struct_sync_gen:
				to_remove.append(int(idx))
		for idx in to_remove:
			var removed: Dictionary = structure_nodes[idx]
			if _is_power_structure(int(removed["type"])):
				power_dirty = true
			if is_instance_valid(removed["node"]):
				removed["node"].queue_free()
			structure_nodes.erase(idx)
			topology_dirty = true

	if topology_dirty:
		_update_fence_orientations()
		_rebuild_anim_list()

	if power_dirty:
		_rebuild_power_lines_from_cache()

func _update_fence_orientations() -> void:
	for idx in structure_nodes.keys():
		var info: Dictionary = structure_nodes[idx]
		if int(info["type"]) == 12:
			var fx: int = int(info["x"])
			var fy: int = int(info["y"])
			var has_x: bool = _is_fence_at(fx - 1, fy) or _is_fence_at(fx + 1, fy)
			var has_z: bool = _is_fence_at(fx, fy - 1) or _is_fence_at(fx, fy + 1)
			(info["node"] as Node3D).rotation.y = (PI * 0.5) if (has_z and not has_x) else 0.0

func _rebuild_anim_list() -> void:
	_anim_structures.clear()
	for info in structure_nodes.values():
		var anim_part = info.get("anim_part", null)
		if anim_part != null and is_instance_valid(anim_part):
			_anim_structures.append(info)

func _rebuild_power_lines_from_cache() -> void:
	var power_nodes: Array[Dictionary] = []
	for info in structure_nodes.values():
		var stype: int = int(info["type"])
		if _is_power_structure(stype):
			var pos3: Vector3 = (info["node"] as Node3D).position
			power_nodes.append({
				"x": int(info["x"]),
				"y": int(info["y"]),
				"type": stype,
				"grid_id": int(info["last_grid_id"]),
				"pos": pos3 + Vector3(0.0, 2.30 if stype == 10 else 0.9, 0.0),
				"powered": bool(info["last_wire_lit"]),
			})
	_rebuild_power_lines(power_nodes)

func _is_fence_at(tx: int, ty: int) -> bool:
	if tx < 0 or tx >= map_width or ty < 0 or ty >= map_height:
		return false
	var idx := ty * map_width + tx
	return structure_nodes.has(idx) and int(structure_nodes[idx]["type"]) == 12

func _rebuild_power_lines(power_nodes: Array) -> void:
	if not power_lines_mesh:
		return
	power_lines_mesh.clear_surfaces()
	if power_nodes.size() < 2:
		return

	var has_any_edge := false
	for i in range(power_nodes.size()):
		var a: Dictionary = power_nodes[i]
		for j in range(i + 1, power_nodes.size()):
			var b: Dictionary = power_nodes[j]
			if a["grid_id"] < 0 or a["grid_id"] != b["grid_id"]:
				continue
			var rng: int = 14 if (a["type"] == 10 or b["type"] == 10) else 10
			var dx: int = a["x"] - b["x"]
			var dy: int = a["y"] - b["y"]
			if dx * dx + dy * dy <= rng * rng:
				if not has_any_edge:
					power_lines_mesh.surface_begin(Mesh.PRIMITIVE_LINES)
					has_any_edge = true
				var col := Color(0.2, 0.95, 1.0, 0.8) if (a["powered"] or b["powered"]) else Color(0.6, 0.4, 0.2, 0.5)
				power_lines_mesh.surface_set_color(col)
				power_lines_mesh.surface_add_vertex(a["pos"])
				power_lines_mesh.surface_set_color(col)
				power_lines_mesh.surface_add_vertex(b["pos"])

	if has_any_edge:
		power_lines_mesh.surface_end()

func _process(delta: float) -> void:
	anim_time += delta
	for info in _anim_structures:
		if not bool(info["active"]):
			continue
		var anim_part := info["anim_part"] as Node3D
		if not is_instance_valid(anim_part):
			continue
		var stype: int = int(info["type"])
		if stype == 2: # Pump flywheel
			anim_part.rotate_z(delta * 5.0)
		elif stype == 4: # Small sprinkler nozzle
			anim_part.rotate_y(delta * 6.0)
		elif stype == 5: # Pivot sprinkler boom
			anim_part.rotate_y(delta * 1.4)
		elif stype == 8: # Hydro turbine paddlewheel
			var p_gen: float = float(info.get("power_gen", 35.0))
			anim_part.rotate_x(delta * (2.0 + p_gen * 0.06))
		elif stype == 15: # Wind turbine rotor
			var w_gen: float = float(info.get("power_gen", 25.0))
			anim_part.rotate_z(delta * (2.0 + w_gen * 0.08))


func _draw_circle_ring(imm: ImmediateMesh, center: Vector3, radius: float, col: Color, segs: int = 24) -> void:
	for i in range(segs):
		var a0: float = float(i) / float(segs) * TAU
		var a1: float = float(i + 1) / float(segs) * TAU
		imm.surface_set_color(col)
		imm.surface_add_vertex(center + Vector3(cos(a0) * radius, 0.0, sin(a0) * radius))
		imm.surface_set_color(col)
		imm.surface_add_vertex(center + Vector3(cos(a1) * radius, 0.0, sin(a1) * radius))


func update_placement_preview(tile: Vector2i, stype: int, height_sampler: Callable) -> void:
	if not preview_mesh:
		return
	preview_mesh.clear_surfaces()
	if tile.x < 0 or tile.y < 0 or stype <= 0:
		return

	var wx: float = (tile.x + 0.5) * cell_size
	var wz: float = (tile.y + 0.5) * cell_size
	var wy: float = float(height_sampler.call(wx, wz)) + 0.18
	var center := Vector3(wx, wy, wz)

	var ring_radius := 0.0
	var ring_col := Color(0.35, 0.85, 1.0, 0.85)
	if stype == 4: # SPRINKLER_SMALL
		ring_radius = cell_size * 1.5
	elif stype == 5: # SPRINKLER_PIVOT
		ring_radius = cell_size * 3.0
	elif stype in [1, 2, 3, 14]: # WELL, PUMP, CHANNEL, WATER_CISTERN
		ring_radius = cell_size * 1.15

	var has_lines := false
	if ring_radius > 0.0:
		preview_mesh.surface_begin(Mesh.PRIMITIVE_LINES)
		has_lines = true
		_draw_circle_ring(preview_mesh, center, ring_radius, ring_col, 28)

	if _is_power_structure(stype):
		var my_pos := center + Vector3(0.0, 1.6, 0.0)
		for info in structure_nodes.values():
			var ntype: int = int(info["type"])
			if not _is_power_structure(ntype):
				continue
			var nx: int = int(info["x"])
			var ny: int = int(info["y"])
			var max_r: int = 14 if (stype == 10 or ntype == 10) else 10
			var ddx: int = nx - tile.x
			var ddy: int = ny - tile.y
			if ddx * ddx + ddy * ddy <= max_r * max_r:
				if not has_lines:
					preview_mesh.surface_begin(Mesh.PRIMITIVE_LINES)
					has_lines = true
				var nnode: Node3D = info["node"]
				if is_instance_valid(nnode):
					var link_col := Color(0.3, 1.0, 0.85, 0.9)
					preview_mesh.surface_set_color(link_col)
					preview_mesh.surface_add_vertex(my_pos)
					preview_mesh.surface_set_color(link_col)
					preview_mesh.surface_add_vertex(nnode.position + Vector3(0.0, 1.8, 0.0))

	if has_lines:
		preview_mesh.surface_end()


func set_utility_overlay_enabled(enabled: bool) -> void:
	utility_overlay_enabled = enabled
	if utility_overlay_inst:
		utility_overlay_inst.visible = enabled
	if enabled:
		_rebuild_utility_overlay()
	elif utility_overlay_mesh:
		utility_overlay_mesh.clear_surfaces()


func _rebuild_utility_overlay() -> void:
	if not utility_overlay_mesh:
		return
	utility_overlay_mesh.clear_surfaces()
	if not utility_overlay_enabled or structure_nodes.is_empty():
		return

	var has_lines := false
	for info in structure_nodes.values():
		var stype: int = int(info["type"])
		var node: Node3D = info["node"]
		if not is_instance_valid(node):
			continue
		var pos: Vector3 = node.position + Vector3(0.0, 0.22, 0.0)

		if stype in [1, 2, 3, 4, 5, 14]: # Water structures
			var p: float = float(info.get("water_pressure", 0.0))
			var wcol := Color(0.2, 0.78, 1.0, 0.95) if p > 0.0 else Color(1.0, 0.28, 0.22, 0.9)
			var rad: float = cell_size * (3.0 if stype == 5 else (1.5 if stype == 4 else 0.75))
			if not has_lines:
				utility_overlay_mesh.surface_begin(Mesh.PRIMITIVE_LINES)
				has_lines = true
			_draw_circle_ring(utility_overlay_mesh, pos, rad, wcol, 24)

		if _is_power_structure(stype):
			var pwr: int = int(info.get("powered", 0))
			var pcol := Color(0.28, 0.96, 0.45, 0.95) if pwr >= 80 else (Color(1.0, 0.75, 0.22, 0.95) if pwr >= 40 else Color(1.0, 0.28, 0.22, 0.95))
			if not has_lines:
				utility_overlay_mesh.surface_begin(Mesh.PRIMITIVE_LINES)
				has_lines = true
			_draw_circle_ring(utility_overlay_mesh, pos + Vector3(0.0, 0.06, 0.0), cell_size * 0.55, pcol, 16)

	if has_lines:
		utility_overlay_mesh.surface_end()

func _make_status_mat(col: Color) -> StandardMaterial3D:
	var m := StandardMaterial3D.new()
	m.albedo_color = col
	m.emission_enabled = true
	m.emission = col
	m.emission_energy_multiplier = 1.6
	return m

func _create_structure_node(tx: int, ty: int, stype: int, height_sampler: Callable) -> Dictionary:
	var root := Node3D.new()
	var wx := (tx + 0.5) * cell_size
	var wz := (ty + 0.5) * cell_size
	var wy := float(height_sampler.call(wx, wz))
	root.position = Vector3(wx, wy, wz)

	var entry: Dictionary = {
		"node": root,
		"type": stype,
		"x": tx,
		"y": ty,
		"active": false,
		"power_gen": 0.0,
		"gen": _struct_sync_gen,
		"needs_init": true,
		"last_vis_state": -999,
		"last_fill_step": -1,
		"last_grid_id": -999,
		"last_wire_lit": false,
	}

	match stype:
		1: # WELL
			var rim := MeshInstance3D.new()
			rim.mesh = mesh_well_rim
			rim.position = Vector3(0, 0.32, 0)
			rim.material_override = mat_stone
			root.add_child(rim)

			var water_disc := MeshInstance3D.new()
			water_disc.mesh = mesh_well_water
			water_disc.position = Vector3(0, 0.62, 0)
			water_disc.material_override = mat_water_active
			root.add_child(water_disc)

			for sx in [-0.55, 0.55]:
				var post := MeshInstance3D.new()
				post.mesh = mesh_well_post
				post.position = Vector3(sx, 0.95, 0)
				post.material_override = mat_wood
				root.add_child(post)

			var roof := MeshInstance3D.new()
			roof.mesh = mesh_well_roof
			roof.position = Vector3(0, 1.62, 0)
			roof.material_override = mat_wood
			root.add_child(roof)

		2: # PUMP
			var pump_model := _spawn_model("water_pump")
			if pump_model:
				root.add_child(pump_model)
			else:
				var body := MeshInstance3D.new()
				body.mesh = mesh_pump_body
				body.position = Vector3(0, 0.38, 0)
				body.material_override = mat_metal
				root.add_child(body)

			var wheel := MeshInstance3D.new()
			wheel.mesh = mesh_pump_wheel
			wheel.rotation_degrees = Vector3(90, 0, 0)
			wheel.position = Vector3(0, 0.75, 0.58)
			wheel.material_override = mat_copper
			root.add_child(wheel)
			entry["anim_part"] = wheel

			var led := MeshInstance3D.new()
			led.mesh = mesh_led_large
			led.position = Vector3(0, 1.72, 0)
			led.material_override = mat_status_amber
			root.add_child(led)
			entry["led_mesh"] = led

		3: # CHANNEL
			var trough := MeshInstance3D.new()
			trough.mesh = mesh_channel_trough
			trough.position = Vector3(0, 0.11, 0)
			trough.material_override = mat_stone
			root.add_child(trough)

			var water_strip := MeshInstance3D.new()
			water_strip.mesh = mesh_channel_water
			water_strip.position = Vector3(0, 0.21, 0)
			water_strip.material_override = mat_water_active
			water_strip.visible = false
			root.add_child(water_strip)
			entry["aux_part"] = water_strip

		4: # SPRINKLER_SMALL
			var head_pivot := Node3D.new()
			head_pivot.position = Vector3(0, 0.0, 0)
			root.add_child(head_pivot)
			entry["anim_part"] = head_pivot

			var spr_model := _spawn_model("sprinkler")
			if spr_model:
				head_pivot.add_child(spr_model)
			else:
				var stand := MeshInstance3D.new()
				stand.mesh = mesh_sprinkler_sm_stand
				stand.position = Vector3(0, 0.35, 0)
				stand.material_override = mat_metal
				root.add_child(stand)
				for rot_y in [0.0, 90.0]:
					var arm := MeshInstance3D.new()
					arm.mesh = mesh_sprinkler_sm_arm
					arm.position = Vector3(0, 0.72, 0)
					arm.rotation_degrees = Vector3(0, rot_y, 0)
					arm.material_override = mat_copper
					head_pivot.add_child(arm)

			# Water spray ring
			var spray := MeshInstance3D.new()
			spray.mesh = mesh_sprinkler_sm_spray
			spray.position = Vector3(0, 0.62, 0)
			spray.material_override = mat_spray
			spray.visible = false
			head_pivot.add_child(spray)
			entry["spray_part"] = spray

			var led := MeshInstance3D.new()
			led.mesh = mesh_led_small
			led.position = Vector3(0, 1.04, 0)
			led.material_override = mat_status_sprinkler_off
			root.add_child(led)
			entry["led_mesh"] = led

		5: # SPRINKLER_PIVOT
			var tower := MeshInstance3D.new()
			tower.mesh = mesh_pivot_tower
			tower.position = Vector3(0, 0.375, 0)
			tower.material_override = mat_metal
			root.add_child(tower)

			var pivot_spr := _spawn_model("sprinkler")
			if pivot_spr:
				pivot_spr.position = Vector3(0, 0.72, 0)
				pivot_spr.scale = Vector3.ONE * 0.9
				root.add_child(pivot_spr)

			var boom_pivot := Node3D.new()
			boom_pivot.position = Vector3(0, 1.48, 0)
			root.add_child(boom_pivot)
			entry["anim_part"] = boom_pivot

			var boom := MeshInstance3D.new()
			boom.mesh = mesh_pivot_boom
			boom.material_override = mat_copper
			boom_pivot.add_child(boom)

			var spray := Node3D.new()
			spray.visible = false
			boom_pivot.add_child(spray)
			for sx in [-2.0, -1.0, 1.0, 2.0]:
				var drop := MeshInstance3D.new()
				drop.mesh = mesh_pivot_drop
				drop.position = Vector3(sx * cell_size * 0.65, -0.65, 0)
				drop.material_override = mat_spray
				spray.add_child(drop)
			entry["spray_part"] = spray

			var led := MeshInstance3D.new()
			led.mesh = mesh_led_large
			led.position = Vector3(0, 1.72, 0)
			led.material_override = mat_status_sprinkler_off
			root.add_child(led)
			entry["led_mesh"] = led

		6: # BRIDGE
			var deck := MeshInstance3D.new()
			deck.mesh = mesh_bridge_deck
			deck.position = Vector3(0, 0.25, 0)
			deck.material_override = mat_wood
			root.add_child(deck)

			for rz in [-0.44, 0.44]:
				var rail := MeshInstance3D.new()
				rail.mesh = mesh_bridge_rail
				rail.position = Vector3(0, 0.72, rz * cell_size)
				rail.material_override = mat_wood
				root.add_child(rail)

		7: # SOLAR_PANEL
			var ped := MeshInstance3D.new()
			ped.mesh = mesh_solar_ped
			ped.position = Vector3(0, 0.38, 0)
			ped.material_override = mat_metal
			root.add_child(ped)

			var panel := MeshInstance3D.new()
			panel.mesh = mesh_solar_panel
			panel.position = Vector3(0, 0.82, 0)
			panel.rotation_degrees = Vector3(28, 0, 0)
			panel.material_override = mat_solar_levels[0]
			root.add_child(panel)
			entry["panel_mesh"] = panel

		8: # HYDRO_TURBINE
			var frame := MeshInstance3D.new()
			frame.mesh = mesh_hydro_frame
			frame.position = Vector3(-0.45, 0.5, 0)
			frame.material_override = mat_metal
			root.add_child(frame)

			var wheel_pivot := Node3D.new()
			wheel_pivot.position = Vector3(0.15, 0.55, 0)
			root.add_child(wheel_pivot)
			entry["anim_part"] = wheel_pivot

			var hub := MeshInstance3D.new()
			hub.mesh = mesh_hydro_hub
			hub.rotation_degrees = Vector3(0, 0, 90)
			hub.material_override = mat_copper
			wheel_pivot.add_child(hub)

			for b_i in range(6):
				var blade := MeshInstance3D.new()
				blade.mesh = mesh_hydro_blade
				blade.rotation_degrees = Vector3(b_i * 30.0, 0, 0)
				blade.material_override = mat_wood
				wheel_pivot.add_child(blade)

		9: # BATTERY
			var cabinet := MeshInstance3D.new()
			cabinet.mesh = mesh_battery_cabinet
			cabinet.position = Vector3(0, 0.62, 0)
			cabinet.material_override = mat_metal
			root.add_child(cabinet)

			var bar := MeshInstance3D.new()
			bar.mesh = mesh_battery_bar
			bar.position = Vector3(0, 0.70, 0.44)
			bar.material_override = mat_battery_levels[0]
			root.add_child(bar)
			entry["aux_part"] = bar

		10: # POWER_POLE
			var pole_model := _spawn_model("power_pole")
			if pole_model:
				root.add_child(pole_model)
			else:
				var pole := MeshInstance3D.new()
				pole.mesh = mesh_pole_shaft
				pole.position = Vector3(0, 1.0, 0)
				pole.material_override = mat_metal
				root.add_child(pole)

				var crossarm := MeshInstance3D.new()
				crossarm.mesh = mesh_pole_crossarm
				crossarm.position = Vector3(0, 1.8, 0)
				crossarm.material_override = mat_copper
				root.add_child(crossarm)

			var orb := MeshInstance3D.new()
			orb.mesh = mesh_pole_orb
			orb.position = Vector3(0, 2.68, 0)
			orb.material_override = mat_status_cyan
			root.add_child(orb)

		11: # FARMHOUSE
			var house_model := _spawn_model("farmhouse")
			if house_model:
				house_model.scale = Vector3(1.5, 1.5, 1.5)
				root.add_child(house_model)

		12: # FENCE
			var fence_model := _spawn_model("fence")
			if fence_model:
				root.add_child(fence_model)

		13: # CHEST
			var chest_model := _spawn_model("chest")
			if chest_model:
				root.add_child(chest_model)

		14: # WATER_CISTERN
			var base := MeshInstance3D.new()
			var base_box := BoxMesh.new()
			base_box.size = Vector3(1.2, 0.25, 1.2)
			base.mesh = base_box
			base.position = Vector3(0, 0.125, 0)
			base.material_override = mat_stone
			root.add_child(base)

			var tank := MeshInstance3D.new()
			var cyl := CylinderMesh.new()
			cyl.top_radius = 0.52
			cyl.bottom_radius = 0.55
			cyl.height = 1.25
			tank.mesh = cyl
			tank.position = Vector3(0, 0.875, 0)
			tank.material_override = mat_wood
			root.add_child(tank)

			var gauge := MeshInstance3D.new()
			var gbox := BoxMesh.new()
			gbox.size = Vector3(0.14, 1.0, 0.14)
			gauge.mesh = gbox
			gauge.position = Vector3(0, 0.78, 0.52)
			gauge.material_override = mat_water_active
			root.add_child(gauge)
			entry["aux_part"] = gauge

		15: # WIND_TURBINE
			var mast := MeshInstance3D.new()
			var mcyl := CylinderMesh.new()
			mcyl.top_radius = 0.10
			mcyl.bottom_radius = 0.18
			mcyl.height = 2.8
			mast.mesh = mcyl
			mast.position = Vector3(0, 1.4, 0)
			mast.material_override = mat_metal
			root.add_child(mast)

			var nacelle := MeshInstance3D.new()
			var nbox := BoxMesh.new()
			nbox.size = Vector3(0.32, 0.28, 0.55)
			nacelle.mesh = nbox
			nacelle.position = Vector3(0, 2.8, 0)
			nacelle.material_override = mat_metal
			root.add_child(nacelle)

			var rotor_pivot := Node3D.new()
			rotor_pivot.position = Vector3(0, 2.8, 0.30)
			root.add_child(rotor_pivot)
			entry["anim_part"] = rotor_pivot

			for b_i in range(3):
				var blade_holder := Node3D.new()
				blade_holder.rotation_degrees = Vector3(0, 0, b_i * 120.0)
				var blade := MeshInstance3D.new()
				var bbox := BoxMesh.new()
				bbox.size = Vector3(0.14, 1.05, 0.04)
				blade.mesh = bbox
				blade.position = Vector3(0, 0.52, 0)
				blade.material_override = mat_wood
				blade_holder.add_child(blade)
				rotor_pivot.add_child(blade_holder)

	return entry
