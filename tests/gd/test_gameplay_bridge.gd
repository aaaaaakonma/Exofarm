extends SceneTree

const FarmVisualsScript = preload("res://scripts/farm_visuals.gd")
var has_failed: bool = false

func check(cond: bool, msg: String) -> void:
	if not cond:
		printerr("FAIL: ", msg)
		has_failed = true

func _init() -> void:
	print("\n=== EXOFARM GAMEPLAY & POWER GDEXTENSION VERIFICATION ===")

	if not ClassDB.class_exists("SimBridge"):
		printerr("FAIL: SimBridge is not registered!")
		quit(1)
		return

	var bridge = ClassDB.instantiate("SimBridge")
	check(bridge != null, "SimBridge must instantiate")
	check(not bridge.has_method("modify_terrain"), "modify_terrain must be removed")
	check(not bridge.has_method("can_modify_terrain"), "can_modify_terrain must be removed")

	bridge.set_seed(1337)
	bridge.generate_player_map(1337, 64, 64, 2 * 65536)
	var sp: Vector2i = bridge.get_starter_spawn()
	bridge.spawn_entity(0, (sp.x + 0.5) * 2 * 65536, (sp.y + 0.5) * 2 * 65536, 32768, 100, 0)

	# Find dry land tiles near spawn for farm & power testing
	var dry_tiles: Array[Vector2i] = []
	for dy in range(-8, 9):
		for dx in range(-8, 9):
			var cx = sp.x + dx
			var cy = sp.y + dy
			if cx < 1 or cx >= 63 or cy < 1 or cy >= 63:
				continue
			var info = bridge.get_tile_info(cx, cy)
			if info.get("valid", false) and int(info["surface_type"]) == 0 and not info["has_tree"]:
				if bridge.can_place_structure(cx, cy, 4):
					dry_tiles.append(Vector2i(cx, cy))
	check(dry_tiles.size() >= 6, "Must have at least 6 buildable dry tiles near spawn")

	# Pick adjacent pair for Well + Small Sprinkler
	var well_pos := Vector2i(-1, -1)
	var spr_pos := Vector2i(-1, -1)
	for t in dry_tiles:
		var nb = Vector2i(t.x + 1, t.y)
		if nb in dry_tiles:
			well_pos = t
			spr_pos = nb
			break
	check(well_pos.x >= 0, "Found adjacent dry tiles for Well + Sprinkler")

	# Pick nearby tiles within 8 cells of spr_pos for farm, solar, and battery
	var nearby: Array[Vector2i] = []
	for t in dry_tiles:
		if t != well_pos and t != spr_pos and t.distance_to(spr_pos) <= 8.0:
			nearby.append(t)
	check(nearby.size() >= 3, "Need at least 3 nearby dry tiles for farm, solar, battery")

	var farm_pos := nearby[0]
	var solar_pos := nearby[1]
	var batt_pos := nearby[2]

	# 1. Farming: Till -> Plant -> Water
	check(not bridge.plant_crop(farm_pos.x, farm_pos.y, 1), "Cannot plant before tilling")
	check(bridge.till_soil(farm_pos.x, farm_pos.y), "Till soil must succeed on dry soil")
	check(bridge.plant_crop(farm_pos.x, farm_pos.y, 1), "Plant wheat must succeed on tilled soil")
	check(bridge.water_soil(farm_pos.x, farm_pos.y, 35.0), "Water soil must succeed")

	# 2. Solar, Battery, Well & Sprinkler
	check(bridge.try_place_structure(solar_pos.x, solar_pos.y, 7), "Place Solar Panel")
	check(bridge.try_place_structure(batt_pos.x, batt_pos.y, 9), "Place Battery")
	check(bridge.try_place_structure(well_pos.x, well_pos.y, 1), "Place Well")
	check(bridge.try_place_structure(spr_pos.x, spr_pos.y, 4), "Place Small Sprinkler")

	# Find a river tile to test Hydro Turbine
	var rivers: PackedByteArray = bridge.get_rivers()
	var placed_hydro := false
	for y in range(1, 63):
		for x in range(1, 63):
			if rivers[y * 64 + x] > 0:
				if bridge.try_place_structure(x, y, 8):
					placed_hydro = true
					break
		if placed_hydro:
			break
	print("Placed Hydro Turbine near river: ", placed_hydro)
	check(placed_hydro, "Must place Hydro Turbine on river")

	for _t in range(15):
		bridge.step(0, 0, 65536, 0, 0)

	var ps: Dictionary = bridge.get_power_summary()
	print("Power summary: ", ps)
	check(float(ps["solar_gen"]) > 0.0, "Solar panel must generate daytime power")
	check(float(ps["hydro_gen"]) > 0.0, "Hydro turbine must generate river power")
	check(float(ps["total_demand"]) > 0.0, "Sprinkler must demand power")

	var spr_info: Dictionary = bridge.get_tile_info(spr_pos.x, spr_pos.y)
	print("Sprinkler tile info: ", spr_info)
	check(int(spr_info["powered"]) >= 50, "Sprinkler must be powered")
	check(float(spr_info["water_pressure"]) > 0.0, "Sprinkler must receive well pressure")

	# 3. Plant Corn (2), Carrot (4), Potato (5) and place Farmhouse (11), Fence (12), Chest (13), Power Pole (10)
	if nearby.size() >= 8:
		for i in range(3, 6):
			check(bridge.till_soil(nearby[i].x, nearby[i].y), "Till extra crop tile")
		check(bridge.plant_crop(nearby[3].x, nearby[3].y, 2), "Plant Corn")
		check(bridge.plant_crop(nearby[4].x, nearby[4].y, 4), "Plant Carrot")
		check(bridge.plant_crop(nearby[5].x, nearby[5].y, 5), "Plant Potato")
		check(bridge.try_place_structure(nearby[6].x, nearby[6].y, 11), "Place Farmhouse")
		check(bridge.try_place_structure(nearby[7].x, nearby[7].y, 12), "Place Fence")
	if dry_tiles.size() >= 10:
		for t in dry_tiles:
			if bridge.can_place_structure(t.x, t.y, 13):
				check(bridge.try_place_structure(t.x, t.y, 13), "Place Chest")
				break
		for t in dry_tiles:
			if bridge.can_place_structure(t.x, t.y, 10):
				check(bridge.try_place_structure(t.x, t.y, 10), "Place Power Pole")
				break

	# 4. FarmVisuals 3D sync & GLB model loading smoke check
	var root_node := Node3D.new()
	var fv: FarmVisualsScript = FarmVisualsScript.new()
	root_node.add_child(fv)
	fv._ready()
	check(fv.model_scenes.size() == FarmVisualsScript.MODEL_PATHS.size(), "All 13 FarmVisuals .glb models must load")
	fv.configure(64, 64, 2.0, 0.4)
	fv.sync_from_bridge(bridge, func(_wx: float, _wz: float) -> float: return 4.0)
	check(fv.tilled_nodes.size() >= 1, "FarmVisuals must create tilled soil nodes")
	check(fv.crop_nodes.size() >= 1, "FarmVisuals must create crop nodes")
	check(fv.structure_nodes.size() >= 5, "FarmVisuals must create structure nodes")

	# 5. PlayerVisual & HUD load check
	var player_scene := ResourceLoader.load("res://scenes/player/player.tscn") as PackedScene
	check(player_scene != null, "player.tscn must load")
	if player_scene:
		var p_inst := player_scene.instantiate()
		var anim := p_inst.find_child("AnimationPlayer", true, false) as AnimationPlayer
		check(anim != null and anim.has_animation("Walk") and anim.has_animation("Run"), "PlayerChar must have Walk & Run animations")
		p_inst.free()

	var hud_scene := ResourceLoader.load("res://scenes/ui/game_hud.tscn") as PackedScene
	check(hud_scene != null, "game_hud.tscn must load cleanly")

	# 6. Voxel terrain & voxel water mesh smoke check (matching world_3d_visualizer & main)
	var vox_terrain := bridge.build_voxel_terrain_array_mesh(2.0, 0.4, 1.0, 64) as ArrayMesh
	check(vox_terrain != null and vox_terrain.get_surface_count() > 0, "Voxel terrain mesh must build")
	var vox_water := bridge.build_voxel_water_chunk_mesh(0, 0, 2.0, 0.4, 1.0, 64) as ArrayMesh
	check(vox_water != null and vox_water.get_surface_count() > 0, "Voxel water chunk mesh must build")
	bridge.step_voxel_water(1024)

	fv.free()
	root_node.free()
	bridge.free()

	if has_failed:
		printerr("[FAIL] One or more verification checks failed!")
		quit(1)
	else:
		print("[PASS] All GDScript Gameplay, Power & 3D Visual Sync Checks Passed!")
		quit(0)
