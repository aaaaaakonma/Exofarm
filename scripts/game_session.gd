extends Node

## Holds active & pending world state, settings, research progress, and grafting hybrids
## across scene transitions (Main Menu -> Save Management -> main.tscn).

const ColonyContractsScript = preload("res://scripts/colony_contracts.gd")

signal settings_changed(new_settings: Dictionary)
signal research_updated(points: int, unlocked: Array[String])
signal hybrid_grafted(hybrid_data: Dictionary)
signal economy_updated(credits: int, stamina: float, max_stamina: float)

var has_pending_world: bool = false
var has_pending_snapshot: bool = false
var pending_save_id: String = ""
var pending_snapshot_bytes: PackedByteArray = PackedByteArray()

var active_save_id: String = ""
var world_name: String = "New Frontier"
var seed_val: int = 1337
var map_width: int = 512
var map_height: int = 512

# Persistent progression per world session
var research_points: int = 15
var credits: int = 0
var stamina: float = 100.0
var max_stamina: float = 100.0
var unlocked_techs: Array[String] = ["seed_selection"]
var discovered_hybrids: Array[Dictionary] = []
var completed_milestones: Array[String] = []
var milestone_progress: Dictionary = {}
var active_contracts: Array[Dictionary] = []
var chest_storage: Array[Dictionary] = []
var pending_wood_count: int = 0
var pending_harvested_crops: Dictionary = {1: 0, 2: 0, 3: 0, 4: 0, 5: 0}
var pending_gameplay_state: Dictionary = {}
var has_pending_gameplay_state: bool = false

var settings: Dictionary = {}


static func default_gameplay_state() -> Dictionary:
	return {
		"selected_slot": 0,
		"build_kit": 0,
		"selected_crop_type": 1,
		"active_hybrid_id": "",
		"active_hybrid_prefix": 0,
		"active_hybrid_suffix": 0,
		"active_hybrid_implicit": 0,
		"active_hybrid_name": "",
		"cam_rot_x": -16.0,
		"cam_rot_y": 0.0,
	}


static func _sanitize_gameplay_state(state: Dictionary) -> Dictionary:
	var out: Dictionary = default_gameplay_state()
	if state.is_empty():
		return out
	out["selected_slot"] = clampi(int(state.get("selected_slot", 0)), 0, 9)
	out["build_kit"] = clampi(int(state.get("build_kit", 0)), 0, 2)
	out["selected_crop_type"] = clampi(int(state.get("selected_crop_type", 1)), 1, 5)
	out["active_hybrid_id"] = str(state.get("active_hybrid_id", ""))
	out["active_hybrid_prefix"] = clampi(int(state.get("active_hybrid_prefix", 0)), 0, 5)
	out["active_hybrid_suffix"] = clampi(int(state.get("active_hybrid_suffix", 0)), 0, 5)
	out["active_hybrid_implicit"] = clampi(int(state.get("active_hybrid_implicit", 0)), 0, 4)
	out["active_hybrid_name"] = str(state.get("active_hybrid_name", ""))
	out["cam_rot_x"] = clampf(float(state.get("cam_rot_x", -16.0)), -65.0, 32.0)
	out["cam_rot_y"] = wrapf(float(state.get("cam_rot_y", 0.0)), -180.0, 180.0)
	return out


const STATE_DIR: String = "user://save_states"


static func _state_path(save_id: String) -> String:
	return "%s/%s.json" % [STATE_DIR, save_id]


func _ready() -> void:
	pending_gameplay_state = default_gameplay_state()
	settings = SettingsManager.load_settings()
	SettingsManager.apply_settings(settings, get_tree())


func start_new_world(p_world_name: String, p_seed: int, p_width: int = 512, p_height: int = 512) -> void:
	world_name = p_world_name.strip_edges()
	if world_name.is_empty():
		world_name = "New Frontier"
	seed_val = p_seed
	map_width = p_width
	map_height = p_height
	active_save_id = SaveManager.make_save_id(world_name, seed_val)
	pending_save_id = active_save_id
	pending_snapshot_bytes = PackedByteArray()
	has_pending_snapshot = false
	has_pending_world = true

	research_points = 15
	credits = 0
	stamina = 100.0
	max_stamina = 100.0
	unlocked_techs = ["seed_selection"]
	discovered_hybrids = []
	completed_milestones = []
	milestone_progress = {}
	active_contracts = ColonyContractsScript.generate_daily_contracts(seed_val, 1)
	chest_storage = []
	pending_wood_count = 0
	pending_harvested_crops = {1: 0, 2: 0, 3: 0, 4: 0, 5: 0}
	pending_gameplay_state = default_gameplay_state()
	has_pending_gameplay_state = false


func load_saved_world(save_id: String) -> bool:
	var meta: Dictionary = SaveManager.load_save_meta(save_id)
	if meta.is_empty():
		return false
	var snap: PackedByteArray = SaveManager.load_save_snapshot(save_id)
	world_name = str(meta.get("world_name", "New Frontier"))
	seed_val = int(meta.get("seed", 1337))
	map_width = int(meta.get("map_width", 512))
	map_height = int(meta.get("map_height", 512))
	active_save_id = save_id
	pending_save_id = save_id
	pending_snapshot_bytes = snap
	has_pending_snapshot = not snap.is_empty()
	has_pending_world = true

	research_points = int(meta.get("research_points", 15))
	credits = int(meta.get("credits", 0))
	max_stamina = maxf(50.0, float(meta.get("max_stamina", 100.0)))
	stamina = clampf(float(meta.get("stamina", max_stamina)), 0.0, max_stamina)
	unlocked_techs.clear()
	for t in meta.get("unlocked_techs", ["seed_selection"]):
		unlocked_techs.append(str(t))
	if not unlocked_techs.has("seed_selection"):
		unlocked_techs.append("seed_selection")

	completed_milestones.clear()
	for m in meta.get("completed_milestones", []):
		completed_milestones.append(str(m))
	var saved_prog: Variant = meta.get("milestone_progress", {})
	milestone_progress = saved_prog.duplicate(true) if saved_prog is Dictionary else {}
	active_contracts.clear()
	for c in meta.get("active_contracts", []):
		if c is Dictionary:
			active_contracts.append(c.duplicate(true))
	if active_contracts.is_empty():
		active_contracts = ColonyContractsScript.generate_daily_contracts(seed_val, 1)
	chest_storage.clear()
	for cs in meta.get("chest_storage", []):
		if cs is Dictionary:
			chest_storage.append(cs.duplicate(true))

	discovered_hybrids.clear()
	for h in meta.get("discovered_hybrids", []):
		if h is Dictionary:
			discovered_hybrids.append(h)

	pending_wood_count = int(meta.get("wood_count", 0))
	var saved_crops: Variant = meta.get("harvested_crops", {})
	pending_harvested_crops = {
		1: int(saved_crops.get("1", saved_crops.get(1, 0))) if saved_crops is Dictionary else 0,
		2: int(saved_crops.get("2", saved_crops.get(2, 0))) if saved_crops is Dictionary else 0,
		3: int(saved_crops.get("3", saved_crops.get(3, 0))) if saved_crops is Dictionary else 0,
		4: int(saved_crops.get("4", saved_crops.get(4, 0))) if saved_crops is Dictionary else 0,
		5: int(saved_crops.get("5", saved_crops.get(5, 0))) if saved_crops is Dictionary else 0,
	}

	pending_gameplay_state = default_gameplay_state()
	has_pending_gameplay_state = false
	var state_file_path: String = _state_path(save_id)
	if FileAccess.file_exists(state_file_path):
		var sf := FileAccess.open(state_file_path, FileAccess.READ)
		if sf:
			var parsed: Variant = JSON.parse_string(sf.get_as_text())
			if parsed is Dictionary:
				pending_gameplay_state = _sanitize_gameplay_state(parsed)
				has_pending_gameplay_state = true
	return true


func set_gameplay_state(state: Dictionary) -> void:
	pending_gameplay_state = _sanitize_gameplay_state(state)


func get_gameplay_state() -> Dictionary:
	return _sanitize_gameplay_state(pending_gameplay_state)


func clear_pending_world() -> void:
	has_pending_world = false
	has_pending_snapshot = false
	has_pending_gameplay_state = false
	pending_snapshot_bytes = PackedByteArray()


func save_active_world(
	sim_client: Node,
	wood_count: int,
	harvested_crops: Dictionary,
	gameplay_state: Dictionary = {}
) -> Dictionary:
	if active_save_id.is_empty():
		active_save_id = SaveManager.make_save_id(world_name, seed_val)
	if not gameplay_state.is_empty():
		set_gameplay_state(gameplay_state)
	var snap: PackedByteArray = sim_client.take_snapshot()
	var crops_str: Dictionary = {
		"1": int(harvested_crops.get(1, 0)),
		"2": int(harvested_crops.get(2, 0)),
		"3": int(harvested_crops.get(3, 0)),
		"4": int(harvested_crops.get(4, 0)),
		"5": int(harvested_crops.get(5, 0)),
	}
	var extra := {
		"sim_tick": sim_client.current_tick(),
		"time_of_day": sim_client.get_time_of_day(),
		"wood_count": wood_count,
		"harvested_crops": crops_str,
		"research_points": research_points,
		"credits": credits,
		"stamina": stamina,
		"max_stamina": max_stamina,
		"unlocked_techs": unlocked_techs.duplicate(),
		"discovered_hybrids": discovered_hybrids.duplicate(true),
		"completed_milestones": completed_milestones.duplicate(),
		"milestone_progress": milestone_progress.duplicate(true),
		"active_contracts": active_contracts.duplicate(true),
		"chest_storage": chest_storage.duplicate(true),
	}
	var res: Dictionary = SaveManager.save_world(active_save_id, world_name, seed_val, map_width, map_height, snap, extra)
	if res.get("ok", false):
		if not DirAccess.dir_exists_absolute(STATE_DIR):
			DirAccess.make_dir_recursive_absolute(STATE_DIR)
		var sf := FileAccess.open(_state_path(active_save_id), FileAccess.WRITE)
		if sf:
			sf.store_string(JSON.stringify(get_gameplay_state(), "\t"))
			sf.close()
	return res


func add_research_points(amount: int) -> void:
	if amount <= 0:
		return
	research_points += amount
	research_updated.emit(research_points, unlocked_techs)


func add_credits(amount: int) -> void:
	if amount == 0:
		return
	credits = maxi(0, credits + amount)
	economy_updated.emit(credits, stamina, max_stamina)


const PASSIVE_STAMINA_REGEN_CAP: float = 20.0
const PASSIVE_STAMINA_REGEN_RATE: float = 0.8

func consume_stamina(amount: float) -> bool:
	if amount <= 0.0:
		return true
	if stamina <= 0.0:
		return false
	stamina = maxf(0.0, stamina - amount)
	economy_updated.emit(credits, stamina, max_stamina)
	return true


func restore_stamina(amount: float) -> void:
	stamina = clampf(stamina + amount, 0.0, max_stamina)
	economy_updated.emit(credits, stamina, max_stamina)


func tick_passive_stamina_regen(delta: float) -> bool:
	if delta <= 0.0 or stamina >= PASSIVE_STAMINA_REGEN_CAP:
		return false
	var prev_int := int(floor(stamina))
	stamina = minf(PASSIVE_STAMINA_REGEN_CAP, stamina + PASSIVE_STAMINA_REGEN_RATE * delta)
	if int(floor(stamina)) != prev_int or stamina >= PASSIVE_STAMINA_REGEN_CAP:
		economy_updated.emit(credits, stamina, max_stamina)
		return true
	return false


func record_milestone_progress(milestone_id: String, delta: int = 1) -> Dictionary:
	if completed_milestones.has(milestone_id):
		return {}
	var active := ColonyContractsScript.get_active_milestone(completed_milestones)
	if active.is_empty() or str(active["id"]) != milestone_id:
		return {}
	var cur := int(milestone_progress.get(milestone_id, 0)) + delta
	milestone_progress[milestone_id] = cur
	var target := int(active.get("target", 1))
	if cur >= target:
		completed_milestones.append(milestone_id)
		add_research_points(int(active.get("rp", 0)))
		add_credits(int(active.get("credits", 0)))
		return active
	return {}


func refresh_daily_contracts(day_num: int) -> void:
	active_contracts = ColonyContractsScript.generate_daily_contracts(seed_val, day_num)


func is_tech_unlocked(tech_id: String) -> bool:
	return unlocked_techs.has(tech_id)


func unlock_tech(tech_id: String, cost: int) -> bool:
	if unlocked_techs.has(tech_id):
		return false
	if research_points < cost:
		return false
	research_points -= cost
	unlocked_techs.append(tech_id)
	research_updated.emit(research_points, unlocked_techs)
	return true


func find_discovered_hybrid(hybrid_id: String) -> Dictionary:
	for existing in discovered_hybrids:
		if str(existing.get("id", "")) == hybrid_id:
			return existing.duplicate(true)
	return {}


func record_hybrid(hybrid_data: Dictionary) -> void:
	var h_id := str(hybrid_data.get("id", ""))
	for existing in discovered_hybrids:
		if str(existing.get("id", "")) == h_id:
			hybrid_grafted.emit(hybrid_data)
			return
	discovered_hybrids.append(hybrid_data.duplicate(true))
	hybrid_grafted.emit(hybrid_data)


func update_settings(new_settings: Dictionary) -> void:
	settings = new_settings.duplicate(true)
	SettingsManager.save_settings(settings)
	SettingsManager.apply_settings(settings, get_tree())
	settings_changed.emit(settings)


func reset_settings() -> Dictionary:
	settings = SettingsManager.get_defaults()
	SettingsManager.save_settings(settings)
	SettingsManager.apply_settings(settings, get_tree())
	settings_changed.emit(settings)
	return settings.duplicate(true)
