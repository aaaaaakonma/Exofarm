extends RefCounted
class_name SaveManager

const SAVES_DIR: String = "user://saves"
const MAX_SAVES: int = 10

static func ensure_dir() -> void:
	if not DirAccess.dir_exists_absolute(SAVES_DIR):
		DirAccess.make_dir_recursive_absolute(SAVES_DIR)

static func _meta_path(save_id: String) -> String:
	return "%s/%s.json" % [SAVES_DIR, save_id]

static func _snap_path(save_id: String) -> String:
	return "%s/%s.sav" % [SAVES_DIR, save_id]

static func make_save_id(world_name: String, seed_val: int) -> String:
	var slug := ""
	for i in range(world_name.length()):
		var ch := world_name[i].to_lower()
		if (ch >= "a" and ch <= "z") or (ch >= "0" and ch <= "9"):
			slug += ch
		elif ch == " " or ch == "-" or ch == "_":
			slug += "_"
	if slug.is_empty():
		slug = "frontier"
	slug = slug.substr(0, 20)
	return "%s_%d_%d" % [slug, seed_val, int(Time.get_unix_time_from_system())]

static func list_saves() -> Array[Dictionary]:
	ensure_dir()
	var results: Array[Dictionary] = []
	var dir := DirAccess.open(SAVES_DIR)
	if dir == null:
		return results
	dir.list_dir_begin()
	var file_name := dir.get_next()
	while not file_name.is_empty():
		if not dir.current_is_dir() and file_name.ends_with(".json"):
			var full_path := "%s/%s" % [SAVES_DIR, file_name]
			var f := FileAccess.open(full_path, FileAccess.READ)
			if f:
				var parsed: Variant = JSON.parse_string(f.get_as_text())
				if parsed is Dictionary:
					var meta: Dictionary = parsed
					if not meta.has("save_id"):
						meta["save_id"] = file_name.trim_suffix(".json")
					results.append(meta)
		file_name = dir.get_next()
	dir.list_dir_end()

	results.sort_custom(func(a: Dictionary, b: Dictionary) -> bool:
		return int(a.get("updated_at", 0)) > int(b.get("updated_at", 0))
	)
	return results

static func save_world(
	save_id: String,
	world_name: String,
	seed_val: int,
	map_width: int,
	map_height: int,
	snapshot_bytes: PackedByteArray,
	extra_meta: Dictionary = {}
) -> Dictionary:
	ensure_dir()
	var existing := list_saves()
	var exists := false
	for entry in existing:
		if str(entry.get("save_id", "")) == save_id:
			exists = true
			break
	if not exists and existing.size() >= MAX_SAVES:
		return {"ok": false, "error": "Save limit reached (%d/%d). Delete a world first." % [existing.size(), MAX_SAVES]}

	var snap_file := FileAccess.open(_snap_path(save_id), FileAccess.WRITE)
	if snap_file == null:
		return {"ok": false, "error": "Failed to write save snapshot."}
	snap_file.store_buffer(snapshot_bytes)
	snap_file.close()

	var now_unix: int = int(Time.get_unix_time_from_system())
	var meta: Dictionary = {
		"save_id": save_id,
		"world_name": world_name,
		"seed": seed_val,
		"map_width": map_width,
		"map_height": map_height,
		"updated_at": now_unix,
		"date_str": Time.get_date_string_from_system(),
		"sim_tick": int(extra_meta.get("sim_tick", 0)),
		"time_of_day": float(extra_meta.get("time_of_day", 0.35)),
		"wood_count": int(extra_meta.get("wood_count", 0)),
		"harvested_crops": extra_meta.get("harvested_crops", {"1": 0, "2": 0, "3": 0}),
		"research_points": int(extra_meta.get("research_points", 120)),
		"unlocked_techs": extra_meta.get("unlocked_techs", ["seed_selection"]),
		"discovered_hybrids": extra_meta.get("discovered_hybrids", []),
	}
	var meta_file := FileAccess.open(_meta_path(save_id), FileAccess.WRITE)
	if meta_file == null:
		return {"ok": false, "error": "Failed to write save metadata."}
	meta_file.store_string(JSON.stringify(meta, "\t"))
	meta_file.close()

	return {"ok": true, "meta": meta}

static func load_save_meta(save_id: String) -> Dictionary:
	var path := _meta_path(save_id)
	if not FileAccess.file_exists(path):
		return {}
	var f := FileAccess.open(path, FileAccess.READ)
	if f == null:
		return {}
	var parsed: Variant = JSON.parse_string(f.get_as_text())
	return parsed if parsed is Dictionary else {}

static func load_save_snapshot(save_id: String) -> PackedByteArray:
	var path := _snap_path(save_id)
	if not FileAccess.file_exists(path):
		return PackedByteArray()
	return FileAccess.get_file_as_bytes(path)

static func delete_save(save_id: String) -> bool:
	var removed := false
	if FileAccess.file_exists(_meta_path(save_id)):
		DirAccess.remove_absolute(ProjectSettings.globalize_path(_meta_path(save_id)))
		removed = true
	if FileAccess.file_exists(_snap_path(save_id)):
		DirAccess.remove_absolute(ProjectSettings.globalize_path(_snap_path(save_id)))
		removed = true
	return removed

static func format_relative_date(updated_at: int, fallback_date: String = "") -> String:
	if updated_at <= 0:
		return fallback_date if not fallback_date.is_empty() else "Unknown"
	var now_unix: int = int(Time.get_unix_time_from_system())
	var diff_days: int = int(floor(float(now_unix - updated_at) / 86400.0))
	if diff_days <= 0:
		return "Today"
	if diff_days == 1:
		return "Yesterday"
	if diff_days < 7:
		return "%d days ago" % diff_days
	return fallback_date if not fallback_date.is_empty() else Time.get_date_string_from_unix_time(updated_at)

static func size_label(width: int) -> String:
	if width <= 256:
		return "SMALL"
	if width <= 512:
		return "MEDIUM"
	return "LARGE"
