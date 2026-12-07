extends RefCounted
class_name SettingsManager

const SETTINGS_PATH: String = "user://settings.cfg"

const RESOLUTIONS: Array[Vector2i] = [
	Vector2i(1280, 720),
	Vector2i(1600, 900),
	Vector2i(1920, 1080),
	Vector2i(2560, 1440),
]

const QUALITY_LABELS: Array[String] = ["Low", "Medium", "High", "Ultra"]
const AUTOSAVE_INTERVALS: Array[int] = [0, 300, 600, 900] # Off, 5m, 10m, 15m

static func get_defaults() -> Dictionary:
	return {
		"resolution_index": 2, # 1920 x 1080
		"graphics_quality": 2, # High
		"fullscreen": true,
		"vsync": true,
		"master_volume": 0.85,
		"music_volume": 0.70,
		"sfx_volume": 0.85,
		"muted": false,
		"mouse_sensitivity": 0.16,
		"invert_y": false,
		"show_controls_hint": true,
		"autosave_index": 1, # 5 min
	}

static func load_settings() -> Dictionary:
	var data: Dictionary = get_defaults()
	var cfg := ConfigFile.new()
	if cfg.load(SETTINGS_PATH) != OK:
		return data
	for key in data.keys():
		if cfg.has_section_key("settings", key):
			data[key] = cfg.get_value("settings", key, data[key])
	return data

static func save_settings(data: Dictionary) -> void:
	var cfg := ConfigFile.new()
	for key in data.keys():
		cfg.set_value("settings", key, data[key])
	cfg.save(SETTINGS_PATH)

static func apply_settings(data: Dictionary, tree: SceneTree = null) -> void:
	var vsync_enabled: bool = bool(data.get("vsync", true))
	if DisplayServer.get_name() != "headless":
		DisplayServer.window_set_vsync_mode(
			DisplayServer.VSYNC_ENABLED if vsync_enabled else DisplayServer.VSYNC_DISABLED
		)
		var is_fullscreen: bool = bool(data.get("fullscreen", true))
		if is_fullscreen:
			DisplayServer.window_set_mode(DisplayServer.WINDOW_MODE_FULLSCREEN)
		else:
			DisplayServer.window_set_mode(DisplayServer.WINDOW_MODE_WINDOWED)
			var res_idx: int = clampi(int(data.get("resolution_index", 2)), 0, RESOLUTIONS.size() - 1)
			var res: Vector2i = RESOLUTIONS[res_idx]
			DisplayServer.window_set_size(res)

	var muted: bool = bool(data.get("muted", false))
	var master_vol: float = clampf(float(data.get("master_volume", 0.85)), 0.0, 1.0)
	var music_vol: float = clampf(float(data.get("music_volume", 0.70)), 0.0, 1.0)
	var sfx_vol: float = clampf(float(data.get("sfx_volume", 0.85)), 0.0, 1.0)
	_apply_bus_volume(["Master"], master_vol, muted)
	_apply_bus_volume(["Music", "music"], music_vol, muted)
	_apply_bus_volume(["SFX", "Sfx", "sfx"], sfx_vol, muted)

	if tree and tree.root:
		var quality: int = clampi(int(data.get("graphics_quality", 2)), 0, 3)
		var vp: Viewport = tree.root
		match quality:
			0:
				vp.msaa_3d = Viewport.MSAA_DISABLED
				vp.scaling_3d_scale = 0.75
			1:
				vp.msaa_3d = Viewport.MSAA_2X
				vp.scaling_3d_scale = 0.9
			2:
				vp.msaa_3d = Viewport.MSAA_4X
				vp.scaling_3d_scale = 1.0
			3:
				vp.msaa_3d = Viewport.MSAA_8X
				vp.scaling_3d_scale = 1.0


static func _apply_bus_volume(bus_candidates: Array[String], linear_vol: float, muted: bool) -> void:
	for bus_name in bus_candidates:
		var idx: int = AudioServer.get_bus_index(bus_name)
		if idx >= 0:
			AudioServer.set_bus_mute(idx, muted)
			AudioServer.set_bus_volume_db(idx, linear_to_db(maxf(linear_vol, 0.0001)))
			return
