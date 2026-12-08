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
const RENDER_DISTANCE_LABELS: Array[String] = ["Near", "Normal", "Far", "Ultra"]
const AUTOSAVE_INTERVALS: Array[int] = [0, 300, 600, 900] # Off, 5m, 10m, 15m

static func get_defaults() -> Dictionary:
	return {
		"resolution_index": 2, # 1920 x 1080
		"graphics_quality": 2, # High
		"render_distance": 1, # Normal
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
		var target_vsync := DisplayServer.VSYNC_ENABLED if vsync_enabled else DisplayServer.VSYNC_DISABLED
		if DisplayServer.window_get_vsync_mode() != target_vsync:
			DisplayServer.window_set_vsync_mode(target_vsync)
		var is_fullscreen: bool = bool(data.get("fullscreen", true))
		if is_fullscreen:
			if DisplayServer.window_get_mode() != DisplayServer.WINDOW_MODE_FULLSCREEN:
				DisplayServer.window_set_mode(DisplayServer.WINDOW_MODE_FULLSCREEN)
		else:
			if DisplayServer.window_get_mode() != DisplayServer.WINDOW_MODE_WINDOWED:
				DisplayServer.window_set_mode(DisplayServer.WINDOW_MODE_WINDOWED)
			var res_idx: int = clampi(int(data.get("resolution_index", 2)), 0, RESOLUTIONS.size() - 1)
			var res: Vector2i = RESOLUTIONS[res_idx]
			if DisplayServer.window_get_size() != res:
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
		var target_msaa: Viewport.MSAA = Viewport.MSAA_4X
		var target_scale: float = 1.0
		match quality:
			0:
				target_msaa = Viewport.MSAA_DISABLED
				target_scale = 0.75
			1:
				target_msaa = Viewport.MSAA_2X
				target_scale = 0.9
			2:
				target_msaa = Viewport.MSAA_4X
				target_scale = 1.0
			3:
				target_msaa = Viewport.MSAA_8X
				target_scale = 1.0
		if vp.msaa_3d != target_msaa:
			vp.msaa_3d = target_msaa
		if not is_equal_approx(vp.scaling_3d_scale, target_scale):
			vp.scaling_3d_scale = target_scale


static func _apply_bus_volume(bus_candidates: Array[String], linear_vol: float, muted: bool) -> void:
	for bus_name in bus_candidates:
		var idx: int = AudioServer.get_bus_index(bus_name)
		if idx >= 0:
			AudioServer.set_bus_mute(idx, muted)
			AudioServer.set_bus_volume_db(idx, linear_to_db(maxf(linear_vol, 0.0001)))
			return
