extends Control

signal resume_requested
signal save_requested
signal load_requested
signal settings_requested
signal main_menu_requested
signal quit_requested

@onready var resume_btn: Button = $CenterContainer/PauseCard/VBox/ResumeButton
@onready var save_btn: Button = $CenterContainer/PauseCard/VBox/SaveButton
@onready var load_btn: Button = $CenterContainer/PauseCard/VBox/LoadButton
@onready var settings_btn: Button = $CenterContainer/PauseCard/VBox/SettingsButton
@onready var main_menu_btn: Button = $CenterContainer/PauseCard/VBox/MainMenuButton
@onready var quit_btn: Button = $CenterContainer/PauseCard/VBox/QuitButton
@onready var status_lbl: Label = $CenterContainer/PauseCard/VBox/StatusLabel
@onready var world_lbl: Label = $CenterContainer/PauseCard/VBox/FooterRow/WorldLabel
@onready var time_lbl: Label = $CenterContainer/PauseCard/VBox/FooterRow/TimeLabel


func _ready() -> void:
	resume_btn.pressed.connect(func(): resume_requested.emit())
	save_btn.pressed.connect(func(): save_requested.emit())
	load_btn.pressed.connect(func(): load_requested.emit())
	settings_btn.pressed.connect(func(): settings_requested.emit())
	main_menu_btn.pressed.connect(func(): main_menu_requested.emit())
	quit_btn.pressed.connect(func(): quit_requested.emit())


func _unhandled_input(event: InputEvent) -> void:
	if visible and event is InputEventKey and event.pressed and not event.echo and event.keycode == KEY_ESCAPE:
		resume_requested.emit()
		get_viewport().set_input_as_handled()


func update_session_footer(world_name: String, sim_tick: int, time_of_day: float) -> void:
	world_lbl.text = "WORLD: %s" % world_name.to_upper()
	var day_num: int = (sim_tick / 32768) + 1
	var total_mins: int = int(time_of_day * 24.0 * 60.0) % 1440
	var hh: int = total_mins / 60
	var mm: int = total_mins % 60
	time_lbl.text = "DAY %02d · %02d:%02d" % [day_num, hh, mm]


func set_status(msg: String, is_error: bool = false) -> void:
	status_lbl.text = msg
	status_lbl.add_theme_color_override(
		"font_color",
		Color(0.95, 0.45, 0.38) if is_error else Color("#DFB864")
	)
