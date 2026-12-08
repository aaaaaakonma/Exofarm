extends Control

signal back_requested
signal world_load_requested(save_id: String)

const SaveWorldCardScene := preload("res://scenes/ui/components/save_world_card.tscn")

const MAP_SIZE_PRESETS: Array[Dictionary] = [
	{"label": "Compact (256 × 256)", "size": 256},
	{"label": "Medium (512 × 512)", "size": 512},
	{"label": "Large (1024 × 1024)", "size": 1024},
]

@onready var backdrop: Control = $Backdrop
@onready var dim_overlay: ColorRect = $DimOverlay
@onready var back_btn: Button = $RootMargin/RootVBox/TopBar/BackButton
@onready var counter_lbl: Label = $RootMargin/RootVBox/ContentCenter/ContentVBox/ColumnsHBox/SavedWorldsPanel/VBox/HeaderRow/CounterLabel
@onready var saved_list_vbox: VBoxContainer = $RootMargin/RootVBox/ContentCenter/ContentVBox/ColumnsHBox/SavedWorldsPanel/VBox/Scroll/SavedListVBox
@onready var empty_state_lbl: Label = $RootMargin/RootVBox/ContentCenter/ContentVBox/ColumnsHBox/SavedWorldsPanel/VBox/EmptyStateLabel
@onready var world_name_input: LineEdit = $RootMargin/RootVBox/ContentCenter/ContentVBox/ColumnsHBox/CreateWorldPanel/VBox/NameGroup/WorldNameInput
@onready var seed_input: LineEdit = $RootMargin/RootVBox/ContentCenter/ContentVBox/ColumnsHBox/CreateWorldPanel/VBox/SeedGroup/SeedRow/SeedInput
@onready var random_seed_btn: Button = $RootMargin/RootVBox/ContentCenter/ContentVBox/ColumnsHBox/CreateWorldPanel/VBox/SeedGroup/SeedRow/RandomSeedButton
@onready var map_size_option: OptionButton = $RootMargin/RootVBox/ContentCenter/ContentVBox/ColumnsHBox/CreateWorldPanel/VBox/SizeGroup/MapSizeOption
@onready var generate_play_btn: Button = $RootMargin/RootVBox/ContentCenter/ContentVBox/ColumnsHBox/CreateWorldPanel/VBox/GeneratePlayButton
@onready var status_lbl: Label = $RootMargin/RootVBox/ContentCenter/ContentVBox/ColumnsHBox/CreateWorldPanel/VBox/StatusLabel

var _rng := RandomNumberGenerator.new()
var _overlay_mode: bool = false
var _last_saves_sig: String = ""


func _ready() -> void:
	_rng.randomize()
	_populate_map_sizes()
	_randomize_seed()
	refresh_saves()

	back_btn.pressed.connect(func(): back_requested.emit())
	random_seed_btn.pressed.connect(_randomize_seed)
	generate_play_btn.pressed.connect(_on_generate_and_play_pressed)
	visibility_changed.connect(_on_visibility_changed)


func _unhandled_input(event: InputEvent) -> void:
	if visible and event is InputEventKey and event.pressed and not event.echo and event.keycode == KEY_ESCAPE:
		back_requested.emit()
		get_viewport().set_input_as_handled()


func set_overlay_mode(is_overlay: bool) -> void:
	_overlay_mode = is_overlay
	if is_node_ready():
		backdrop.visible = not is_overlay
		dim_overlay.visible = is_overlay


func _on_visibility_changed() -> void:
	if visible:
		status_lbl.text = ""
		generate_play_btn.disabled = false
		generate_play_btn.text = "GENERATE & PLAY  →"
		refresh_saves()


func refresh_saves() -> void:
	var saves: Array[Dictionary] = SaveManager.list_saves()
	var sig_parts: Array[String] = []
	for meta in saves:
		sig_parts.append("%s:%s:%s" % [
			str(meta.get("save_id", "")),
			str(meta.get("sim_tick", 0)),
			str(meta.get("saved_at", ""))
		])
	var sig := "|".join(sig_parts)
	if sig == _last_saves_sig and saved_list_vbox.get_child_count() == saves.size():
		return
	_last_saves_sig = sig

	for child in saved_list_vbox.get_children():
		saved_list_vbox.remove_child(child)
		child.queue_free()

	counter_lbl.text = "%d/%d" % [saves.size(), SaveManager.MAX_SAVES]
	empty_state_lbl.visible = saves.is_empty()

	for meta in saves:
		var card := SaveWorldCardScene.instantiate() as SaveWorldCard
		saved_list_vbox.add_child(card)
		card.set_save_data(meta)
		card.load_requested.connect(_on_load_save)
		card.delete_requested.connect(_on_delete_save)


func _populate_map_sizes() -> void:
	map_size_option.clear()
	for i in range(MAP_SIZE_PRESETS.size()):
		var preset: Dictionary = MAP_SIZE_PRESETS[i]
		map_size_option.add_item(preset["label"], preset["size"])
	map_size_option.select(1) # Default to Medium (512 x 512)


func _randomize_seed() -> void:
	seed_input.text = str(_rng.randi_range(100000, 999999))


func _parse_seed_value() -> int:
	var txt := seed_input.text.strip_edges()
	if txt.is_valid_int():
		return maxi(1, int(txt))
	if txt.is_empty():
		return 1337
	return maxi(1, abs(txt.hash()) % 99999999)


func _on_load_save(save_id: String) -> void:
	if _overlay_mode:
		world_load_requested.emit(save_id)
		return
	if GameSession.load_saved_world(save_id):
		get_tree().paused = false
		get_tree().change_scene_to_file("res://main.tscn")
	else:
		status_lbl.text = "Could not load selected save."


func _on_delete_save(save_id: String) -> void:
	SaveManager.delete_save(save_id)
	refresh_saves()


func _on_generate_and_play_pressed() -> void:
	var selected_idx: int = map_size_option.selected
	var map_size: int = 512
	if selected_idx >= 0:
		map_size = map_size_option.get_item_id(selected_idx)

	var seed_val: int = _parse_seed_value()
	var wname: String = world_name_input.text.strip_edges()
	if wname.is_empty():
		wname = "New Frontier"

	generate_play_btn.disabled = true
	generate_play_btn.text = "Generating World..."

	GameSession.start_new_world(wname, seed_val, map_size, map_size)
	get_tree().paused = false
	get_tree().change_scene_to_file("res://main.tscn")
