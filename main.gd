extends Node3D

## ExoFarm: Main Scene, Deterministic 3D Traversal & Farming Controller.
## Coordinates SimBridgeClient simulation, terrain/water/tree streaming,
## camera-relative movement, day-night atmosphere, farming, building, and automation.

const BotanicalTreeMaterials = preload("res://scripts/botanical_tree_materials.gd")
const FarmVisualsScript = preload("res://scripts/farm_visuals.gd")
const GameHudScript = preload("res://scripts/game_hud.gd")

const TREE_CHUNK_RADIUS: int = 3 # 7x7 active chunk window around player
const MAX_TREE_CHUNKS_PER_FRAME: int = 2
const WATER_POLL_INTERVAL: float = 0.125
const HUD_UPDATE_INTERVAL: float = 0.1
const BOT_DISPATCH_INTERVAL: float = 1.0
const MAX_INTERACT_REACH: float = 16.0
const ACTION_COOLDOWN_SEC: float = 0.22
const BOT_WOOD_COST: int = 6
const MAX_DEPLOYED_BOTS: int = 4

const CROP_NAMES: Dictionary = {1: "Wheat", 2: "Corn", 3: "Soy", 4: "Carrot", 5: "Potato"}
const STRUCTURE_NAMES: Dictionary = {
	1: "Well",
	2: "Water Pump",
	3: "Water Channel",
	4: "Small Sprinkler",
	5: "Pivot Sprinkler",
	6: "Wooden Bridge",
	7: "Solar Panel",
	8: "Hydro Turbine",
	9: "Battery Bank",
	10: "Power Pole",
	11: "Farmhouse",
	12: "Wooden Fence",
	13: "Storage Chest"
}
const STRUCTURE_WOOD_COSTS: Dictionary = {
	1: 4, 2: 6, 3: 1, 4: 4, 5: 10,
	6: 3, 7: 6, 8: 8, 9: 6, 10: 2,
	11: 15, 12: 1, 13: 4
}
const STRUCTURE_REQUIRED_TECH: Dictionary = {
	1: "seed_selection",
	2: "smart_irrigation",
	3: "smart_irrigation",
	4: "smart_irrigation",
	5: "smart_irrigation",
	6: "seed_selection",
	7: "solar_grid",
	8: "solar_grid",
	9: "solar_grid",
	10: "solar_grid",
	11: "seed_selection",
	12: "seed_selection",
	13: "seed_selection"
}
const TECH_DISPLAY_NAMES: Dictionary = {
	"seed_selection": "Seed Selection",
	"soil_analysis": "Soil Analysis",
	"smart_irrigation": "Smart Irrigation",
	"field_machinery": "Field Machinery",
	"farm_automation": "Farm Automation",
	"plant_genetics": "Plant Genetics",
	"solar_grid": "Solar Grid"
}
const KIT_STRUCTURES: Array = [
	[
		{"name": "Well", "type": 1},
		{"name": "Pump", "type": 2},
		{"name": "Channel", "type": 3},
		{"name": "Sm. Sprink", "type": 4},
		{"name": "Pivot Spr", "type": 5}
	],
	[
		{"name": "Solar Pnl", "type": 7},
		{"name": "Hydro Trb", "type": 8},
		{"name": "Battery", "type": 9},
		{"name": "Pwr Pole", "type": 10},
		{"name": "Bridge", "type": 6}
	],
	[
		{"name": "Farmhouse", "type": 11},
		{"name": "Fence", "type": 12},
		{"name": "Chest", "type": 13}
	]
]

var tree_bridge = null

# World Parameters (1:1 Unified 3D Simulation Grid)
var current_seed: int = 1337
var map_width: int = 512
var map_height: int = 512
var cell_size: float = 2.0
var elevation_scale: float = 0.4
var voxel_height: float = 1.0
var sea_level: float = 4.0

# Scene Node References
@onready var terrain_mesh_instance: MeshInstance3D = $TerrainMesh
@onready var water_mesh_instance: MeshInstance3D = $WaterMesh
@onready var tree_chunks_node: Node3D = $TreeChunks
@onready var farm_visuals: FarmVisualsScript = $FarmVisuals
@onready var sun_light: DirectionalLight3D = $SunLight
@onready var env_node: WorldEnvironment = $WorldEnvironment

# Chunked Tree & Procedural Vegetation State
var loaded_tree_chunks: Dictionary = {} # Vector2i -> Node3D
var current_chunk_coords: Vector2i = Vector2i(-9999, -9999)
var _pending_tree_chunks: Array[Vector2i] = []
var tree_bark_material: StandardMaterial3D
var _tree_trunk_shape: CylinderShape3D

# Deployed Farm Bot Visuals
var _bots_root: Node3D
var _bot_nodes: Dictionary = {} # int(bot_id) -> Node3D
var _bot_body_mesh: CapsuleMesh
var _bot_head_mesh: SphereMesh
var _bot_body_mat: StandardMaterial3D
var _bot_head_mat: StandardMaterial3D
var _bot_dispatch_accum: float = 0.0

# Player Avatar & Visuals
var player_id: int = 0
@onready var player_visual: Node3D = $PlayerVisual
@onready var player_char: Node3D = $PlayerVisual/PlayerChar
var player_anim: AnimationPlayer = null
var player_skeleton: Skeleton3D = null
var starter_spawn: Vector2i = Vector2i.ZERO

# Player Simulation & Interpolation State
var sim_target_x: float = 0.0
var sim_target_z: float = 0.0
var sim_vel_x: float = 0.0
var sim_vel_z: float = 0.0
var visual_pos: Vector3 = Vector3.ZERO

# 3rd Person Camera Rig
@onready var camera_3d: Camera3D = $CameraRig/Camera3D
var cam_target: Vector3 = Vector3.ZERO
var target_cam_distance: float = 5.5
var current_cam_distance: float = 5.5
var min_cam_distance: float = 1.6
var max_cam_distance: float = 16.0

var cam_rot_x: float = -16.0
var cam_rot_y: float = 0.0
var min_cam_pitch: float = -65.0
var max_cam_pitch: float = 32.0

var mouse_sensitivity: float = 0.16
var invert_y: bool = false
var is_rmb_down: bool = false
var camera_head_offset: float = 1.45
var camera_collision_clearance: float = 0.35

# Cached Data & Voxel Materials
var elevation_data: PackedInt32Array
var voxel_mat: StandardMaterial3D
var voxel_water_mat: Material
var water_chunk_meshes: Dictionary = {}
var _water_poll_accum: float = 0.0
var _hud_update_accum: float = 0.0
var _hud_dirty: bool = true

# UI / HUD & Overlay Screens
@onready var hud: GameHudScript = $HUD
@onready var pause_menu: Control = $UIOverlays/PauseMenu
@onready var tech_tree: Control = $UIOverlays/TechTree
@onready var grafting_lab: Control = $UIOverlays/GraftingLab
@onready var settings_menu: Control = $UIOverlays/SettingsMenu
@onready var save_management: Control = $UIOverlays/SaveManagement

var active_hybrid_id: String = ""
var active_hybrid_prefix: int = 0
var active_hybrid_suffix: int = 0
var active_hybrid_implicit: int = 0
var active_hybrid_name: String = ""
var _autosave_timer: float = 0.0

# Targeting, Farming & Build Gameplay State
var targeted_tile: Vector2i = Vector2i(-1, -1)
@onready var target_marker: MeshInstance3D = $TargetMarker
var target_marker_mat: StandardMaterial3D
var _last_marker_tile: Vector2i = Vector2i(-999, -999)
var _last_marker_color: Color = Color(-1.0, -1.0, -1.0, -1.0)
var _last_inspected_tile: Vector2i = Vector2i(-999, -999)

var selected_slot: int = 0 # 0..4 tools, 5..9 structures
var build_kit: int = 0     # 0 = Irrigation, 1 = Power & Bridge, 2 = Homestead
var selected_crop_type: int = 1 # 1..5
var action_cooldown: float = 0.0
var farm_sync_ticks: int = 0

var wood_count: int = 0
var harvested_crops: Dictionary = {1: 0, 2: 0, 3: 0, 4: 0, 5: 0}


func _ready() -> void:
	get_tree().paused = false

	var has_snap: bool = false
	var snap_bytes: PackedByteArray = PackedByteArray()
	var pending_state: Dictionary = {}
	if GameSession.has_pending_world:
		current_seed = GameSession.seed_val
		map_width = GameSession.map_width
		map_height = GameSession.map_height
		has_snap = GameSession.has_pending_snapshot
		snap_bytes = GameSession.pending_snapshot_bytes
		wood_count = GameSession.pending_wood_count
		harvested_crops = GameSession.pending_harvested_crops.duplicate()
		if GameSession.has_pending_gameplay_state:
			pending_state = GameSession.get_gameplay_state()
		GameSession.clear_pending_world()

	_apply_gameplay_state(pending_state)
	_init_world_materials()
	_init_bot_assets()
	_init_player_character()
	_connect_hud()
	_connect_ui_overlays()
	_apply_runtime_settings(GameSession.settings)
	GameSession.settings_changed.connect(_apply_runtime_settings)
	GameSession.research_updated.connect(_on_research_updated)

	Input.mouse_mode = Input.MOUSE_MODE_CAPTURED

	var restored_ok: bool = false
	if has_snap and not snap_bytes.is_empty():
		restored_ok = _restore_saved_world(snap_bytes)
	if not restored_ok:
		generate_world(current_seed)

	_update_camera_transform(0.0)
	_update_day_night_lighting()
	_refresh_hotbar_ui()
	_update_hud_status_and_inspector(true)


func _apply_gameplay_state(state: Dictionary) -> void:
	if state.is_empty():
		return
	selected_slot = clampi(int(state.get("selected_slot", 0)), 0, 9)
	build_kit = clampi(int(state.get("build_kit", 0)), 0, KIT_STRUCTURES.size() - 1)
	selected_crop_type = clampi(int(state.get("selected_crop_type", 1)), 1, 5)
	active_hybrid_id = str(state.get("active_hybrid_id", ""))
	active_hybrid_prefix = clampi(int(state.get("active_hybrid_prefix", 0)), 0, 5)
	active_hybrid_suffix = clampi(int(state.get("active_hybrid_suffix", 0)), 0, 5)
	active_hybrid_implicit = clampi(int(state.get("active_hybrid_implicit", 0)), 0, 4)
	active_hybrid_name = str(state.get("active_hybrid_name", ""))
	cam_rot_x = clampf(float(state.get("cam_rot_x", -16.0)), min_cam_pitch, max_cam_pitch)
	cam_rot_y = wrapf(float(state.get("cam_rot_y", 0.0)), -180.0, 180.0)


func _build_gameplay_state() -> Dictionary:
	return {
		"selected_slot": selected_slot,
		"build_kit": build_kit,
		"selected_crop_type": selected_crop_type,
		"active_hybrid_id": active_hybrid_id,
		"active_hybrid_prefix": active_hybrid_prefix,
		"active_hybrid_suffix": active_hybrid_suffix,
		"active_hybrid_implicit": active_hybrid_implicit,
		"active_hybrid_name": active_hybrid_name,
		"cam_rot_x": cam_rot_x,
		"cam_rot_y": cam_rot_y,
	}


func _init_world_materials() -> void:
	if ClassDB.class_exists("BotanicalTreeBridge"):
		tree_bridge = ClassDB.instantiate("BotanicalTreeBridge")

	tree_bark_material = StandardMaterial3D.new()
	tree_bark_material.albedo_color = Color(0.36, 0.25, 0.16)
	tree_bark_material.roughness = 0.88
	tree_bark_material.metallic_specular = 0.15
	tree_bark_material.cull_mode = BaseMaterial3D.CULL_BACK
	tree_bark_material.depth_draw_mode = BaseMaterial3D.DEPTH_DRAW_ALWAYS

	_tree_trunk_shape = CylinderShape3D.new()
	_tree_trunk_shape.radius = 0.35
	_tree_trunk_shape.height = 3.5

	target_marker_mat = StandardMaterial3D.new()
	target_marker_mat.transparency = BaseMaterial3D.TRANSPARENCY_ALPHA
	target_marker_mat.shading_mode = BaseMaterial3D.SHADING_MODE_UNSHADED
	target_marker_mat.albedo_color = Color(0.2, 0.9, 1.0, 0.45)
	target_marker.material_override = target_marker_mat
	target_marker.mesh = ArrayMesh.new()


func _init_bot_assets() -> void:
	_bots_root = Node3D.new()
	_bots_root.name = "DeployedBots"
	add_child(_bots_root)

	_bot_body_mesh = CapsuleMesh.new()
	_bot_body_mesh.radius = 0.28
	_bot_body_mesh.height = 0.85

	_bot_head_mesh = SphereMesh.new()
	_bot_head_mesh.radius = 0.22
	_bot_head_mesh.height = 0.44

	_bot_body_mat = StandardMaterial3D.new()
	_bot_body_mat.albedo_color = Color(0.22, 0.56, 0.68)
	_bot_body_mat.metallic = 0.55
	_bot_body_mat.roughness = 0.35

	_bot_head_mat = StandardMaterial3D.new()
	_bot_head_mat.albedo_color = Color(0.88, 0.72, 0.36)
	_bot_head_mat.emission_enabled = true
	_bot_head_mat.emission = Color(0.45, 0.75, 0.85)
	_bot_head_mat.emission_energy_multiplier = 0.8


func _init_player_character() -> void:
	if not player_char:
		return
	player_anim = player_char.find_child("AnimationPlayer", true, false) as AnimationPlayer
	player_skeleton = player_char.find_child("Skeleton3D", true, false) as Skeleton3D
	if player_anim:
		for anim_name in ["Walk", "Run"]:
			if player_anim.has_animation(anim_name):
				var anim := player_anim.get_animation(anim_name)
				if anim:
					anim.loop_mode = Animation.LOOP_LINEAR
		player_anim.stop()
	if player_skeleton:
		player_skeleton.reset_bone_poses()


func _update_player_animation(move_speed_per_tick: float) -> void:
	if not player_anim:
		return
	var speed_mps := move_speed_per_tick * 60.0
	if speed_mps > 0.35:
		var target_anim := "Run" if (speed_mps > 3.2 and player_anim.has_animation("Run")) else "Walk"
		if not player_anim.has_animation(target_anim):
			target_anim = "Run" if player_anim.has_animation("Run") else ""
		if not target_anim.is_empty():
			if player_anim.current_animation != target_anim or not player_anim.is_playing():
				player_anim.play(target_anim, 0.15)
			player_anim.speed_scale = clampf(speed_mps / (4.5 if target_anim == "Run" else 2.5), 0.7, 1.8)
	else:
		if player_anim.is_playing():
			player_anim.stop()
		if player_skeleton:
			player_skeleton.reset_bone_poses()


func _connect_hud() -> void:
	hud.slot_selected.connect(_select_hotbar_slot)
	hud.kit_toggled.connect(_toggle_build_kit)
	hud.crop_cycled.connect(_cycle_crop_type)
	hud.inventory_slot_clicked.connect(_on_inventory_slot_clicked)
	hud.tech_tree_requested.connect(func(): _toggle_overlay(tech_tree))
	hud.grafting_lab_requested.connect(_open_grafting_lab)
	hud.pause_requested.connect(func(): _toggle_overlay(pause_menu))
	hud.inventory_toggled.connect(_on_inventory_toggled)
	_refresh_hotbar_ui()


func _connect_ui_overlays() -> void:
	settings_menu.set_overlay_mode(true)
	save_management.set_overlay_mode(true)

	pause_menu.resume_requested.connect(_close_all_overlays)
	pause_menu.save_requested.connect(_on_pause_save_requested)
	pause_menu.load_requested.connect(func():
		pause_menu.visible = false
		save_management.visible = true
	)
	pause_menu.settings_requested.connect(func():
		pause_menu.visible = false
		settings_menu.visible = true
	)
	pause_menu.main_menu_requested.connect(func():
		get_tree().paused = false
		Input.mouse_mode = Input.MOUSE_MODE_VISIBLE
		get_tree().change_scene_to_file("res://scenes/ui/main_menu.tscn")
	)
	pause_menu.quit_requested.connect(func(): get_tree().quit())

	settings_menu.back_requested.connect(func():
		settings_menu.visible = false
		pause_menu.visible = true
		pause_menu.update_session_footer(GameSession.world_name, Sim.current_tick(), Sim.get_time_of_day())
	)
	save_management.back_requested.connect(func():
		save_management.visible = false
		pause_menu.visible = true
		pause_menu.update_session_footer(GameSession.world_name, Sim.current_tick(), Sim.get_time_of_day())
	)
	save_management.world_load_requested.connect(func(save_id: String):
		if GameSession.load_saved_world(save_id):
			get_tree().paused = false
			get_tree().change_scene_to_file("res://main.tscn")
	)
	tech_tree.close_requested.connect(_close_all_overlays)
	grafting_lab.close_requested.connect(_close_all_overlays)
	grafting_lab.hybrid_created.connect(_on_hybrid_created)


func _apply_runtime_settings(s: Dictionary) -> void:
	if s.is_empty():
		return
	mouse_sensitivity = float(s.get("mouse_sensitivity", 0.16))
	invert_y = bool(s.get("invert_y", false))
	if hud:
		hud.set_controls_hint_visible(bool(s.get("show_controls_hint", true)))


func _on_research_updated(_points: int, _unlocked: Array[String]) -> void:
	if hud:
		hud.refresh_tech_state()
	_refresh_hotbar_ui()
	_hud_dirty = true


func _is_any_overlay_open() -> bool:
	return pause_menu.visible or tech_tree.visible or grafting_lab.visible or settings_menu.visible or save_management.visible


func _is_inventory_open() -> bool:
	return hud != null and hud.inventory_panel != null and hud.inventory_panel.visible


func _is_gameplay_blocked() -> bool:
	return get_tree().paused or _is_any_overlay_open() or _is_inventory_open()


func _close_all_overlays() -> void:
	pause_menu.visible = false
	tech_tree.visible = false
	grafting_lab.visible = false
	settings_menu.visible = false
	save_management.visible = false
	get_tree().paused = false
	Input.mouse_mode = Input.MOUSE_MODE_VISIBLE if _is_inventory_open() else Input.MOUSE_MODE_CAPTURED
	_hud_dirty = true


func _toggle_overlay(target: Control) -> void:
	if target.visible:
		_close_all_overlays()
		return
	if _is_inventory_open():
		hud.toggle_inventory(false)
	pause_menu.visible = false
	tech_tree.visible = false
	grafting_lab.visible = false
	settings_menu.visible = false
	save_management.visible = false
	target.visible = true
	if target == pause_menu:
		pause_menu.set_status("")
		pause_menu.update_session_footer(GameSession.world_name, Sim.current_tick(), Sim.get_time_of_day())
	get_tree().paused = true
	Input.mouse_mode = Input.MOUSE_MODE_VISIBLE


func _open_grafting_lab() -> void:
	if not GameSession.is_tech_unlocked("plant_genetics"):
		_show_feedback("Research Plant Genetics [T] to unlock the Grafting Lab!", Color(1.0, 0.72, 0.35), 2.5)
		return
	_toggle_overlay(grafting_lab)


func _on_pause_save_requested() -> void:
	var res: Dictionary = GameSession.save_active_world(Sim, wood_count, harvested_crops, _build_gameplay_state())
	if res.get("ok", false):
		pause_menu.set_status("World saved successfully.", false)
	else:
		pause_menu.set_status(str(res.get("error", "Save failed.")), true)


func _on_inventory_toggled(is_open: bool) -> void:
	if is_open:
		is_rmb_down = false
		hud.refresh_inventory(Sim.get_inventory())
		Input.mouse_mode = Input.MOUSE_MODE_VISIBLE
	else:
		Input.mouse_mode = Input.MOUSE_MODE_CAPTURED


func _on_inventory_slot_clicked(idx: int) -> void:
	var slots: Array = Sim.get_inventory()
	if hud.selected_inv_slot < 0:
		if idx >= 0 and idx < slots.size():
			var s: Dictionary = slots[idx]
			if int(s.get("item_id", 0)) > 0 and int(s.get("count", 0)) > 0:
				hud.selected_inv_slot = idx
	elif hud.selected_inv_slot == idx:
		hud.selected_inv_slot = -1
	else:
		Sim.move_inventory_slot(hud.selected_inv_slot, idx)
		hud.selected_inv_slot = -1
		slots = Sim.get_inventory()
	hud.refresh_inventory(slots)


func _on_hybrid_created(hybrid: Dictionary) -> void:
	selected_crop_type = clampi(int(hybrid.get("crop_type", 1)), 1, 5)
	active_hybrid_id = str(hybrid.get("id", ""))
	active_hybrid_prefix = clampi(int(hybrid.get("prefix", 0)), 0, 5)
	active_hybrid_suffix = clampi(int(hybrid.get("suffix", 0)), 0, 5)
	active_hybrid_implicit = clampi(int(hybrid.get("implicit", 0)), 0, 4)
	active_hybrid_name = str(hybrid.get("name", ""))
	_refresh_hotbar_ui()
	_hud_dirty = true
	_show_feedback("Equipped Hybrid Seed: %s" % active_hybrid_name, Color("#DFB864"), 3.0)


func _restore_saved_world(snap_bytes: PackedByteArray) -> bool:
	Sim.restore_snapshot(snap_bytes)
	var restored_w: int = Sim.get_map_width()
	var restored_h: int = Sim.get_map_height()
	var restored_elev: PackedInt32Array = Sim.get_elevation()
	if restored_w <= 0 or restored_h <= 0 or restored_elev.is_empty():
		return false

	map_width = restored_w
	map_height = restored_h
	elevation_data = restored_elev
	starter_spawn = Sim.get_starter_spawn()
	_last_marker_tile = Vector2i(-999, -999)
	_last_inspected_tile = Vector2i(-999, -999)

	_build_terrain_mesh()
	_build_water_surface()

	var render_states := Sim.get_player_render_state(0)
	if render_states.size() >= 8:
		player_id = int(render_states[0])
		sim_target_x = float(render_states[2])
		sim_target_z = float(render_states[3])
		sim_vel_x = float(render_states[4])
		sim_vel_z = float(render_states[5])
		var start_y := sample_ground_height(sim_target_x, sim_target_z)
		visual_pos = Vector3(sim_target_x, start_y, sim_target_z)
		player_visual.global_position = visual_pos
		cam_target = visual_pos + Vector3(0, camera_head_offset, 0)
		current_cam_distance = target_cam_distance
	else:
		_spawn_player()

	_clear_tree_chunks()
	_update_active_tree_chunks(true)
	if farm_visuals:
		farm_visuals.configure(map_width, map_height, cell_size, elevation_scale)
		farm_visuals.sync_from_bridge(Sim, Callable(self, "sample_ground_height"))
	_rebuild_bot_visuals()
	return true


func generate_world(seed_val: int) -> void:
	current_seed = seed_val
	Sim.set_seed(current_seed)
	Sim.generate_player_map(seed_val, map_width, map_height, cell_size)

	elevation_data = Sim.get_elevation()
	starter_spawn = Sim.get_starter_spawn()
	_last_marker_tile = Vector2i(-999, -999)
	_last_inspected_tile = Vector2i(-999, -999)

	_build_terrain_mesh()
	_build_water_surface()
	_spawn_player()

	_clear_tree_chunks()
	_update_active_tree_chunks(true)

	if farm_visuals:
		farm_visuals.configure(map_width, map_height, cell_size, elevation_scale)
		farm_visuals.sync_from_bridge(Sim, Callable(self, "sample_ground_height"))
	_rebuild_bot_visuals()


func _build_terrain_mesh() -> void:
	if not terrain_mesh_instance:
		return
	var vox_mesh = Sim.build_voxel_terrain_array_mesh(cell_size, elevation_scale, voxel_height, 64)
	if vox_mesh and vox_mesh.get_surface_count() > 0:
		terrain_mesh_instance.mesh = vox_mesh
		if voxel_mat == null:
			voxel_mat = StandardMaterial3D.new()
			voxel_mat.vertex_color_use_as_albedo = true
			voxel_mat.roughness = 0.88
			voxel_mat.metallic = 0.0
			voxel_mat.cull_mode = BaseMaterial3D.CULL_BACK
		terrain_mesh_instance.material_override = voxel_mat


func _ensure_voxel_water_material() -> void:
	if voxel_water_mat != null:
		return
	var w_shader = load("res://assets/shaders/voxel_water.gdshader")
	if w_shader:
		var smat = ShaderMaterial.new()
		smat.shader = w_shader
		smat.set_shader_parameter("voxel_height", voxel_height)
		voxel_water_mat = smat
	else:
		var fallback = StandardMaterial3D.new()
		fallback.vertex_color_use_as_albedo = true
		fallback.roughness = 0.15
		fallback.metallic = 0.05
		fallback.transparency = BaseMaterial3D.TRANSPARENCY_ALPHA
		voxel_water_mat = fallback


func _clear_water_chunk_meshes() -> void:
	for k in water_chunk_meshes:
		var mi: MeshInstance3D = water_chunk_meshes[k]
		if is_instance_valid(mi):
			mi.queue_free()
	water_chunk_meshes.clear()


func _rebuild_water_chunk(cx: int, cy: int) -> void:
	var key := Vector2i(cx, cy)
	var chunk_mesh = Sim.build_voxel_water_chunk_mesh(cx, cy, cell_size, elevation_scale, voxel_height, 64)
	if chunk_mesh == null or chunk_mesh.get_surface_count() == 0:
		if water_chunk_meshes.has(key):
			var old_mi: MeshInstance3D = water_chunk_meshes[key]
			if is_instance_valid(old_mi):
				old_mi.queue_free()
			water_chunk_meshes.erase(key)
		return
	var mi: MeshInstance3D = water_chunk_meshes.get(key, null)
	if not is_instance_valid(mi):
		mi = MeshInstance3D.new()
		mi.name = "WaterChunk_%d_%d" % [cx, cy]
		mi.material_override = voxel_water_mat
		water_mesh_instance.add_child(mi)
		water_chunk_meshes[key] = mi
	mi.mesh = chunk_mesh


func _update_dirty_water_chunks() -> void:
	if not water_mesh_instance:
		return
	var dirty: PackedInt32Array = Sim.get_dirty_water_chunks()
	if dirty.is_empty():
		return
	_ensure_voxel_water_material()
	var i := 0
	while i + 1 < dirty.size():
		_rebuild_water_chunk(dirty[i], dirty[i + 1])
		i += 2
	Sim.clear_dirty_water_chunks()


func _build_water_surface() -> void:
	if not water_mesh_instance:
		return
	water_mesh_instance.visible = true
	water_mesh_instance.position = Vector3.ZERO
	_clear_water_chunk_meshes()
	water_mesh_instance.mesh = null

	if elevation_data.is_empty():
		return

	_ensure_voxel_water_material()
	var chunks_x := int((map_width + 63) / 64)
	var chunks_y := int((map_height + 63) / 64)
	for cy in range(chunks_y):
		for cx in range(chunks_x):
			_rebuild_water_chunk(cx, cy)
	Sim.clear_dirty_water_chunks()


func _spawn_player() -> void:
	Sim.clear_entities()

	sim_target_x = (starter_spawn.x + 0.5) * cell_size
	sim_target_z = (starter_spawn.y + 0.5) * cell_size
	player_id = Sim.spawn_entity(0, Vector2(sim_target_x, sim_target_z), 0.5, 100, 0)
	sim_vel_x = 0.0
	sim_vel_z = 0.0

	var start_y = sample_ground_height(sim_target_x, sim_target_z)
	visual_pos = Vector3(sim_target_x, start_y, sim_target_z)
	player_visual.global_position = visual_pos
	cam_target = visual_pos + Vector3(0, camera_head_offset, 0)
	current_cam_distance = target_cam_distance


func _clear_tree_chunks() -> void:
	current_chunk_coords = Vector2i(-9999, -9999)
	_pending_tree_chunks.clear()
	for cnode in loaded_tree_chunks.values():
		if is_instance_valid(cnode):
			cnode.queue_free()
	loaded_tree_chunks.clear()


func _update_active_tree_chunks(force: bool = false) -> void:
	var chunk_size_world := 16.0 * cell_size
	var pcx: int = int(floor(visual_pos.x / chunk_size_world))
	var pcy: int = int(floor(visual_pos.z / chunk_size_world))
	var new_chunk_coords := Vector2i(pcx, pcy)

	if force or new_chunk_coords != current_chunk_coords:
		current_chunk_coords = new_chunk_coords
		var grid_size: Vector2i = Sim.get_chunk_grid_size()
		var required_chunks: Dictionary = {}
		_pending_tree_chunks.clear()

		for dy in range(-TREE_CHUNK_RADIUS, TREE_CHUNK_RADIUS + 1):
			for dx in range(-TREE_CHUNK_RADIUS, TREE_CHUNK_RADIUS + 1):
				var cx := pcx + dx
				var cy := pcy + dy
				if cx >= 0 and cx < grid_size.x and cy >= 0 and cy < grid_size.y:
					var ckey := Vector2i(cx, cy)
					required_chunks[ckey] = true
					if not loaded_tree_chunks.has(ckey):
						if force:
							_load_tree_chunk(cx, cy)
						else:
							_pending_tree_chunks.append(ckey)

		if not _pending_tree_chunks.is_empty():
			_pending_tree_chunks.sort_custom(func(a: Vector2i, b: Vector2i) -> bool:
				var da := (a.x - pcx) * (a.x - pcx) + (a.y - pcy) * (a.y - pcy)
				var db := (b.x - pcx) * (b.x - pcx) + (b.y - pcy) * (b.y - pcy)
				return da < db
			)

		var to_unload: Array[Vector2i] = []
		for ckey in loaded_tree_chunks.keys():
			if not required_chunks.has(ckey):
				to_unload.append(ckey)
		for ckey in to_unload:
			var cnode: Node3D = loaded_tree_chunks[ckey]
			if is_instance_valid(cnode):
				cnode.queue_free()
			loaded_tree_chunks.erase(ckey)

	if not _pending_tree_chunks.is_empty():
		var loaded_this_frame := 0
		while not _pending_tree_chunks.is_empty() and loaded_this_frame < MAX_TREE_CHUNKS_PER_FRAME:
			var next_key: Vector2i = _pending_tree_chunks.pop_front()
			if not loaded_tree_chunks.has(next_key):
				_load_tree_chunk(next_key.x, next_key.y)
				loaded_this_frame += 1


func _load_tree_chunk(cx: int, cy: int) -> void:
	if not tree_chunks_node:
		return

	Sim.fast_forward_chunk_trees(cx, cy, Sim.current_tick())
	var render_data: PackedFloat32Array = Sim.get_tree_render_data(cx, cy)

	var chunk_node := Node3D.new()
	chunk_node.name = "TreeChunk_%d_%d" % [cx, cy]
	tree_chunks_node.add_child(chunk_node)
	loaded_tree_chunks[Vector2i(cx, cy)] = chunk_node

	var tree_count: int = render_data.size() / 10
	for i in range(tree_count):
		var off := i * 10
		var raw_x: float = render_data[off + 0]
		var raw_z: float = render_data[off + 2]
		var g_norm := Vector3(render_data[off + 3], render_data[off + 4], render_data[off + 5])
		var species: int = int(render_data[off + 6])
		var t_scale: float = clampf(render_data[off + 7], 0.70, 1.30)
		var growth: float = clampf(render_data[off + 8], 0.15, 1.0)
		var t_seed: int = int(render_data[off + 9])

		var ground_y := sample_ground_height(raw_x, raw_z)
		var tree_node := Node3D.new()
		tree_node.position = Vector3(raw_x, ground_y, raw_z)
		tree_node.scale = Vector3.ONE * t_scale
		chunk_node.add_child(tree_node)

		if tree_bridge:
			var res: Dictionary = tree_bridge.generate_tree(t_seed, species, growth, {
				"ground_pos": Vector3.ZERO,
				"ground_normal": g_norm,
				"sun_dir": Vector3(0.5, 0.707, 0.5)
			})
			if res.has("bark_mesh") and res["bark_mesh"] != null:
				var b_inst := MeshInstance3D.new()
				b_inst.mesh = res["bark_mesh"]
				b_inst.material_override = tree_bark_material
				tree_node.add_child(b_inst)
			if res.has("foliage_mesh") and res["foliage_mesh"] != null:
				var f_inst := MeshInstance3D.new()
				f_inst.mesh = res["foliage_mesh"]
				f_inst.material_override = BotanicalTreeMaterials.get_foliage_shader_material(species)
				tree_node.add_child(f_inst)

		var col_body := StaticBody3D.new()
		var col_shape := CollisionShape3D.new()
		col_shape.shape = _tree_trunk_shape
		col_shape.position = Vector3(0.0, 1.75, 0.0)
		col_body.add_child(col_shape)
		tree_node.add_child(col_body)


func _remove_tree_visual_near(tpos: Vector3, chunk_x: int, chunk_y: int) -> void:
	var ckey := Vector2i(chunk_x, chunk_y)
	if not loaded_tree_chunks.has(ckey):
		var chunk_world := 16.0 * cell_size
		ckey = Vector2i(int(floor(tpos.x / chunk_world)), int(floor(tpos.z / chunk_world)))
	var cnode: Node3D = loaded_tree_chunks.get(ckey, null)
	if not is_instance_valid(cnode):
		return
	var best_child: Node3D = null
	var best_d2: float = 0.25
	for child in cnode.get_children():
		var cn := child as Node3D
		if not cn:
			continue
		var dx := cn.position.x - tpos.x
		var dz := cn.position.z - tpos.z
		var d2 := dx * dx + dz * dz
		if d2 < best_d2:
			best_d2 = d2
			best_child = cn
	if best_child:
		best_child.queue_free()


func sample_ground_height(world_x: float, world_z: float) -> float:
	if elevation_data.is_empty() or map_width <= 0 or map_height <= 0:
		return 0.0
	var vx = clampi(int(floor(world_x / cell_size)), 0, map_width - 1)
	var vz = clampi(int(floor(world_z / cell_size)), 0, map_height - 1)
	var el_v = float(elevation_data[vz * map_width + vx]) / 65536.0
	var half_vh = voxel_height * 0.5
	return round((el_v * elevation_scale) / half_vh) * half_vh


func _update_camera_transform(delta: float = 0.0) -> void:
	if not camera_3d:
		return

	var safe_delta = min(delta, 0.1) if delta > 0.0 else 0.0
	var yaw_rad = deg_to_rad(cam_rot_y)
	var pitch_rad = deg_to_rad(cam_rot_x)

	var cam_dir = Vector3(
		cos(pitch_rad) * sin(yaw_rad),
		-sin(pitch_rad),
		cos(pitch_rad) * cos(yaw_rad)
	).normalized()
	var right_dir = Vector3(cos(yaw_rad), 0.0, -sin(yaw_rad)).normalized()

	var shoulder_ratio = clamp((target_cam_distance - min_cam_distance) / (max_cam_distance - min_cam_distance), 0.0, 1.0)
	var shoulder_offset = lerp(0.38, 0.12, shoulder_ratio)
	var cam_pivot = cam_target + (right_dir * shoulder_offset)

	var safe_distance = target_cam_distance
	var water_h = sea_level * elevation_scale
	var num_steps = 12
	for i in range(1, num_steps + 1):
		var t = float(i) / float(num_steps)
		var check_pt = cam_pivot + (cam_dir * (target_cam_distance * t))
		var surface_y = max(sample_ground_height(check_pt.x, check_pt.z), water_h)
		if surface_y + camera_collision_clearance > check_pt.y:
			var t_lo = float(i - 1) / float(num_steps)
			var t_hi = t
			for _b in range(5):
				var t_mid = (t_lo + t_hi) * 0.5
				var mid_pt = cam_pivot + (cam_dir * (target_cam_distance * t_mid))
				var mid_surf = max(sample_ground_height(mid_pt.x, mid_pt.z), water_h)
				if mid_surf + camera_collision_clearance > mid_pt.y:
					t_hi = t_mid
				else:
					t_lo = t_mid
			safe_distance = max(min_cam_distance, t_lo * target_cam_distance)
			break

	if safe_delta > 0.0:
		var decay_rate = 25.0 if current_cam_distance > safe_distance else 8.0
		var decay_factor = 1.0 - exp(-decay_rate * safe_delta)
		current_cam_distance = lerp(current_cam_distance, safe_distance, decay_factor)
	else:
		current_cam_distance = safe_distance

	current_cam_distance = clamp(current_cam_distance, min_cam_distance, max_cam_distance)
	var final_cam_pos = cam_pivot + (cam_dir * current_cam_distance)

	var cam_ground_y = max(sample_ground_height(final_cam_pos.x, final_cam_pos.z), water_h)
	if final_cam_pos.y < cam_ground_y + camera_collision_clearance:
		final_cam_pos.y = cam_ground_y + camera_collision_clearance

	camera_3d.global_position = final_cam_pos

	var to_pivot = cam_pivot - final_cam_pos
	if to_pivot.length_squared() > 0.0001:
		var fwd = to_pivot.normalized()
		var up_vec = Vector3.UP
		if abs(fwd.dot(Vector3.UP)) > 0.98:
			up_vec = right_dir.cross(fwd).normalized()
			if up_vec.length_squared() < 0.001:
				up_vec = Vector3.FORWARD
		camera_3d.look_at(cam_pivot, up_vec)


func _snap_camera_behind_player() -> void:
	cam_rot_y = rad_to_deg(player_visual.rotation.y) + 180.0
	cam_rot_y = wrapf(cam_rot_y, -180.0, 180.0)
	cam_rot_x = -16.0
	cam_target = visual_pos + Vector3(0, camera_head_offset, 0)
	current_cam_distance = target_cam_distance
	_update_camera_transform(0.0)


func _unhandled_input(event: InputEvent) -> void:
	if event is InputEventKey and event.pressed and not event.echo:
		if event.keycode == KEY_ESCAPE:
			if _is_inventory_open():
				hud.toggle_inventory(false)
				_on_inventory_toggled(false)
			else:
				_toggle_overlay(pause_menu)
			return
		if event.keycode == KEY_I and not get_tree().paused and not _is_any_overlay_open():
			var inv_open := hud.toggle_inventory()
			_on_inventory_toggled(inv_open)
			return

	if _is_gameplay_blocked():
		return

	if event is InputEventMouseMotion:
		if Input.mouse_mode == Input.MOUSE_MODE_CAPTURED or is_rmb_down:
			var y_sign: float = -1.0 if invert_y else 1.0
			cam_rot_y = wrapf(cam_rot_y - event.relative.x * mouse_sensitivity, -180.0, 180.0)
			cam_rot_x = clamp(cam_rot_x - event.relative.y * mouse_sensitivity * y_sign, min_cam_pitch, max_cam_pitch)

	elif event is InputEventMouseButton:
		if event.button_index == MOUSE_BUTTON_WHEEL_UP:
			target_cam_distance = clamp(target_cam_distance - 0.75, min_cam_distance, max_cam_distance)
		elif event.button_index == MOUSE_BUTTON_WHEEL_DOWN:
			target_cam_distance = clamp(target_cam_distance + 0.75, min_cam_distance, max_cam_distance)
		elif event.button_index == MOUSE_BUTTON_RIGHT:
			is_rmb_down = event.pressed
			if event.pressed and Input.mouse_mode == Input.MOUSE_MODE_CAPTURED:
				_demolish_targeted_structure()
		elif event.button_index == MOUSE_BUTTON_LEFT and event.pressed:
			if Input.mouse_mode != Input.MOUSE_MODE_CAPTURED:
				Input.mouse_mode = Input.MOUSE_MODE_CAPTURED
			else:
				_perform_primary_action()
				action_cooldown = ACTION_COOLDOWN_SEC

	elif event is InputEventKey and event.pressed and not event.echo:
		match event.keycode:
			KEY_T:
				_toggle_overlay(tech_tree)
			KEY_G:
				_open_grafting_lab()
			KEY_F:
				_snap_camera_behind_player()
			KEY_B:
				_toggle_build_kit()
			KEY_C:
				_cycle_crop_type()
			KEY_V:
				_apply_fertilizer_at_target()
			KEY_P:
				_handle_bot_action()
			KEY_X:
				_demolish_targeted_structure()
			KEY_0:
				_select_hotbar_slot(9)
			_:
				if event.keycode >= KEY_1 and event.keycode <= KEY_9:
					_select_hotbar_slot(event.keycode - KEY_1)


func _physics_process(delta: float) -> void:
	var blocked := _is_gameplay_blocked()
	var move_vec := Vector2.ZERO
	var aim_vec := Vector2.ZERO

	if not blocked:
		if Input.is_key_pressed(KEY_Q):
			cam_rot_y = wrapf(cam_rot_y + 90.0 * delta, -180.0, 180.0)
		if Input.is_key_pressed(KEY_E):
			cam_rot_y = wrapf(cam_rot_y - 90.0 * delta, -180.0, 180.0)

		var yaw_rad = deg_to_rad(cam_rot_y)
		var cam_fwd = Vector3(-sin(yaw_rad), 0.0, -cos(yaw_rad)).normalized()
		var cam_right = Vector3(cos(yaw_rad), 0.0, -sin(yaw_rad)).normalized()

		var in_dir = Vector2.ZERO
		if Input.is_key_pressed(KEY_A) or Input.is_action_pressed("ui_left") or Input.is_key_pressed(KEY_LEFT): in_dir.x -= 1.0
		if Input.is_key_pressed(KEY_D) or Input.is_action_pressed("ui_right") or Input.is_key_pressed(KEY_RIGHT): in_dir.x += 1.0
		if Input.is_key_pressed(KEY_W) or Input.is_action_pressed("ui_up") or Input.is_key_pressed(KEY_UP): in_dir.y += 1.0
		if Input.is_key_pressed(KEY_S) or Input.is_action_pressed("ui_down") or Input.is_key_pressed(KEY_DOWN): in_dir.y -= 1.0

		if in_dir.length_squared() > 1.0:
			in_dir = in_dir.normalized()

		var ground_move = (cam_right * in_dir.x) + (cam_fwd * in_dir.y)
		if ground_move.length_squared() > 1.0:
			ground_move = ground_move.normalized()

		move_vec = Vector2(ground_move.x, ground_move.z)
		aim_vec = move_vec if ground_move.length_squared() >= 0.001 else Vector2(cam_fwd.x, cam_fwd.z)

	# Keep Sim.step actions = 0 so C++ Player::handle_actions does not double-chop behind main.gd.
	Sim.step(move_vec, aim_vec, 0)

	farm_sync_ticks += 1
	if farm_sync_ticks >= 10:
		farm_sync_ticks = 0
		if farm_visuals:
			farm_visuals.sync_from_bridge(Sim, Callable(self, "sample_ground_height"))

	var p_state: PackedFloat64Array = Sim.get_player_render_state(player_id)
	if p_state.size() >= 8:
		player_id = int(p_state[0])
		sim_target_x = float(p_state[2])
		sim_target_z = float(p_state[3])
		sim_vel_x = float(p_state[4])
		sim_vel_z = float(p_state[5])


func _process(delta: float) -> void:
	var safe_delta = min(delta, 0.1)

	var t_visual = 1.0 - exp(-20.0 * safe_delta)
	visual_pos.x = lerp(visual_pos.x, sim_target_x, t_visual)
	visual_pos.z = lerp(visual_pos.z, sim_target_z, t_visual)
	visual_pos.y = sample_ground_height(visual_pos.x, visual_pos.z)
	player_visual.global_position = visual_pos

	var move_vel_3d = Vector3(sim_vel_x, 0.0, sim_vel_z)
	var t_rot = 1.0 - exp(-18.0 * safe_delta)
	if move_vel_3d.length_squared() > 0.001:
		var target_yaw = atan2(move_vel_3d.x, move_vel_3d.z)
		player_visual.rotation.y = lerp_angle(player_visual.rotation.y, target_yaw, t_rot)
	elif not _is_gameplay_blocked() and Input.is_mouse_button_pressed(MOUSE_BUTTON_LEFT) and Input.mouse_mode == Input.MOUSE_MODE_CAPTURED:
		var p_yaw_rad = deg_to_rad(cam_rot_y)
		var p_cam_fwd = Vector3(-sin(p_yaw_rad), 0.0, -cos(p_yaw_rad))
		if p_cam_fwd.length_squared() > 0.001:
			var target_yaw = atan2(p_cam_fwd.x, p_cam_fwd.z)
			player_visual.rotation.y = lerp_angle(player_visual.rotation.y, target_yaw, t_rot)

	_update_player_animation(move_vel_3d.length())

	var head_target = visual_pos + Vector3(0, camera_head_offset, 0)
	var t_cam = 1.0 - exp(-14.0 * safe_delta)
	cam_target = cam_target.lerp(head_target, t_cam)
	_update_camera_transform(safe_delta)

	_update_active_tree_chunks(false)

	# C++ tick_environment() already steps voxel water every 4 ticks; poll dirty chunks at ~8 Hz.
	_water_poll_accum += safe_delta
	if _water_poll_accum >= WATER_POLL_INTERVAL:
		_water_poll_accum = 0.0
		_update_dirty_water_chunks()

	_update_targeted_tile()
	_update_day_night_lighting()
	_update_bots(safe_delta)

	if not _is_gameplay_blocked():
		if action_cooldown > 0.0:
			action_cooldown -= safe_delta
		elif Input.is_mouse_button_pressed(MOUSE_BUTTON_LEFT) and Input.mouse_mode == Input.MOUSE_MODE_CAPTURED:
			if selected_slot in [0, 1, 2, 3, 4]:
				_perform_primary_action()
				action_cooldown = ACTION_COOLDOWN_SEC

	_hud_update_accum += safe_delta
	if _hud_dirty or targeted_tile != _last_inspected_tile or _hud_update_accum >= HUD_UPDATE_INTERVAL:
		_hud_update_accum = 0.0
		_hud_dirty = false
		_update_hud_status_and_inspector(true)

	var autosave_idx: int = clampi(int(GameSession.settings.get("autosave_index", 1)), 0, SettingsManager.AUTOSAVE_INTERVALS.size() - 1)
	var interval_sec: int = SettingsManager.AUTOSAVE_INTERVALS[autosave_idx]
	if interval_sec > 0:
		_autosave_timer += safe_delta
		if _autosave_timer >= float(interval_sec):
			_autosave_timer = 0.0
			var save_res: Dictionary = GameSession.save_active_world(Sim, wood_count, harvested_crops, _build_gameplay_state())
			if not save_res.get("ok", false):
				_show_feedback(str(save_res.get("error", "Auto-save failed.")), Color(1.0, 0.45, 0.35), 3.0)


func _update_day_night_lighting() -> void:
	if not sun_light or not env_node:
		return
	var tod: float = Sim.get_time_of_day() # 0..1 (0.25 sunrise, 0.50 noon, 0.75 sunset)
	var irr: float = clampf(Sim.get_solar_irradiance(), 0.0, 1.0)
	var sun_elev_deg: float = sin((tod - 0.25) * TAU) * 68.0
	var azimuth_deg: float = 45.0 + (tod - 0.5) * 80.0
	var is_day: bool = sun_elev_deg > 0.0

	if is_day:
		sun_light.rotation_degrees = Vector3(-maxf(4.0, sun_elev_deg), azimuth_deg, 0.0)
		sun_light.light_energy = 0.25 + irr * 1.15
		var warm: float = clampf(1.0 - sun_elev_deg / 35.0, 0.0, 1.0)
		sun_light.light_color = Color(1.0, 0.98, 0.93).lerp(Color(1.0, 0.68, 0.42), warm * 0.72)
	else:
		# Moonlight angled softly from overhead opposite azimuth so shadows never project upward.
		var moon_elev: float = clampf(18.0 + absf(sun_elev_deg) * 0.45, 18.0, 48.0)
		sun_light.rotation_degrees = Vector3(-moon_elev, wrapf(azimuth_deg + 180.0, -180.0, 180.0), 0.0)
		sun_light.light_energy = 0.14
		sun_light.light_color = Color(0.45, 0.58, 0.88)

	var env: Environment = env_node.environment
	if not env:
		return

	var day_w: float = clampf((sun_elev_deg + 8.0) / 28.0, 0.0, 1.0)
	var twilight_w: float = clampf(1.0 - absf(sun_elev_deg) / 18.0, 0.0, 1.0)

	env.ambient_light_energy = lerpf(0.14, 0.70, day_w)
	env.tonemap_exposure = lerpf(0.78, 1.05, day_w)

	var night_fog := Color(0.06, 0.09, 0.16)
	var dawn_fog := Color(0.78, 0.54, 0.42)
	var day_fog := Color(0.68, 0.78, 0.88)
	var target_fog := night_fog.lerp(day_fog, day_w).lerp(dawn_fog, twilight_w * 0.55)
	env.fog_light_color = target_fog
	env.fog_light_energy = lerpf(0.25, 0.85, day_w)

	if env.sky and env.sky.sky_material is ProceduralSkyMaterial:
		var sky_mat := env.sky.sky_material as ProceduralSkyMaterial
		var night_top := Color(0.02, 0.04, 0.10)
		var day_top := Color(0.20, 0.44, 0.78)
		var dawn_hor := Color(0.86, 0.52, 0.34)
		var night_hor := Color(0.07, 0.10, 0.18)
		var day_hor := Color(0.68, 0.78, 0.88)
		sky_mat.sky_top_color = night_top.lerp(day_top, day_w)
		sky_mat.sky_horizon_color = night_hor.lerp(day_hor, day_w).lerp(dawn_hor, twilight_w * 0.65)
		sky_mat.ground_horizon_color = sky_mat.sky_horizon_color.darkened(0.15)
		sky_mat.ground_bottom_color = Color(0.03, 0.04, 0.07).lerp(Color(0.12, 0.15, 0.20), day_w)


func _get_active_tool_label() -> String:
	if selected_slot < 5:
		var labels := ["Hoe", "Watering Can", "Seed Bag", "Sickle", "Axe"]
		return labels[selected_slot]
	var kit_list: Array = KIT_STRUCTURES[build_kit]
	var s_idx := selected_slot - 5
	if s_idx >= 0 and s_idx < kit_list.size():
		return str(kit_list[s_idx]["name"])
	return "Empty"


func _get_active_crop_label() -> String:
	if not active_hybrid_name.is_empty():
		return active_hybrid_name
	return str(CROP_NAMES.get(selected_crop_type, "Wheat"))


func _update_hud_status_and_inspector(update_inspector_too: bool) -> void:
	if not hud:
		return
	var sim_tick: int = Sim.current_tick()
	var day_num: int = (sim_tick / 7200) + 1
	var power_summary: Dictionary = Sim.get_power_summary()
	var tod: float = float(power_summary.get("time_of_day", Sim.get_time_of_day()))
	var weather_idx: int = int(Sim.get_weather_state())
	var status_note: String = ""
	if not _bot_nodes.is_empty():
		status_note = "Bots Active: %d" % _bot_nodes.size()

	hud.update_gameplay_status(
		day_num, tod, weather_idx, power_summary,
		wood_count, harvested_crops, GameSession.research_points,
		_get_active_tool_label(), _get_active_crop_label(), status_note
	)

	if update_inspector_too:
		_last_inspected_tile = targeted_tile
		var tile_info: Dictionary = {}
		if targeted_tile.x >= 0 and targeted_tile.y >= 0:
			tile_info = Sim.get_tile_info(targeted_tile.x, targeted_tile.y)
		hud.update_inspector(targeted_tile, tile_info)


func _distance_to_tile(tile: Vector2i) -> float:
	var wx = (tile.x + 0.5) * cell_size
	var wz = (tile.y + 0.5) * cell_size
	return Vector2(visual_pos.x, visual_pos.z).distance_to(Vector2(wx, wz))


func _select_hotbar_slot(idx: int) -> void:
	var clamped: int = clampi(idx, 0, 9)
	if clamped >= 5:
		var kit_list: Array = KIT_STRUCTURES[build_kit]
		if (clamped - 5) >= kit_list.size():
			return
	selected_slot = clamped
	_refresh_hotbar_ui()
	_hud_dirty = true


func _toggle_build_kit() -> void:
	build_kit = (build_kit + 1) % KIT_STRUCTURES.size()
	if selected_slot >= 5 and (selected_slot - 5) >= KIT_STRUCTURES[build_kit].size():
		selected_slot = 5
	_refresh_hotbar_ui()
	_hud_dirty = true
	var kit_names := ["Irrigation & Water", "Power & Bridge", "Homestead & Props"]
	_show_feedback("Build Kit: %s" % kit_names[build_kit], Color(0.4, 0.85, 1.0), 1.8)


func _build_seed_cycle_options() -> Array[Dictionary]:
	var options: Array[Dictionary] = []
	for ctype in [1, 2, 3, 4, 5]:
		options.append({
			"id": "",
			"crop_type": ctype,
			"prefix": 0,
			"suffix": 0,
			"implicit": 0,
			"name": "",
		})
	for h in GameSession.discovered_hybrids:
		if h is Dictionary and not str(h.get("id", "")).is_empty():
			options.append(h)
	return options


func _cycle_crop_type() -> void:
	var options := _build_seed_cycle_options()
	if options.is_empty():
		return
	var current_idx := 0
	for i in range(options.size()):
		var opt: Dictionary = options[i]
		if not active_hybrid_id.is_empty():
			if str(opt.get("id", "")) == active_hybrid_id:
				current_idx = i
				break
		elif str(opt.get("id", "")).is_empty() and int(opt.get("crop_type", 1)) == selected_crop_type:
			current_idx = i
			break

	var next_opt: Dictionary = options[(current_idx + 1) % options.size()]
	selected_crop_type = clampi(int(next_opt.get("crop_type", 1)), 1, 5)
	active_hybrid_id = str(next_opt.get("id", ""))
	active_hybrid_prefix = clampi(int(next_opt.get("prefix", 0)), 0, 5)
	active_hybrid_suffix = clampi(int(next_opt.get("suffix", 0)), 0, 5)
	active_hybrid_implicit = clampi(int(next_opt.get("implicit", 0)), 0, 4)
	active_hybrid_name = str(next_opt.get("name", ""))

	_refresh_hotbar_ui()
	_hud_dirty = true
	var label := active_hybrid_name if not active_hybrid_name.is_empty() else str(CROP_NAMES.get(selected_crop_type, "Wheat"))
	_show_feedback("Selected Seed: %s" % label, Color(0.5, 1.0, 0.45), 1.8)


func _refresh_hotbar_ui() -> void:
	if hud:
		hud.refresh_hotbar(selected_slot, build_kit, selected_crop_type, KIT_STRUCTURES, active_hybrid_name)


func _can_build_structure_type(stype: int) -> Dictionary:
	var req_tech: String = str(STRUCTURE_REQUIRED_TECH.get(stype, "seed_selection"))
	if not GameSession.is_tech_unlocked(req_tech):
		var tech_name: String = str(TECH_DISPLAY_NAMES.get(req_tech, req_tech))
		return {"ok": false, "reason": "Requires %s [T]" % tech_name, "cost": 0}
	var cost: int = int(STRUCTURE_WOOD_COSTS.get(stype, 2))
	if wood_count < cost:
		return {"ok": false, "reason": "Need %d Wood (have %d)" % [cost, wood_count], "cost": cost}
	return {"ok": true, "reason": "", "cost": cost}


func _get_sweep_offsets() -> Array[Vector2i]:
	if Input.is_key_pressed(KEY_SHIFT) and selected_slot in [0, 1, 2, 3]:
		if GameSession.is_tech_unlocked("field_machinery"):
			var area: Array[Vector2i] = []
			for dy in range(-1, 2):
				for dx in range(-1, 2):
					area.append(Vector2i(dx, dy))
			return area
		_show_feedback("Research Field Machinery [T] for 3x3 sweeps", Color(1.0, 0.78, 0.35), 1.8)
	return [Vector2i.ZERO]


func _is_valid_tile(tx: int, ty: int) -> bool:
	return tx >= 0 and tx < map_width and ty >= 0 and ty < map_height


func _perform_primary_action() -> void:
	if targeted_tile.x < 0 or targeted_tile.y < 0:
		_update_targeted_tile()
	if targeted_tile.x < 0 or targeted_tile.y < 0:
		return

	var tx := targeted_tile.x
	var ty := targeted_tile.y
	if _distance_to_tile(targeted_tile) > MAX_INTERACT_REACH:
		_show_feedback("Too far! Move closer (<= %.0fm)" % MAX_INTERACT_REACH, Color(1.0, 0.45, 0.35), 1.5)
		return

	var offsets := _get_sweep_offsets()
	var is_sweep := offsets.size() > 1

	match selected_slot:
		0: # HOE
			var tilled := 0
			for off in offsets:
				var cx := tx + off.x
				var cy := ty + off.y
				if _is_valid_tile(cx, cy) and Sim.till_soil(cx, cy):
					tilled += 1
			if tilled > 0:
				_show_feedback("Tilled %d tile(s)" % tilled if is_sweep else "Tilled soil at (%d, %d)" % [tx, ty], Color(0.6, 0.95, 0.5), 1.6)
			else:
				_show_feedback("Cannot till here (water, rock, tree, or structure)", Color(1.0, 0.4, 0.35), 1.8)
		1: # WATERING CAN
			var watered := 0
			for off in offsets:
				var cx := tx + off.x
				var cy := ty + off.y
				if _is_valid_tile(cx, cy) and Sim.water_soil(cx, cy, 35.0):
					watered += 1
			if watered > 0:
				var moist = Sim.get_soil_moisture(tx, ty)
				_show_feedback("Watered %d tile(s)" % watered if is_sweep else "Watered (%d, %d) -> %.0f%% moisture" % [tx, ty, moist], Color(0.35, 0.85, 1.0), 1.6)
		2: # SEED BAG
			var planted := 0
			for off in offsets:
				var cx := tx + off.x
				var cy := ty + off.y
				if _is_valid_tile(cx, cy) and Sim.plant_crop(cx, cy, selected_crop_type, active_hybrid_prefix, active_hybrid_suffix, active_hybrid_implicit):
					planted += 1
			if planted > 0:
				var seed_label := _get_active_crop_label()
				_show_feedback("Planted %d %s" % [planted, seed_label] if is_sweep else "Planted %s at (%d, %d)" % [seed_label, tx, ty], Color(0.45, 1.0, 0.55), 1.6)
			else:
				_show_feedback("Till soil with [1] Hoe before planting!", Color(1.0, 0.75, 0.3), 2.0)
		3: # SICKLE
			var total_yield := 0
			var total_rp := 0
			var last_cname := "Crop"
			for off in offsets:
				var cx := tx + off.x
				var cy := ty + off.y
				if not _is_valid_tile(cx, cy):
					continue
				var info: Dictionary = Sim.get_tile_info(cx, cy)
				var ctype := int(info.get("crop_type", 0))
				if ctype <= 0:
					continue
				var cprefix := int(info.get("crop_prefix", 0))
				var cimplicit := int(info.get("crop_implicit", 0))
				var moisture := float(info.get("moisture", 0.0))
				if Sim.harvest_crop(cx, cy):
					var yield_amt := 1
					if cprefix == 3 or cimplicit > 0:
						yield_amt += 1
					if moisture >= 45.0:
						yield_amt += 1
					var rp_gain := 5 + (3 if (cprefix > 0 or cimplicit > 0) else 0)
					harvested_crops[ctype] = int(harvested_crops.get(ctype, 0)) + yield_amt
					total_yield += yield_amt
					total_rp += rp_gain
					last_cname = str(CROP_NAMES.get(ctype, "Crop"))
			if total_yield > 0:
				GameSession.add_research_points(total_rp)
				_show_feedback("Harvested +%d %s (+%d RP)" % [total_yield, last_cname, total_rp], Color(1.0, 0.88, 0.3), 2.2)
			else:
				_show_feedback("No mature crop to harvest here", Color(1.0, 0.55, 0.35), 1.5)
		4: # AXE
			var wx := (tx + 0.5) * cell_size
			var wz := (ty + 0.5) * cell_size
			var nearest := Sim.get_nearest_tree(Vector2(wx, wz), cell_size * 1.5)
			if nearest.is_empty():
				nearest = Sim.get_nearest_tree(Vector2(visual_pos.x, visual_pos.z), MAX_INTERACT_REACH)
			if nearest.is_empty():
				_show_feedback("No tree nearby to chop", Color(1.0, 0.55, 0.35), 1.4)
				return
			var tid := int(nearest["id"])
			var tpos: Vector3 = nearest["position"]
			if Sim.chop_tree(Vector2(tpos.x, tpos.z), 35, MAX_INTERACT_REACH):
				if not Sim.is_tree_alive(tid):
					wood_count += 2
					GameSession.add_research_points(3)
					_remove_tree_visual_near(tpos, int(nearest.get("chunk_x", -1)), int(nearest.get("chunk_y", -1)))
					_show_feedback("Tree felled! (+2 Wood, +3 RP | Total: %d)" % wood_count, Color(0.85, 0.75, 0.35), 2.2)
				else:
					var hp := Sim.get_tree_health(tid)
					_show_feedback("Chopped tree (HP: %d)" % hp, Color(0.95, 0.85, 0.55), 1.2)
		_: # STRUCTURE PLACEMENT (5..9)
			var kit_list: Array = KIT_STRUCTURES[build_kit]
			var struct_idx: int = selected_slot - 5
			if struct_idx < 0 or struct_idx >= kit_list.size():
				return
			var entry: Dictionary = kit_list[struct_idx]
			var stype: int = int(entry["type"])
			var sname: String = str(entry["name"])
			var check: Dictionary = _can_build_structure_type(stype)
			if not check["ok"]:
				_show_feedback("Cannot build %s: %s" % [sname, check["reason"]], Color(1.0, 0.45, 0.35), 2.3)
				return
			var cost: int = int(check["cost"])
			if Sim.try_place_structure(tx, ty, stype):
				wood_count -= cost
				_show_feedback("Built %s (-%d Wood)" % [sname, cost], Color(0.35, 1.0, 0.75), 2.0)
			else:
				var reason := "Blocked (tree, crop, or existing structure)"
				if stype == Sim.StructureType.HYDRO_TURBINE:
					reason = "Hydro Turbine must be placed on or next to a flowing river!"
				elif stype == Sim.StructureType.PUMP:
					reason = "Water Pump must be placed on or next to water!"
				elif stype == Sim.StructureType.BRIDGE:
					reason = "Bridge must be placed on water!"
				_show_feedback("Cannot build %s: %s" % [sname, reason], Color(1.0, 0.38, 0.35), 2.4)

	if farm_visuals:
		farm_visuals.sync_from_bridge(Sim, Callable(self, "sample_ground_height"))
	_hud_dirty = true


func _demolish_targeted_structure() -> void:
	if targeted_tile.x < 0 or targeted_tile.y < 0:
		return
	if _distance_to_tile(targeted_tile) > MAX_INTERACT_REACH:
		_show_feedback("Too far to demolish", Color(1.0, 0.45, 0.35), 1.5)
		return
	var info := Sim.get_tile_info(targeted_tile.x, targeted_tile.y)
	var stype := int(info.get("structure_type", 0))
	if stype > 0 and Sim.remove_structure(targeted_tile.x, targeted_tile.y):
		var cost: int = int(STRUCTURE_WOOD_COSTS.get(stype, 2))
		var refund: int = maxi(1, cost / 2)
		wood_count += refund
		_show_feedback("Removed %s (+%d Wood)" % [STRUCTURE_NAMES.get(stype, "Structure"), refund], Color(1.0, 0.75, 0.35), 1.8)
		if farm_visuals:
			farm_visuals.sync_from_bridge(Sim, Callable(self, "sample_ground_height"))
		_hud_dirty = true
	else:
		_show_feedback("No structure on targeted tile", Color(0.75, 0.75, 0.8), 1.2)


func _consume_one_harvested_crop() -> int:
	var best_type := 0
	var best_count := 0
	for k in [1, 2, 3, 4, 5]:
		var cnt := int(harvested_crops.get(k, 0))
		if cnt > best_count:
			best_count = cnt
			best_type = k
	if best_type > 0:
		harvested_crops[best_type] = best_count - 1
	return best_type


func _apply_fertilizer_at_target() -> void:
	if targeted_tile.x < 0 or targeted_tile.y < 0:
		return
	if _distance_to_tile(targeted_tile) > MAX_INTERACT_REACH:
		_show_feedback("Too far to fertilize", Color(1.0, 0.45, 0.35), 1.5)
		return
	var surf := Sim.get_surface_type_at(targeted_tile.x, targeted_tile.y)
	if surf != 1: # TILLED_SOIL
		_show_feedback("Fertilize tilled soil [1] Hoe first!", Color(1.0, 0.72, 0.3), 1.8)
		return
	var spent_crop := _consume_one_harvested_crop()
	if spent_crop == 0:
		_show_feedback("Need 1 harvested crop to compost as fertilizer!", Color(1.0, 0.55, 0.35), 2.0)
		return
	Sim.apply_fertilizer(targeted_tile.x, targeted_tile.y, 20 * 65536, 20 * 65536, 20 * 65536, 10 * 65536, 10 * 65536, 10 * 65536)
	_hud_dirty = true
	_show_feedback("Fertilized (%d, %d) using 1 %s (+NPK)" % [targeted_tile.x, targeted_tile.y, CROP_NAMES.get(spent_crop, "Crop")], Color(0.45, 0.95, 0.55), 2.0)


func _handle_bot_action() -> void:
	if not GameSession.is_tech_unlocked("farm_automation"):
		_show_feedback("Research Farm Automation [T] to deploy farm bots!", Color(1.0, 0.72, 0.35), 2.3)
		return

	var bot_ids: Array = Sim.get_all_bots()
	var idle_bot_id: int = -1
	for bid_var in bot_ids:
		var bid := int(bid_var)
		var st: Dictionary = Sim.get_bot_state(bid)
		if int(st.get("current_job", 0)) == Sim.BotJob.IDLE:
			idle_bot_id = bid
			break

	if idle_bot_id < 0:
		if bot_ids.size() >= MAX_DEPLOYED_BOTS:
			_show_feedback("All %d farm bots are currently busy." % MAX_DEPLOYED_BOTS, Color(0.4, 0.85, 1.0), 1.8)
			return
		if wood_count < BOT_WOOD_COST:
			_show_feedback("Need %d Wood to deploy a Farm Bot (have %d)" % [BOT_WOOD_COST, wood_count], Color(1.0, 0.45, 0.35), 2.2)
			return
		wood_count -= BOT_WOOD_COST
		var spawn_pos := Vector2(visual_pos.x, visual_pos.z)
		var new_id: int = Sim.spawn_bot(Sim.BotType.HUMANOID, spawn_pos)
		_ensure_bot_visual(new_id, spawn_pos.x, spawn_pos.y)
		var assigned := _assign_bot_job_near(new_id, targeted_tile if targeted_tile.x >= 0 else Vector2i(int(visual_pos.x / cell_size), int(visual_pos.z / cell_size)))
		_hud_dirty = true
		if assigned:
			_show_feedback("Deployed Farm Bot (-%d Wood) & dispatched!" % BOT_WOOD_COST, Color(0.35, 0.95, 0.85), 2.2)
		else:
			_show_feedback("Deployed Farm Bot (-%d Wood). Till/plant nearby for tasks!" % BOT_WOOD_COST, Color(0.35, 0.95, 0.85), 2.4)
		return

	var target := targeted_tile if targeted_tile.x >= 0 else Vector2i(int(visual_pos.x / cell_size), int(visual_pos.z / cell_size))
	if _assign_bot_job_near(idle_bot_id, target):
		_show_feedback("Dispatched Farm Bot #%d to (%d, %d)" % [idle_bot_id, target.x, target.y], Color(0.35, 0.95, 0.85), 1.8)
	else:
		_show_feedback("No nearby farming task for Bot #%d" % idle_bot_id, Color(0.8, 0.85, 0.75), 1.6)


func _assign_bot_job_near(bot_id: int, center: Vector2i) -> bool:
	for r in range(0, 6):
		for dy in range(-r, r + 1):
			for dx in range(-r, r + 1):
				if maxi(absi(dx), absi(dy)) != r:
					continue
				var tx := center.x + dx
				var ty := center.y + dy
				if not _is_valid_tile(tx, ty):
					continue
				var info := Sim.get_tile_info(tx, ty)
				var ctype := int(info.get("crop_type", 0))
				var cgrow := float(info.get("crop_growth", 0.0))
				var surf := int(info.get("surface_type", 0))
				var moist := float(info.get("moisture", 0.0))
				var stype := int(info.get("structure_type", 0))
				if ctype > 0 and cgrow >= 100.0:
					Sim.set_bot_job(bot_id, Sim.BotJob.HARVEST, tx, ty, ctype)
					return true
				if surf == 1 and ctype == 0 and stype == 0:
					Sim.set_bot_job(bot_id, Sim.BotJob.PLANT, tx, ty, selected_crop_type)
					return true
				if surf == 1 and moist < 45.0:
					Sim.set_bot_job(bot_id, Sim.BotJob.WATER, tx, ty, ctype if ctype > 0 else selected_crop_type)
					return true
	return false


func _ensure_bot_visual(bot_id: int, wx: float, wz: float) -> Node3D:
	if _bot_nodes.has(bot_id) and is_instance_valid(_bot_nodes[bot_id]):
		return _bot_nodes[bot_id]
	var root := Node3D.new()
	root.name = "Bot_%d" % bot_id
	var body := MeshInstance3D.new()
	body.mesh = _bot_body_mesh
	body.material_override = _bot_body_mat
	body.position = Vector3(0.0, 0.45, 0.0)
	root.add_child(body)

	var head := MeshInstance3D.new()
	head.mesh = _bot_head_mesh
	head.material_override = _bot_head_mat
	head.position = Vector3(0.0, 1.05, 0.0)
	root.add_child(head)

	root.position = Vector3(wx, sample_ground_height(wx, wz), wz)
	_bots_root.add_child(root)
	_bot_nodes[bot_id] = root
	return root


func _rebuild_bot_visuals() -> void:
	for node in _bot_nodes.values():
		if is_instance_valid(node):
			node.queue_free()
	_bot_nodes.clear()
	var bot_ids: Array = Sim.get_all_bots()
	for bid_var in bot_ids:
		var bid := int(bid_var)
		var es: Array[int] = Sim.get_entity_state(bid)
		if es.size() >= 2:
			_ensure_bot_visual(bid, float(es[0]) / 65536.0, float(es[1]) / 65536.0)


func _update_bots(delta: float) -> void:
	if _bot_nodes.is_empty():
		return
	var bot_ids: Array = Sim.get_all_bots()
	_bot_dispatch_accum += delta
	var should_dispatch := _bot_dispatch_accum >= BOT_DISPATCH_INTERVAL
	if should_dispatch:
		_bot_dispatch_accum = 0.0

	for bid_var in bot_ids:
		var bid := int(bid_var)
		var es: Array[int] = Sim.get_entity_state(bid)
		if es.size() < 4:
			continue
		var wx := float(es[0]) / 65536.0
		var wz := float(es[1]) / 65536.0
		var vx := float(es[2]) / 65536.0
		var vz := float(es[3]) / 65536.0
		var node := _ensure_bot_visual(bid, wx, wz)
		var target_pos := Vector3(wx, sample_ground_height(wx, wz), wz)
		node.position = node.position.lerp(target_pos, clampf(delta * 12.0, 0.0, 1.0))
		if vx * vx + vz * vz > 0.0001:
			node.rotation.y = lerp_angle(node.rotation.y, atan2(vx, vz), clampf(delta * 10.0, 0.0, 1.0))

		if should_dispatch:
			var st: Dictionary = Sim.get_bot_state(bid)
			if int(st.get("current_job", 0)) == Sim.BotJob.IDLE:
				var btile := Vector2i(int(floor(wx / cell_size)), int(floor(wz / cell_size)))
				_assign_bot_job_near(bid, btile)


func _show_feedback(msg: String, col: Color = Color.WHITE, duration: float = 3.0) -> void:
	if hud:
		hud.show_feedback(msg, col, duration)


func _update_targeted_tile() -> void:
	if not camera_3d or map_width <= 0 or map_height <= 0:
		targeted_tile = Vector2i(-1, -1)
		if target_marker:
			target_marker.visible = false
		return

	var cam_pos = camera_3d.global_position
	var cam_dir = -camera_3d.global_transform.basis.z.normalized()

	var hit_found = false
	var hit_cell = Vector2i(-1, -1)

	var dist_to_player = cam_pos.distance_to(visual_pos)
	var start_d = max(0.0, dist_to_player - 2.0)
	var max_d = dist_to_player + 30.0
	var step_size = max(0.75, cell_size * 0.5)
	var d = start_d

	while d <= max_d:
		var p = cam_pos + cam_dir * d
		if p.y <= sample_ground_height(p.x, p.z):
			var lo: float = max(start_d, d - step_size)
			var hi: float = d
			for _b in range(5):
				var mid: float = (lo + hi) * 0.5
				var mp: Vector3 = cam_pos + cam_dir * mid
				if mp.y <= sample_ground_height(mp.x, mp.z):
					hi = mid
				else:
					lo = mid
			var hit_p: Vector3 = cam_pos + cam_dir * hi
			var cx = int(floor(hit_p.x / cell_size))
			var cz = int(floor(hit_p.z / cell_size))
			if cx >= 0 and cx < map_width and cz >= 0 and cz < map_height:
				hit_cell = Vector2i(cx, cz)
				hit_found = true
			break
		d += step_size

	if not hit_found:
		var p_yaw = player_visual.rotation.y
		var p_fwd = Vector3(sin(p_yaw), 0.0, cos(p_yaw)).normalized()
		var p_front = visual_pos + p_fwd * (cell_size * 1.5)
		var cx = int(clamp(floor(p_front.x / cell_size), 0, map_width - 1))
		var cz = int(clamp(floor(p_front.z / cell_size), 0, map_height - 1))
		hit_cell = Vector2i(cx, cz)
		hit_found = true

	targeted_tile = hit_cell

	if target_marker:
		if hit_found:
			target_marker.visible = true
			if targeted_tile != _last_marker_tile:
				_update_target_marker_mesh(targeted_tile)
				_last_marker_tile = targeted_tile

			if target_marker_mat:
				var desired_col := Color(0.2, 0.9, 1.0, 0.45)
				var in_reach = _distance_to_tile(targeted_tile) <= MAX_INTERACT_REACH
				if not in_reach:
					desired_col = Color(0.6, 0.6, 0.6, 0.35)
				elif selected_slot >= 5:
					var kit_list: Array = KIT_STRUCTURES[build_kit]
					var s_idx: int = selected_slot - 5
					if s_idx >= 0 and s_idx < kit_list.size():
						var stype: int = int(kit_list[s_idx]["type"])
						var check := _can_build_structure_type(stype)
						if check["ok"] and Sim.can_place_structure(targeted_tile.x, targeted_tile.y, stype):
							desired_col = Color(0.25, 0.95, 0.55, 0.5)
						else:
							desired_col = Color(1.0, 0.25, 0.25, 0.55)
					else:
						desired_col = Color(0.6, 0.6, 0.6, 0.35)
				if desired_col != _last_marker_color:
					_last_marker_color = desired_col
					target_marker_mat.albedo_color = desired_col
		else:
			target_marker.visible = false


func _update_target_marker_mesh(tile: Vector2i) -> void:
	var arr_mesh := target_marker.mesh as ArrayMesh
	if not arr_mesh:
		arr_mesh = ArrayMesh.new()
		target_marker.mesh = arr_mesh
	arr_mesh.clear_surfaces()

	var tx := tile.x
	var ty := tile.y
	var h00: float = sample_ground_height((tx + 0.05) * cell_size, (ty + 0.05) * cell_size)
	var h10: float = sample_ground_height((tx + 0.95) * cell_size, (ty + 0.05) * cell_size)
	var h01: float = sample_ground_height((tx + 0.05) * cell_size, (ty + 0.95) * cell_size)
	var h11: float = sample_ground_height((tx + 0.95) * cell_size, (ty + 0.95) * cell_size)

	var v00 := Vector3(0.0, h00, 0.0)
	var v10 := Vector3(cell_size, h10, 0.0)
	var v01 := Vector3(0.0, h01, cell_size)
	var v11 := Vector3(cell_size, h11, cell_size)
	var n1 := (v01 - v00).cross(v10 - v00).normalized()
	var n2 := (v01 - v10).cross(v11 - v10).normalized()
	var n_diag := (n1 + n2).normalized()

	var inset := 0.025
	var x_min := inset * cell_size
	var x_max := (1.0 - inset) * cell_size
	var z_min := inset * cell_size
	var z_max := (1.0 - inset) * cell_size

	var p00 := Vector3(x_min, h00 + inset * (h10 - h00) + inset * (h01 - h00), z_min)
	var p10 := Vector3(x_max, (1.0 - inset) * h10 + inset * h01, z_min)
	var p01 := Vector3(x_min, inset * h10 + (1.0 - inset) * h01, z_max)
	var p11 := Vector3(x_max, h11 + inset * (h01 - h11) + inset * (h10 - h11), z_max)

	var bot_off := 0.015
	var top_off := 0.085
	var b00 := p00 + n1 * bot_off
	var b10 := p10 + n_diag * bot_off
	var b01 := p01 + n_diag * bot_off
	var b11 := p11 + n2 * bot_off

	var t00 := p00 + n1 * top_off
	var t10 := p10 + n_diag * top_off
	var t01 := p01 + n_diag * top_off
	var t11 := p11 + n2 * top_off

	var verts := PackedVector3Array([
		t00, t10, t01, t11,
		b00, b10, b01, b11
	])
	var indices := PackedInt32Array([
		0, 1, 2, 1, 3, 2,
		1, 0, 4, 1, 4, 5,
		3, 1, 5, 3, 5, 7,
		2, 3, 7, 2, 7, 6,
		0, 2, 6, 0, 6, 4
	])

	var arrays := []
	arrays.resize(Mesh.ARRAY_MAX)
	arrays[Mesh.ARRAY_VERTEX] = verts
	arrays[Mesh.ARRAY_INDEX] = indices
	arr_mesh.add_surface_from_arrays(Mesh.PRIMITIVE_TRIANGLES, arrays)
	target_marker.global_position = Vector3(tx * cell_size, 0.0, ty * cell_size)
